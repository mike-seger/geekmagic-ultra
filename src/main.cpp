#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <LittleFS.h>
#include <sys/time.h>
#include <time.h>

#include "assets/build_version.h"
#include "applog.h"
#include "config.h"
#include "finance.h"
#include "style.h"
#include "timesync.h"
#include "ui.h"
#include "weather.h"
#include "web.h"

bool g_ap_mode = false;
char g_ap_ssid[32] = "";
volatile bool g_need_full_redraw = false;
volatile int16_t g_tz_offset_sec = 0;
volatile bool g_weather_dirty = false;

static bool g_reboot_pending = false;
static uint32_t g_reboot_at = 0;
static bool g_force_ap = false;
static bool g_wifi_started = false;
static bool g_sta_ok = false;
static uint32_t g_wifi_connect_start = 0;
static uint32_t g_last_wifi_retry = 0;
static uint32_t g_weather_next_try = 0;
static uint32_t g_weather_retry_ms = 15000;
static uint32_t g_last_weather_ok = 0;
static uint32_t g_boot_ms = 0;
static bool g_boot_counter_cleared = false;
static bool g_ui_drawn = false;
static bool g_redraw_scheduled = false;
static uint32_t g_redraw_due = 0;
static int g_last_sec = -1, g_last_min = -1, g_last_hour = -1, g_last_day = -1;
static uint32_t g_last_bright_check = 0;
static uint8_t g_applied_brightness = 255;
static bool g_no_city_shown = false;
static uint32_t g_hold_ui_until = 0;
static uint8_t g_last_app = 255;
static uint8_t g_last_app_mode = 255;
static uint16_t g_last_app_cycle_s = 0;
static uint32_t g_app_next_switch = 0;

void ui_request_full_redraw(uint32_t delay_ms) {
  g_redraw_due = millis() + delay_ms;
  g_redraw_scheduled = true;
}

void app_request_reboot(uint32_t delay_ms) {
  g_reboot_pending = true;
  g_reboot_at = millis() + delay_ms;
}

static bool system_time_valid() { return time(nullptr) > 1600000000; }

static void local_tm(struct tm* out) {
  time_t t = time(nullptr);
  int16_t off = (g_cfg.tz_mode == 1) ? (int16_t)(g_cfg.tz_minutes * 60) : g_tz_offset_sec;
  time_t lt = t + off;
  gmtime_r(&lt, out);
}

static void start_ap() {
  g_ap_mode = true;
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);
  uint32_t chip = ESP.getChipId() & 0xFFFFFF;
  snprintf(g_ap_ssid, sizeof(g_ap_ssid), "SmallTV-ALT-%06X", chip);
  WiFi.softAP(g_ap_ssid);
  Serial.printf("AP mode: %s at %s\n", g_ap_ssid, WiFi.softAPIP().toString().c_str());
  ui_show_message("Wi-Fi setup mode", g_ap_ssid, "open http://192.168.4.1");
  web_begin();
}

static void start_sta() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  WiFi.hostname("smalltv-ultra-alt");
  WiFi.begin(g_cfg.ssid, g_cfg.pass);
  g_wifi_started = true;
  g_wifi_connect_start = millis();
  Serial.printf("Connecting to WiFi '%s'\n", g_cfg.ssid);
  ui_show_message("Connecting Wi-Fi...", g_cfg.ssid);
}

static uint32_t next_weather_retry() {
  if (g_weather_retry_ms < 300000) g_weather_retry_ms *= 2;
  if (g_weather_retry_ms > 300000) g_weather_retry_ms = 300000;
  g_weather_next_try = millis() + g_weather_retry_ms;
  return g_weather_retry_ms;
}

static bool try_fetch_weather() {
  if (!g_cfg.has_location) {
    if (g_cfg.city_query[0]) {
      ui_show_message("Looking up city...", g_cfg.city_query);
      float la = 0, lo = 0;
      char nm[40] = "";
      if (weather_geocode_first(g_cfg.city_query, la, lo, nm, sizeof(nm))) {
        g_cfg.lat = la;
        g_cfg.lon = lo;
        g_cfg.has_location = true;
        snprintf(g_cfg.city, sizeof(g_cfg.city), "%s", nm);
        config_save();
      }
    }
    if (!g_cfg.has_location) {
      if (!g_no_city_shown) {
        g_no_city_shown = true;
        char url[40];
        snprintf(url, sizeof(url), "http://%s/", WiFi.localIP().toString().c_str());
        ui_show_message("No city configured", url, "Open the web page");
      }
      next_weather_retry();
      return false;
    }
  }

  if (weather_fetch(g_cfg.lat, g_cfg.lon)) {
    g_last_weather_ok = millis();
    g_weather_retry_ms = 15000;
    g_weather_next_try = millis() + 15000;
    if (g_cfg.tz_mode == 0) g_tz_offset_sec = g_weather.tz_offset_sec;

    // If NTP is blocked, use the weather server's HTTP Date header (exact UTC).
    if (!system_time_valid() && g_weather.has_http_date) {
      struct timeval tv;
      tv.tv_sec = g_weather.http_date_utc + (long)((millis() - g_weather.fetched_ms) / 1000);
      tv.tv_usec = 0;
      settimeofday(&tv, nullptr);
      Serial.println("Time set from HTTP Date header");
    }

    g_no_city_shown = false;
    g_need_full_redraw = true;
    Serial.printf("Weather ok: icon=%u now=%dC d1=%dC d2=%dC d3=%dC\n", g_weather.cur_icon,
                  g_weather.cur_temp, g_weather.days[1].tmax, g_weather.days[2].tmax,
                  g_weather.days[3].tmax);
    return true;
  }
  Serial.println("Weather fetch failed");
  next_weather_retry();
  return false;
}

