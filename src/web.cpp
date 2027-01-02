#include "web.h"

#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <LittleFS.h>
#include <Updater.h>
#include <WiFiUdp.h>
#include <math.h>

#include "applog.h"
#include "assets/build_version.h"
#include "config.h"
#include "files.h"
#include "preview.h"
#include "finance.h"
#include "style.h"
#include "timesync.h"
#include "vlw.h"
#include "weather.h"
#include "webpage.h"

extern bool g_ap_mode;
extern char g_ap_ssid[32];
extern volatile bool g_need_full_redraw;
extern volatile int16_t g_tz_offset_sec;
extern volatile bool g_weather_dirty;
void app_request_reboot(uint32_t delay_ms);

static ESP8266WebServer server(80);
static DNSServer dns_server;
static bool g_web_started = false;
static bool g_dns_started = false;

static void copy_str(char* dst, size_t dst_size, const String& src) {
  if (!dst || dst_size == 0) return;
  snprintf(dst, dst_size, "%s", src.c_str());
}

static void send_json(JsonDocument& doc, int code = 200) {
  String out;
  serializeJson(doc, out);
  server.send(code, "application/json", out);
}

static const char* web_asset_type(const String& path) {
  if (path.endsWith(".html")) return "text/html; charset=utf-8";
  if (path.endsWith(".css")) return "text/css; charset=utf-8";
  if (path.endsWith(".js")) return "application/javascript; charset=utf-8";
  if (path.endsWith(".json")) return "application/json; charset=utf-8";
  if (path.endsWith(".svg")) return "image/svg+xml";
  if (path.endsWith(".png")) return "image/png";
  return "application/octet-stream";
}

static bool send_fs_file(const char* path, const char* type, bool gzip = false) {
  if (!g_fs_ok) return false;
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  if (f.isDirectory()) {
    f.close();
    return false;
  }
  server.sendHeader("Cache-Control", "no-cache");
  if (gzip) {
    server.sendHeader("Content-Encoding", "gzip");
    server.sendHeader("Vary", "Accept-Encoding");
  }
  server.send(200, type, f, f.size());
  f.close();
  return true;
}

// Web artifacts are stored gzip-compressed as <name>.gz. Prefer that copy,
// then accept an uncompressed fallback file if one exists.
static bool send_web_file(const char* logical, const char* type) {
  char gz[96];
  snprintf(gz, sizeof(gz), "%s.gz", logical);
  if (send_fs_file(gz, type, true)) return true;
  return send_fs_file(logical, type, false);
}

static bool map_web_path(const String& path, char* out, size_t cap) {
  const char* s = path.c_str();
  if (path.startsWith("/apps/")) {
    return snprintf(out, cap, "%s", s) > 0 && strlen(s) < cap;
  }
  if (path == "/index.html") return snprintf(out, cap, "/apps/common/index.html") < (int)cap;
  if (path.startsWith("/css/")) {
    return snprintf(out, cap, "/apps/common%s", s) > 0 && strlen(s) + 12 < cap;
  }
  if (path == "/js/overlay.js" || path == "/js/vlw-viewer.js" || path == "/js/help.js" ||
      path == "/js/app.js" || path == "/js/general-app.js" || path == "/js/preview-app.js") {
    return snprintf(out, cap, "/apps/common%s", s) > 0 && strlen(s) + 12 < cap;
  }
  if (path == "/js/icon-viewer.js" || path == "/js/style-app.js" || path == "/js/data-app.js") {
    return snprintf(out, cap, "/apps/weather%s", s) > 0 && strlen(s) + 13 < cap;
  }
  if (path == "/tabs/device.html" || path == "/tabs/general.html" || path == "/tabs/preview.html") {
    return snprintf(out, cap, "/apps/common%s", s) > 0 && strlen(s) + 12 < cap;
  }
  if (path == "/tabs/style.html" || path == "/tabs/data.html") {
    return snprintf(out, cap, "/apps/weather%s", s) > 0 && strlen(s) + 13 < cap;
  }
  return false;
}

