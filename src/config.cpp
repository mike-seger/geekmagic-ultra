#include "config.h"

#include <ArduinoJson.h>

Settings g_cfg;
bool g_fs_ok = false;

static void copy_str(char* dst, size_t dst_size, const char* src) {
  if (!dst || dst_size == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  snprintf(dst, dst_size, "%s", src);
}

static bool read_json(const char* path, JsonDocument& doc) {
  if (!g_fs_ok) return false;
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  return !err;
}

static bool ensure_dir_path(const char* path) {
  if (!g_fs_ok) return false;
  char tmp[64];
  strncpy(tmp, path, sizeof(tmp) - 1);
  tmp[sizeof(tmp) - 1] = 0;
  for (char* p = tmp + 1;; p++) {
    if (*p == '/' || *p == 0) {
      char save = *p;
      *p = 0;
      if (!LittleFS.exists(tmp) && !LittleFS.mkdir(tmp)) return false;
      if (!save) break;
      *p = save;
    }
  }
  return true;
}

static bool ensure_parent_dir(const char* path) {
  char tmp[64];
  strncpy(tmp, path, sizeof(tmp) - 1);
  tmp[sizeof(tmp) - 1] = 0;
  char* slash = strrchr(tmp, '/');
  if (!slash || slash == tmp) return true;
  *slash = 0;
  return ensure_dir_path(tmp);
}

static bool move_config_file(const char* from, const char* to) {
  if (!g_fs_ok || !LittleFS.exists(from)) return false;
  if (LittleFS.exists(to)) {
    LittleFS.remove(from);
    return true;
  }
  if (!ensure_parent_dir(to)) return false;
  if (LittleFS.rename(from, to)) return true;
  File src = LittleFS.open(from, "r");
  if (!src) return false;
  File dst = LittleFS.open(to, "w");
  if (!dst) {
    src.close();
    return false;
  }
  uint8_t buf[256];
  bool ok = true;
  for (;;) {
    size_t n = src.read(buf, sizeof(buf));
    if (!n) break;
    if (dst.write(buf, n) != n) {
      ok = false;
      break;
    }
  }
  src.close();
  dst.close();
  if (ok) LittleFS.remove(from);
  else LittleFS.remove(to);
  return ok;
}

static bool read_config_json(const char* primary, const char* legacy, JsonDocument& doc) {
  if (read_json(primary, doc)) return true;
  return legacy && read_json(legacy, doc);
}

static int json_int(JsonVariantConst v, int fallback) {
  if (v.is<const char*>()) return atoi(v.as<const char*>());
  if (v.is<int>()) return v.as<int>();
  return fallback;
}

static void load_stock_defaults() {
  if (!g_fs_ok) return;

  JsonDocument doc;

  if (read_json("/config.json", doc)) {
    copy_str(g_cfg.ssid, sizeof(g_cfg.ssid), doc["a"] | "");
    copy_str(g_cfg.pass, sizeof(g_cfg.pass), doc["p"] | "");
  }

  doc.clear();
  if (read_config_json("/config/weather/lon.json", "/lon.json", doc)) {
    float lat = doc["lat"] | 999.0f;
    float lon = doc["lon"] | 999.0f;
    if (lat >= -90.0f && lat <= 90.0f && lon >= -180.0f && lon <= 180.0f) {
      g_cfg.has_location = true;
      g_cfg.lat = lat;
      g_cfg.lon = lon;
    }
  }

  doc.clear();
  if (read_config_json("/config/weather/city.json", "/city.json", doc)) {
    const char* cd = doc["cd"] | "";
    const char* ct = doc["ct"] | "";
    const char* loc = doc["loc"] | "";
    copy_str(g_cfg.city, sizeof(g_cfg.city), cd[0] ? cd : ct);
    copy_str(g_cfg.city_query, sizeof(g_cfg.city_query), loc[0] ? loc : (ct[0] ? ct : cd));
  }

  doc.clear();
  if (read_config_json("/config/weather/unit.json", "/unit.json", doc)) {
    const char* tu = doc["t_u"] | "";
    if (strchr(tu, 'F') || strchr(tu, 'f')) g_cfg.temp_unit = 1;
  }

  doc.clear();
  if (read_config_json("/config/common/brt.json", "/brt.json", doc)) {
    int brt = json_int(doc["brt"], -999);
    if (brt > -999) {
      if (brt < 0) brt = 0;
      if (brt > 100) brt = 100;
      g_cfg.brightness = (uint8_t)brt;
    }
  }

  doc.clear();
  if (read_config_json("/config/common/timebrt.json", "/timebrt.json", doc)) {
    g_cfg.night_en = (doc["en"] | 0) ? 1 : 0;
    g_cfg.night_start = (uint8_t)constrain((int)(doc["t1"] | 22), 0, 23);
    g_cfg.night_end = (uint8_t)constrain((int)(doc["t2"] | 7), 0, 23);
    g_cfg.night_brightness = (uint8_t)constrain((int)(doc["b2"] | 10), 0, 100);
  }

  doc.clear();
  if (read_config_json("/config/weather/w_i.json", "/w_i.json", doc)) {
    int w_i = json_int(doc["w_i"], 20);
    if (w_i >= 5 && w_i <= 240) g_cfg.refresh_min = (uint16_t)w_i;
  }
}

static void load_alt_config() {
  JsonDocument doc;
  if (!read_json("/alt.json", doc)) return;

  if (doc["ssid"].is<const char*>()) copy_str(g_cfg.ssid, sizeof(g_cfg.ssid), doc["ssid"] | "");
  if (doc["pass"].is<const char*>()) copy_str(g_cfg.pass, sizeof(g_cfg.pass), doc["pass"] | "");

  if (doc["lat"].is<float>() && doc["lon"].is<float>()) {
    float lat = doc["lat"].as<float>();
    float lon = doc["lon"].as<float>();
    if (lat >= -90.0f && lat <= 90.0f && lon >= -180.0f && lon <= 180.0f) {
      g_cfg.has_location = true;
      g_cfg.lat = lat;
      g_cfg.lon = lon;
    }
  }
  if (doc["city"].is<const char*>()) copy_str(g_cfg.city, sizeof(g_cfg.city), doc["city"] | "");
  if (doc["unit"].is<int>()) g_cfg.temp_unit = (doc["unit"].as<int>() == 1) ? 1 : 0;
  if (doc["brt"].is<int>()) g_cfg.brightness = (uint8_t)constrain(doc["brt"].as<int>(), 0, 100);
  if (doc["nen"].is<int>()) g_cfg.night_en = doc["nen"].as<int>() ? 1 : 0;
  if (doc["nstart"].is<int>()) g_cfg.night_start = (uint8_t)constrain(doc["nstart"].as<int>(), 0, 23);
  if (doc["nend"].is<int>()) g_cfg.night_end = (uint8_t)constrain(doc["nend"].as<int>(), 0, 23);
  if (doc["nb2"].is<int>()) g_cfg.night_brightness = (uint8_t)constrain(doc["nb2"].as<int>(), 0, 100);
  if (doc["tz_mode"].is<int>()) g_cfg.tz_mode = doc["tz_mode"].as<int>() ? 1 : 0;
  if (doc["tz_min"].is<int>()) g_cfg.tz_minutes = (int16_t)constrain(doc["tz_min"].as<int>(), -840, 840);
  if (doc["refresh"].is<int>()) g_cfg.refresh_min = (uint16_t)constrain(doc["refresh"].as<int>(), 5, 240);
  if (doc["app"].is<int>()) g_cfg.active_app = (uint8_t)(doc["app"].as<int>() == 1 ? 1 : 0);
  if (doc["app_mode"].is<int>()) g_cfg.app_mode = (uint8_t)(doc["app_mode"].as<int>() ? 1 : 0);
  if (doc["app_cycle_s"].is<int>()) g_cfg.app_cycle_s = (uint16_t)constrain(doc["app_cycle_s"].as<int>(), 5, 3600);
  if (doc["log_enabled"].is<int>()) g_cfg.log_enabled = doc["log_enabled"].as<int>() ? 1 : 0;
}

static constexpr uint32_t RTC_BOOT_MAGIC = 0x414C5431;  // "ALT1"
static constexpr uint32_t RTC_BOOT_WORD = 32;          // after eboot OTA command area
struct RtcBootRecord {
  uint32_t magic;
  uint32_t count;
};

bool boot_rtc_read(uint8_t* value) {
  if (!value) return false;
  RtcBootRecord rec{};
  if (!ESP.rtcUserMemoryRead(RTC_BOOT_WORD, reinterpret_cast<uint32_t*>(&rec), sizeof(rec))) {
    return false;
  }
  if (rec.magic != RTC_BOOT_MAGIC || rec.count > 9) return false;
  *value = (uint8_t)rec.count;
  return true;
}

void boot_rtc_write(uint8_t value) {
  RtcBootRecord rec{RTC_BOOT_MAGIC, (uint32_t)(value % 10)};
  ESP.rtcUserMemoryWrite(RTC_BOOT_WORD, reinterpret_cast<uint32_t*>(&rec), sizeof(rec));
}

void config_load() {
  memset(&g_cfg, 0, sizeof(g_cfg));
  g_cfg.brightness = 80;
  g_cfg.night_start = 22;
  g_cfg.night_end = 7;
  g_cfg.night_brightness = 10;
  g_cfg.refresh_min = 20;
  g_cfg.active_app = 0;
  g_cfg.app_mode = 0;
  g_cfg.app_cycle_s = 30;

  if (g_fs_ok) {
    ensure_dir_path("/config/weather");
    ensure_dir_path("/config/common");
    move_config_file("/lon.json", "/config/weather/lon.json");
    move_config_file("/city.json", "/config/weather/city.json");
    move_config_file("/unit.json", "/config/weather/unit.json");
    move_config_file("/w_i.json", "/config/weather/w_i.json");
    move_config_file("/brt.json", "/config/common/brt.json");
    move_config_file("/timebrt.json", "/config/common/timebrt.json");
  }
  load_stock_defaults();
  load_alt_config();
}

bool config_save() {
  if (!g_fs_ok) return false;

  JsonDocument doc;
  doc["ssid"] = g_cfg.ssid;
  doc["pass"] = g_cfg.pass;
  doc["lat"] = g_cfg.lat;
  doc["lon"] = g_cfg.lon;
  doc["city"] = g_cfg.city;
  doc["unit"] = g_cfg.temp_unit;
  doc["brt"] = g_cfg.brightness;
  doc["nen"] = g_cfg.night_en;
  doc["nstart"] = g_cfg.night_start;
  doc["nend"] = g_cfg.night_end;
  doc["nb2"] = g_cfg.night_brightness;
  doc["tz_mode"] = g_cfg.tz_mode;
  doc["tz_min"] = g_cfg.tz_minutes;
  doc["refresh"] = g_cfg.refresh_min;
  doc["app"] = g_cfg.active_app;
  doc["app_mode"] = g_cfg.app_mode;
  doc["app_cycle_s"] = g_cfg.app_cycle_s;
  doc["log_enabled"] = g_cfg.log_enabled ? 1 : 0;

  File f = LittleFS.open("/alt.tmp", "w");
  if (!f) return false;
  size_t written = serializeJson(doc, f);
  f.close();
  if (written < 2) return false;

  LittleFS.remove("/alt.json");
  return LittleFS.rename("/alt.tmp", "/alt.json");
}

uint8_t boot_count_read() {
  if (!g_fs_ok) return 0;
  File f = LittleFS.open("/alt_boot", "r");
  if (!f) return 0;
  int c = f.read();
  f.close();
  if (c < '0' || c > '9') return 0;
  return (uint8_t)(c - '0');
}

void boot_count_write(uint8_t value) {
  if (!g_fs_ok) return;
  File f = LittleFS.open("/alt_boot", "w");
  if (!f) return;
  f.write((uint8_t)('0' + (value % 10)));
  f.close();
}