static void update_ui() {
  if (!g_weather.valid || !system_time_valid()) return;
  // Keep the "Connected" / IP boot screen visible for five seconds.
  if (!g_ui_drawn && (int32_t)(millis() - g_hold_ui_until) < 0) return;

  struct tm lt;
  local_tm(&lt);
  int day = lt.tm_year * 400 + (lt.tm_mon + 1) * 31 + lt.tm_mday;

  if (!g_ui_drawn || g_need_full_redraw) {
    g_need_full_redraw = false;
    ui_draw_full(lt, g_weather);
    g_ui_drawn = true;
    g_last_sec = lt.tm_sec;
    g_last_min = lt.tm_min;
    g_last_hour = lt.tm_hour;
    g_last_day = day;
    return;
  }

  if (day != g_last_day) {
    g_last_day = day;
    if (ui_draw_date(lt)) {
      g_need_full_redraw = true;
      return;
    }
  }
  if (lt.tm_hour != g_last_hour || lt.tm_min != g_last_min) {
    ui_draw_time(lt.tm_hour, lt.tm_min, lt.tm_sec);
    g_last_hour = lt.tm_hour;
    g_last_min = lt.tm_min;
    g_last_sec = lt.tm_sec;
  } else if (lt.tm_sec != g_last_sec) {
    ui_draw_seconds(lt.tm_sec);
    g_last_sec = lt.tm_sec;
  }
}