static bool serve_web_asset(const String& path) {
  if (path != "/index.html" && !path.startsWith("/css/") && !path.startsWith("/js/") &&
      !path.startsWith("/tabs/") && !path.startsWith("/apps/")) {
    return false;
  }
  if (path.length() >= 80 || path.indexOf("..") >= 0 || path.indexOf('\\') >= 0 ||
      path.indexOf("//") >= 0) {
    return false;
  }
  char p[80], orig[80];
  snprintf(orig, sizeof(orig), "%s", path.c_str());
  if (!map_web_path(path, p, sizeof(p))) return false;
  const char* type = web_asset_type(path);
  if (send_web_file(p, type)) return true;
  return strcmp(p, orig) && send_web_file(orig, type);
}

static void handle_root() {
  if (send_web_file("/apps/common/index.html", "text/html; charset=utf-8")) return;
  if (send_web_file("/index.html", "text/html; charset=utf-8")) return;
  server.sendHeader("Content-Encoding", PAGE_HTML_ENC);
  server.sendHeader("Vary", "Accept-Encoding");
  server.send_P(200, "text/html", (PGM_P)PAGE_HTML_GZ, PAGE_HTML_GZ_LEN);
}

static void format_local_time(time_t utc, char* out, size_t cap) {
  if (utc <= 1600000000) {
    snprintf(out, cap, "no time");
    return;
  }
  int16_t off = (g_cfg.tz_mode == 1) ? (int16_t)(g_cfg.tz_minutes * 60) : g_tz_offset_sec;
  time_t lt = utc + off;
  struct tm t;
  gmtime_r(&lt, &t);
  snprintf(out, cap, "%04d-%02d-%02d %02d:%02d:%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
           t.tm_hour, t.tm_min, t.tm_sec);
}

static void fill_finance_colors_json(JsonObject o, const FinanceColors& c) {
  o["bg"] = c.bg;
  o["quotes_bg"] = c.quotes_bg;
  o["chart_bg"] = c.chart_bg;
  o["border"] = c.border;
  o["badge"] = c.badge;
  o["badge_text"] = c.badge_text;
  o["symbol"] = c.symbol;
  o["clock"] = c.clock;
  o["price"] = c.price;
  o["up"] = c.up;
  o["down"] = c.down;
  o["muted"] = c.muted;
  o["grid"] = c.grid;
  o["range"] = c.range;
  o["badge_auto"] = c.badge_auto;
}

static void handle_status() {
  JsonDocument d;
  d["ver"] = ALT_FW_VERSION;
  d["ap"] = g_ap_mode ? 1 : 0;
  d["ap_ssid"] = g_ap_ssid;
  d["ip"] = g_ap_mode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  d["rssi"] = g_ap_mode ? 0 : WiFi.RSSI();
  d["heap"] = ESP.getFreeHeap();
  uint32_t fw_size = ESP.getSketchSize();
  uint32_t free_sketch = ESP.getFreeSketchSpace();
  uint32_t fw_max = free_sketch > 0x1000 ? ((free_sketch - 0x1000) & 0xFFFFF000u) : 0;
  d["fw_size"] = fw_size;
  d["fw_max"] = fw_max;
  d["city"] = g_cfg.city;
  d["lat"] = g_cfg.lat;
  d["lon"] = g_cfg.lon;
  d["unit"] = g_cfg.temp_unit;
  d["brt"] = g_cfg.brightness;
  d["nen"] = g_cfg.night_en;
  d["nstart"] = g_cfg.night_start;
  d["nend"] = g_cfg.night_end;
  d["nb2"] = g_cfg.night_brightness;
  d["tzm"] = g_cfg.tz_mode;
  d["tzo"] = g_cfg.tz_minutes / 60.0f;
  d["ssid"] = g_cfg.ssid;
  d["refresh"] = g_cfg.refresh_min;
  d["log_enabled"] = g_cfg.log_enabled ? 1 : 0;
  d["sync_min"] = timesync_interval_ms() / 60000UL;
  d["sync_drift_ms"] = timesync_last_drift_us() / 1000;
  d["sync_skew_ppm"] = timesync_skew_mppm() / 1000.0f;
  d["syncs"] = timesync_sync_count();
  d["uptime_s"] = millis() / 1000UL;

  time_t now = time(nullptr);
  char tbuf[40];
  format_local_time(now, tbuf, sizeof(tbuf));
  d["time"] = tbuf;

  char wxbuf[40] = "never";
  if (g_weather_stats.attempted && now > 1600000000) {
    uint32_t age_s = (millis() - g_weather_stats.last_start_ms) / 1000UL;
    format_local_time(now - (time_t)age_s, wxbuf, sizeof(wxbuf));
  }
  d["weather_attempted"] = g_weather_stats.attempted ? 1 : 0;
  d["weather_ok"] = g_weather_stats.ok ? 1 : 0;
  d["weather_http"] = g_weather_stats.http_code;
  d["weather_at"] = wxbuf;
  d["weather_ms"] = g_weather_stats.duration_ms;
  d["weather_requests"] = g_weather_stats.requests;
  d["weather_ok_count"] = g_weather_stats.ok_count;
  d["weather_failures"] = g_weather_stats.fail_count;
  d["weather_valid"] = g_weather.valid ? 1 : 0;
  d["weather_age_s"] = g_weather.valid ? (millis() - g_weather.fetched_ms) / 1000UL : 0;
  d["weather_scheme"] = "http";
  d["weather_host"] = "api.open-meteo.com";
  d["weather_port"] = 80;
  d["weather_path"] = "/v1/forecast";
  d["weather_timeout_ms"] = 8000;
  d["weather_connect_timeout_ms"] = 1500;

  d["app"] = g_cfg.active_app;
  d["app_mode"] = g_cfg.app_mode;
  d["app_cycle_s"] = g_cfg.app_cycle_s;
  JsonArray fin_syms = d["fin_symbols"].to<JsonArray>();
  for (uint8_t i = 0; i < finance_symbol_count(); i++) fin_syms.add(finance_symbol_at(i));
  d["fin_cycle_s"] = finance_cycle_seconds();
  d["fin_refresh_min"] = finance_refresh_minutes();
  d["fin_row_gap"] = finance_row_gap();
  d["fin_stay"] = finance_stay_index();
  fill_finance_colors_json(d["fin_colors"].to<JsonObject>(), finance_colors());
  d["fin_current"] = finance_current_symbol();
  double fp = 0, fpc = 0, fpa = 0;
  if (finance_current_quote(&fp, &fpc, &fpa)) {
    d["fin_valid"] = 1;
    d["fin_price"] = fp;
    d["fin_change_pct"] = fpc;
    d["fin_change_abs"] = fpa;
  } else {
    d["fin_valid"] = 0;
  }
  send_json(d);
}

static void handle_finance_get() {
  JsonDocument d;
  JsonArray syms = d["symbols"].to<JsonArray>();
  for (uint8_t i = 0; i < finance_symbol_count(); i++) syms.add(finance_symbol_at(i));
  d["cycle_s"] = finance_cycle_seconds();
  d["refresh_min"] = finance_refresh_minutes();
  d["row_gap"] = finance_row_gap();
  d["stay"] = finance_stay_index();
  fill_finance_colors_json(d["colors"].to<JsonObject>(), finance_colors());
  send_json(d);
}

static void handle_apps_get() {
  JsonDocument d;
  d["mode"] = g_cfg.app_mode;
  d["app"] = g_cfg.active_app;
  d["cycle_s"] = g_cfg.app_cycle_s;
  send_json(d);
}