static void update_brightness() {
  if (millis() - g_last_bright_check < 1000) return;
  g_last_bright_check = millis();

  uint8_t target = g_cfg.brightness;
  if (g_cfg.night_en && system_time_valid()) {
    struct tm lt;
    local_tm(&lt);
    uint8_t h = (uint8_t)lt.tm_hour;
    bool night;
    if (g_cfg.night_start <= g_cfg.night_end) {
      night = (h >= g_cfg.night_start && h < g_cfg.night_end);
    } else {
      night = (h >= g_cfg.night_start || h < g_cfg.night_end);
    }
    if (night) target = g_cfg.night_brightness;
  }

  if (target != g_applied_brightness) {
    g_applied_brightness = target;
    ui_set_brightness(target);
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println();
  Serial.println("SmallTV Ultra - Mutli-App firmware " ALT_FW_VERSION);
  g_boot_ms = millis();
  style_set_defaults();

  // Use RTC memory before touching flash or the display. If a fault prevents
  // even LittleFS from mounting, three resets still land in the rescue AP.
  uint8_t rtc_boot = 0;
  bool rtc_valid = boot_rtc_read(&rtc_boot);
  if (rtc_valid && rtc_boot >= 3) {
    boot_rtc_write(0);
    Serial.println("Recovery: repeated resets detected, starting AP without display or filesystem");
    g_force_ap = true;
    start_ap();
    return;
  }
  boot_rtc_write(rtc_valid ? (uint8_t)(rtc_boot + 1) : 1);

  LittleFSConfig fs_cfg(false);  // never auto-format: keep the stock fonts/icons
  LittleFS.setConfig(fs_cfg);
  g_fs_ok = LittleFS.begin();
  Serial.printf("LittleFS %s\n", g_fs_ok ? "mounted" : "not available");

  uint8_t boot_count = boot_count_read();
  bool safe_mode = boot_count >= 3;
  if (safe_mode) {
    boot_count_write(0);
    boot_rtc_write(0);
    Serial.println("Recovery: repeated boot failures or forced AP setup mode");
  } else {
    boot_count_write(boot_count + 1);
  }

  config_load();
  style_load();
  finance_begin();
  g_tz_offset_sec = (g_cfg.tz_mode == 1) ? (int16_t)(g_cfg.tz_minutes * 60) : 0;
  applog_init();

  if (safe_mode) {
    // Never touch the display here: a broken display path must not prevent
    // the rescue AP and web server from coming up.
    g_force_ap = true;
    start_ap();
    return;
  }

  ui_begin();
  ui_set_brightness(g_cfg.brightness);
  g_applied_brightness = g_cfg.brightness;
  ui_show_message("SmallTV Ultra - Mutli-App", "firmware " ALT_FW_VERSION, "starting...");

  if (g_force_ap || !g_cfg.ssid[0]) {
    start_ap();
  } else {
    start_sta();
  }
}

void loop() {
  web_loop();
  const uint32_t now_ms = millis();
  if (g_cfg.app_mode != g_last_app_mode || g_cfg.app_cycle_s != g_last_app_cycle_s) {
    g_last_app_mode = g_cfg.app_mode;
    g_last_app_cycle_s = g_cfg.app_cycle_s;
    g_app_next_switch = now_ms + (uint32_t)g_cfg.app_cycle_s * 1000UL;
  }
  if (g_cfg.app_mode == 1 && (int32_t)(now_ms - g_app_next_switch) >= 0) {
    g_cfg.active_app = g_cfg.active_app ? 0 : 1;
    g_app_next_switch = now_ms + (uint32_t)g_cfg.app_cycle_s * 1000UL;
  }
  if (g_cfg.active_app != g_last_app) {
    g_last_app = g_cfg.active_app;
    g_need_full_redraw = true;
    if (g_cfg.active_app == 1) finance_ui_invalidate();
    if (g_cfg.app_mode == 1) g_app_next_switch = now_ms + (uint32_t)g_cfg.app_cycle_s * 1000UL;
  }
  timesync_loop();

  if (g_reboot_pending && (int32_t)(millis() - g_reboot_at) >= 0) {
    Serial.println("Rebooting...");
    ESP.restart();
  }

  // Wi-Fi connection state machine
  if (!g_ap_mode) {
    if (!g_sta_ok && g_wifi_started) {
      if (WiFi.status() == WL_CONNECTED) {
        g_sta_ok = true;
        Serial.printf("WiFi connected: %s\n", WiFi.localIP().toString().c_str());
        MDNS.begin("smalltv-ultra-alt");
        MDNS.addService("http", "tcp", 80);
        configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
        web_begin();
        // Let the configuration page/APIs come up before the first weather
        // request; upstream outages must not delay web access.
        g_weather_retry_ms = 15000;
        g_weather_next_try = millis() + 2000;
        ui_show_message("Connected", WiFi.localIP().toString().c_str(),
                        g_cfg.active_app ? "Loading finance..." : "Loading weather...");
        g_hold_ui_until = millis() + 5000;
      } else if (millis() - g_wifi_connect_start > 25000) {
        Serial.println("WiFi connect timeout");
        start_ap();
      }
    } else if (g_sta_ok && WiFi.status() != WL_CONNECTED) {
      if (millis() - g_last_wifi_retry > 30000) {
        g_last_wifi_retry = millis();
        Serial.println("WiFi lost, reconnecting...");
        WiFi.disconnect();
        WiFi.begin(g_cfg.ssid, g_cfg.pass);
      }
    }
  }

  // Weather refresh (only while the weather/clock app is active)
  if (g_cfg.active_app == 0 && g_sta_ok && !g_ap_mode) {
    uint32_t interval = (uint32_t)g_cfg.refresh_min * 60000UL;
    if (g_weather_dirty) {
      g_weather_dirty = false;
      try_fetch_weather();
    } else if (!g_weather.valid) {
      if ((int32_t)(millis() - g_weather_next_try) >= 0) try_fetch_weather();
    } else if (millis() - g_last_weather_ok > interval &&
               (int32_t)(millis() - g_weather_next_try) >= 0) {
      try_fetch_weather();
    }
  }

  if (g_sta_ok) MDNS.update();
  if (g_redraw_scheduled && (int32_t)(millis() - g_redraw_due) >= 0) {
    g_redraw_scheduled = false;
    g_need_full_redraw = true;
  }
  if (ui_is_ready()) {
    if (g_cfg.active_app == 1) {
      if (g_sta_ok && !g_ap_mode) {
        finance_loop();
        if ((int32_t)(millis() - g_hold_ui_until) >= 0) {
          finance_ui_update(g_need_full_redraw);
          g_need_full_redraw = false;
        }
      }
    } else {
      update_ui();
    }
    update_brightness();
  }

  applog_loop();

  // A stable run clears the power-cycle recovery counter.
  if (!g_boot_counter_cleared && g_sta_ok && millis() - g_boot_ms > 60000) {
    g_boot_counter_cleared = true;
    boot_count_write(0);
    boot_rtc_write(0);
  }

  yield();
}