static void handle_apps_post() {
  uint8_t mode = server.arg("mode").toInt() ? 1 : 0;
  uint8_t app = server.arg("app").toInt() ? 1 : 0;
  uint16_t cycle = (uint16_t)constrain(server.arg("cycle").toInt(), 5, 3600);
  const uint8_t old_app = g_cfg.active_app;
  g_cfg.app_mode = mode;
  if (mode == 0 || server.hasArg("app")) g_cfg.active_app = app;
  g_cfg.app_cycle_s = cycle;
  config_save();
  g_need_full_redraw = true;
  if (g_cfg.active_app != old_app && g_cfg.active_app == 1) finance_ui_invalidate();
  server.send(200, "text/plain", "OK");
}

static void handle_finance_post() {
  if (!server.hasArg("symbols")) {
    server.send(400, "text/plain", "Missing symbols");
    return;
  }
  uint8_t cycle = (uint8_t)constrain(server.arg("cycle").toInt(), 3, 60);
  uint8_t refresh = (uint8_t)constrain(server.arg("refresh").toInt(), 1, 60);
  int8_t stay = (int8_t)server.arg("stay").toInt();
  if (server.arg("stay").length() == 0) stay = -1;
  int row_gap = server.hasArg("row_gap") ? server.arg("row_gap").toInt() : -1;
  FinanceColors colors = finance_colors();
  bool has_colors = false;
  static const char* COLOR_KEYS[] = {"bg",       "quotes_bg", "chart_bg", "border",
                                     "badge",    "badge_text", "symbol",   "clock",
                                     "price",    "up",         "down",     "muted",
                                     "grid",     "range"};
  uint16_t* COLOR_FIELDS[] = {&colors.bg,     &colors.quotes_bg, &colors.chart_bg, &colors.border,
                              &colors.badge,  &colors.badge_text, &colors.symbol,   &colors.clock,
                              &colors.price,  &colors.up,         &colors.down,     &colors.muted,
                              &colors.grid,   &colors.range};
  for (uint8_t i = 0; i < sizeof(COLOR_KEYS) / sizeof(COLOR_KEYS[0]); i++) {
    if (server.hasArg(COLOR_KEYS[i])) {
      *COLOR_FIELDS[i] = (uint16_t)strtoul(server.arg(COLOR_KEYS[i]).c_str(), nullptr, 10);
      has_colors = true;
    }
  }
  if (server.hasArg("panel")) {
    uint16_t panel = (uint16_t)strtoul(server.arg("panel").c_str(), nullptr, 10);
    if (!server.hasArg("quotes_bg")) colors.quotes_bg = panel;
    if (!server.hasArg("chart_bg")) colors.chart_bg = panel;
    has_colors = true;
  }
  if (server.hasArg("badge_auto")) {
    colors.badge_auto = server.arg("badge_auto").toInt() != 0;
    has_colors = true;
  }
  if (!finance_set_config(server.arg("symbols"), cycle, refresh, stay,
                          has_colors ? &colors : nullptr, row_gap)) {
    server.send(400, "text/plain", "No valid symbols");
    return;
  }
  server.send(200, "text/plain", "OK");
}

static void handle_config() {
  bool location_changed = false;
  uint8_t old_unit = g_cfg.temp_unit;

  if (server.hasArg("lat") && server.hasArg("lon")) {
    float lat = server.arg("lat").toFloat();
    float lon = server.arg("lon").toFloat();
    if (lat >= -90.0f && lat <= 90.0f && lon >= -180.0f && lon <= 180.0f) {
      if (!g_cfg.has_location || fabsf(lat - g_cfg.lat) > 1e-4f || fabsf(lon - g_cfg.lon) > 1e-4f) {
        location_changed = true;
      }
      g_cfg.lat = lat;
      g_cfg.lon = lon;
      g_cfg.has_location = true;
    }
  }
  if (server.hasArg("city") && server.arg("city").length() && server.arg("city") != "—") {
    copy_str(g_cfg.city, sizeof(g_cfg.city), server.arg("city"));
  }
  if (server.hasArg("unit")) g_cfg.temp_unit = server.arg("unit").toInt() ? 1 : 0;
  if (server.hasArg("brt")) g_cfg.brightness = (uint8_t)constrain(server.arg("brt").toInt(), 0, 100);
  if (server.hasArg("nen")) g_cfg.night_en = server.arg("nen").toInt() ? 1 : 0;
  if (server.hasArg("nstart")) g_cfg.night_start = (uint8_t)constrain(server.arg("nstart").toInt(), 0, 23);
  if (server.hasArg("nend")) g_cfg.night_end = (uint8_t)constrain(server.arg("nend").toInt(), 0, 23);
  if (server.hasArg("nb2"))
    g_cfg.night_brightness = (uint8_t)constrain(server.arg("nb2").toInt(), 0, 100);
  if (server.hasArg("tzm")) g_cfg.tz_mode = server.arg("tzm").toInt() ? 1 : 0;
  if (server.hasArg("tzo")) {
    g_cfg.tz_minutes = (int16_t)constrain((int)lroundf(server.arg("tzo").toFloat() * 60.0f), -840, 840);
  }
  if (server.hasArg("refresh")) {
    g_cfg.refresh_min = (uint16_t)constrain(server.arg("refresh").toInt(), 5, 240);
  }

  config_save();
  if (location_changed) g_weather_dirty = true;
  if (location_changed || old_unit != g_cfg.temp_unit) g_need_full_redraw = true;
  server.send(200, "text/plain", "OK");
}

static void handle_wifi() {
  if (!server.hasArg("ssid") || !server.arg("ssid").length()) {
    server.send(400, "text/plain", "SSID is required");
    return;
  }
  copy_str(g_cfg.ssid, sizeof(g_cfg.ssid), server.arg("ssid"));
  if (server.hasArg("pass")) copy_str(g_cfg.pass, sizeof(g_cfg.pass), server.arg("pass"));
  config_save();
  boot_count_write(0);
  boot_rtc_write(0);
  server.send(200, "text/plain", "Saved, restarting...");
  app_request_reboot(800);
}

static void handle_scan() {
  int n = WiFi.scanNetworks();
  JsonDocument d;
  JsonArray arr = d.to<JsonArray>();
  String seen[12];
  int count = 0;
  // Pick the strongest 12 unique SSIDs; WiFi.scanNetworks returns results sorted by RSSI on ESP8266.
  for (int i = 0; i < n && count < 12; i++) {
    String name = WiFi.SSID(i);
    if (name.length() == 0) continue;
    bool dup = false;
    for (int j = 0; j < count; j++) {
      if (seen[j] == name) {
        dup = true;
        break;
      }
    }
    if (dup) continue;
    seen[count++] = name;
    JsonObject o = arr.add<JsonObject>();
    o["s"] = name;
    o["r"] = WiFi.RSSI(i);
    o["e"] = (WiFi.encryptionType(i) != ENC_TYPE_NONE) ? 1 : 0;
  }
  WiFi.scanDelete();
  send_json(d);
}

static void handle_search() {
  String q = server.arg("q");
  String out;
  if (q.length() && weather_geocode(q.c_str(), out)) {
    server.send(200, "application/json", out);
  } else {
    server.send(200, "application/json", "[]");
  }
}

static void handle_reboot() {
  boot_count_write(0);
  boot_rtc_write(0);
  server.send(200, "text/plain", "Rebooting...");
  app_request_reboot(400);
}

static void handle_apmode() {
  boot_count_write(3);
  boot_rtc_write(3);
  server.send(200, "text/plain", "Restarting in AP setup mode...");
  app_request_reboot(400);
}

static bool g_ota_started = false;
static bool g_ota_bad = false;
static uint32_t g_ota_offset = 0;

static void handle_update_done() {
  server.sendHeader("Connection", "close");
  String msg;
  bool ok = false;
  if (g_ota_bad) {
    msg = "Update failed: rejected (not a combined eboot+app image, wrong header, or not enough space)";
  } else if (!g_ota_started) {
    msg = "Update failed: no firmware file uploaded";
  } else if (Update.hasError()) {
    msg = String("Update failed: ") + Update.getErrorString();
  } else {
    ok = true;
    msg = "Update OK, rebooting...";
  }
  server.send(200, "text/plain", msg);
  g_ota_started = false;
  g_ota_bad = false;
  g_ota_offset = 0;
  if (ok) {
    boot_count_write(0);
    boot_rtc_write(0);
    app_request_reboot(500);
  }
}

static void handle_update_upload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    WiFiUDP::stopAll();
    g_ota_started = false;
    g_ota_bad = false;
    g_ota_offset = 0;
    Serial.printf("OTA start: %s\n", up.filename.c_str());
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (g_ota_bad) {
      g_ota_offset += up.currentSize;
      return;
    }
    if (!g_ota_started) {
      // Combined images start with the stock ESP8266 eboot (entry 0x4010f480).
      // An app-only PlatformIO bin copied to 0x0 would brick the device: reject it.
      bool hdr_ok = up.currentSize >= 8 && up.buf[0] == 0xE9;
      uint32_t entry = 0;
      if (hdr_ok) memcpy(&entry, up.buf + 4, 4);
      if (!hdr_ok || entry != 0x4010F480) {
        g_ota_bad = true;
        g_ota_offset += up.currentSize;
        Serial.println("OTA rejected: missing eboot header (need combined image)");
        return;
      }
      uint32_t maxSketchSpace = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
      if (!Update.begin(maxSketchSpace)) {
        g_ota_bad = true;
        g_ota_offset += up.currentSize;
        Serial.printf("OTA begin failed: %s\n", Update.getErrorString().c_str());
        return;
      }
      g_ota_started = true;
    }
    // The app image must start at offset 0x1000 with a valid header magic.
    if (g_ota_offset <= 0x1000 && g_ota_offset + up.currentSize > 0x1000) {
      if (up.buf[0x1000 - g_ota_offset] != 0xE9) {
        g_ota_bad = true;
        Update.end(false);
        g_ota_offset += up.currentSize;
        Serial.println("OTA rejected: no app header at 0x1000");
        return;
      }
    }
    if (Update.write(up.buf, up.currentSize) != up.currentSize) {
      Serial.printf("OTA write failed: %s\n", Update.getErrorString().c_str());
    }
    g_ota_offset += up.currentSize;
  } else if (up.status == UPLOAD_FILE_END) {
    if (g_ota_bad || !g_ota_started) {
      g_ota_bad = true;
      if (g_ota_started) Update.end(false);
      Serial.println("OTA rejected");
      return;
    }
    if (Update.end(true)) {
      Serial.printf("OTA success: %u bytes (%u written)\n", up.totalSize, g_ota_offset);
    } else {
      Serial.printf("OTA end failed: %s\n", Update.getErrorString().c_str());
      g_ota_bad = true;
    }
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    g_ota_bad = true;
    if (g_ota_started) Update.end(false);
    Serial.println("OTA aborted");
  }
  yield();
}


static void style_el_json(JsonObject o, const ElementStyle& e) {
  o["f"] = e.font;
  o["s"] = e.size;
  o["w"] = e.weight;
  o["c"] = e.color;
}

static void fill_style_json(JsonDocument& d, const AltStyle& s) {
  JsonArray fonts = d["fonts"].to<JsonArray>();
  JsonArray font_ids = d["font_ids"].to<JsonArray>();
  for (uint8_t i = 0; i < vlw_font_count(); i++) {
    uint8_t id = vlw_font_id_at(i);
    fonts.add(vlw_font_name(id));
    font_ids.add(id);
  }
  JsonArray themes = d["themes"].to<JsonArray>();
  for (uint8_t i = 0; i < style_theme_count(); i++) themes.add(style_theme_name_at(i));
  d["theme"] = style_theme_name();
  style_el_json(d["clock"].to<JsonObject>(), s.el[EL_CLOCK]);
  style_el_json(d["seconds"].to<JsonObject>(), s.el[EL_SECONDS]);
  style_el_json(d["date"].to<JsonObject>(), s.el[EL_DATE]);
  style_el_json(d["date_day"].to<JsonObject>(), s.el[EL_DATE_DAY]);
  style_el_json(d["day"].to<JsonObject>(), s.el[EL_DAY]);
  style_el_json(d["high"].to<JsonObject>(), s.el[EL_HIGH]);
  style_el_json(d["low"].to<JsonObject>(), s.el[EL_LOW]);
  style_el_json(d["curtemp"].to<JsonObject>(), s.el[EL_CUR_TEMP]);
  d["accent"] = s.clock_accent;
  d["border"] = s.border;
  d["bg"] = s.bg;
  d["cur_icon"] = s.cur_icon_size;
  d["fc_icon"] = s.fc_icon_size;
  d["bottom_margin"] = s.bottom_margin;
}

static void handle_style_get() {
  JsonDocument d;
  fill_style_json(d, g_style);
  send_json(d);
}

static void handle_style_defaults_get() {
  AltStyle defaults;
  style_get_defaults(defaults);
  JsonDocument d;
  fill_style_json(d, defaults);
  send_json(d);
}

static void style_el_read(JsonVariantConst v, ElementStyle& e) {
  if (!v.is<JsonObjectConst>()) return;
  e.font = (uint8_t)(v["f"] | (int)e.font);
  e.size = (uint8_t)(v["s"] | (int)e.size);
  e.weight = (uint8_t)(v["w"] | (int)e.weight);
  e.color = (uint16_t)(v["c"] | (int)e.color);
}

static bool apply_style_json(const char* json) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) return false;
  AltStyle next = g_style;
  style_el_read(doc["clock"], next.el[EL_CLOCK]);
  style_el_read(doc["seconds"], next.el[EL_SECONDS]);
  style_el_read(doc["date"], next.el[EL_DATE]);
  style_el_read(doc["date_day"], next.el[EL_DATE_DAY]);
  style_el_read(doc["day"], next.el[EL_DAY]);
  style_el_read(doc["high"], next.el[EL_HIGH]);
  style_el_read(doc["low"], next.el[EL_LOW]);
  style_el_read(doc["curtemp"], next.el[EL_CUR_TEMP]);
  next.clock_accent = (uint16_t)(doc["accent"] | (int)next.clock_accent);
  next.border = (uint16_t)(doc["border"] | (int)next.border);
  next.bg = (uint16_t)(doc["bg"] | (int)next.bg);
  next.cur_icon_size = (uint8_t)(doc["cur_icon"] | (int)next.cur_icon_size);
  next.fc_icon_size = (uint8_t)(doc["fc_icon"] | (int)next.fc_icon_size);
  next.bottom_margin = (uint8_t)(doc["bottom_margin"] | (int)next.bottom_margin);
  g_style = next;
  style_validate();
  style_clear_theme();
  style_save();
  g_need_full_redraw = true;
  return true;
}

static void handle_style_post() {
  if (!server.hasArg("plain")) {
    server.send(400, "text/plain", "Missing JSON body");
    return;
  }
  if (!apply_style_json(server.arg("plain").c_str())) {
    server.send(400, "text/plain", "Invalid JSON");
    return;
  }
  server.send(200, "text/plain", "OK");
}

static void handle_theme_post() {
  if (!server.hasArg("name")) {
    server.send(400, "text/plain", "Missing theme name");
    return;
  }
  if (!style_apply_theme(server.arg("name").c_str())) {
    server.send(404, "text/plain", "Unknown theme");
    return;
  }
  style_save();
  g_need_full_redraw = true;
  server.send(200, "text/plain", "OK");
}

static char g_style_up_buf[2048];
static uint16_t g_style_up_len = 0;
static bool g_style_up_bad = false;

static void handle_style_upload_upload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    g_style_up_len = 0;
    g_style_up_bad = false;
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (g_style_up_bad) return;
    if ((uint32_t)g_style_up_len + up.currentSize >= sizeof(g_style_up_buf)) {
      g_style_up_bad = true;
      return;
    }
    memcpy(g_style_up_buf + g_style_up_len, up.buf, up.currentSize);
    g_style_up_len += up.currentSize;
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    g_style_up_bad = true;
  }
  yield();
}

static void handle_style_upload_done() {
  if (g_style_up_bad) {
    server.send(400, "text/plain", "Style upload failed: file too large");
    g_style_up_bad = false;
    g_style_up_len = 0;
    return;
  }
  const char* body = nullptr;
  if (g_style_up_len > 0) {
    g_style_up_buf[g_style_up_len] = '\0';
    body = g_style_up_buf;
  } else if (server.hasArg("plain")) {
    body = server.arg("plain").c_str();
  }
  bool ok = body && apply_style_json(body);
  g_style_up_len = 0;
  server.send(ok ? 200 : 400, "text/plain", ok ? "OK" : "Style upload failed: invalid JSON");
}

static void handle_log_post() {
  const bool en = server.arg("enabled").toInt() != 0;
  g_cfg.log_enabled = en ? 1 : 0;
  config_save();
  applog_set_enabled(en);
  server.send(200, "text/plain", "OK");
}

static void handle_not_found() {
  if (server.method() == HTTP_GET) {
    String path = server.uri();
    if (path == "/index.html" || path.startsWith("/css/") || path.startsWith("/js/") ||
        path.startsWith("/tabs/") || path.startsWith("/apps/")) {
      if (serve_web_asset(path)) return;
      server.send(404, "text/plain", "Not found");
      return;
    }
    if (g_ap_mode) {
      server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
      server.send(302, "text/plain", "");
      return;
    }
  }
  server.send(404, "text/plain", "Not found");
}

void web_begin() {
  if (g_web_started) return;

  server.on("/", HTTP_GET, handle_root);
  server.on("/api/status", HTTP_GET, handle_status);
  server.on("/api/preview", HTTP_GET, []() { preview_stream(server); });
  server.on("/api/config", HTTP_POST, handle_config);
  server.on("/api/finance", HTTP_GET, handle_finance_get);
  server.on("/api/finance", HTTP_POST, handle_finance_post);
  server.on("/api/apps", HTTP_GET, handle_apps_get);
  server.on("/api/apps", HTTP_POST, handle_apps_post);
  server.on("/api/style", HTTP_GET, handle_style_get);
  server.on("/api/style/defaults", HTTP_GET, handle_style_defaults_get);
  server.on("/api/style", HTTP_POST, handle_style_post);
  server.on("/api/style/upload", HTTP_POST, handle_style_upload_done, handle_style_upload_upload);
  server.on("/api/theme", HTTP_POST, handle_theme_post);
  server.on("/api/wifi", HTTP_POST, handle_wifi);
  server.on("/api/scan", HTTP_GET, handle_scan);
  server.on("/api/search", HTTP_GET, handle_search);
  server.on("/api/log", HTTP_POST, handle_log_post);
  server.on("/api/reboot", HTTP_POST, handle_reboot);
  server.on("/api/apmode", HTTP_POST, handle_apmode);
  files_register(server);
  server.on("/update", HTTP_POST, handle_update_done, handle_update_upload);
  server.onNotFound(handle_not_found);
  server.begin();
  g_web_started = true;

  if (g_ap_mode) {
    dns_server.start(53, "*", WiFi.softAPIP());
    g_dns_started = true;
  }
}

void web_loop() {
  static bool in_loop = false;
  if (in_loop) return;
  in_loop = true;
  if (g_web_started) server.handleClient();
  if (g_dns_started) dns_server.processNextRequest();
  in_loop = false;
}
