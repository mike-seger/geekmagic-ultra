#pragma once
#include <Arduino.h>
#include <LittleFS.h>

struct Settings {
  char ssid[33];
  char pass[65];
  bool has_location;
  float lat;
  float lon;
  char city[40];        // display name, e.g. "Berlin, Germany"
  char city_query[40];  // fallback geocoding query from stock config
  uint8_t temp_unit;    // 0 = °C, 1 = °F
  uint8_t brightness;   // 0..100
  uint8_t night_en;
  uint8_t night_start;  // hour 0..23
  uint8_t night_end;    // hour 0..23
  uint8_t night_brightness;
  uint8_t tz_mode;      // 0 = auto (weather API offset), 1 = manual
  int16_t tz_minutes;   // manual UTC offset in minutes
  uint16_t refresh_min; // weather refresh interval, minutes
  uint8_t active_app;   // 0 = weather clock, 1 = finance
  uint8_t app_mode;     // 0 = stay on active_app, 1 = cycle apps
  uint16_t app_cycle_s; // app cycle interval in seconds
  uint8_t log_enabled;  // 0 = off, 1 = write /var/app.log
};

extern Settings g_cfg;
extern bool g_fs_ok;

// Load defaults from the stock GeekMagic config files, then overlay /alt.json.
void config_load();
bool config_save();

// Boot counter used for the "3 power cycles -> AP setup mode" recovery gesture.
uint8_t boot_count_read();
void boot_count_write(uint8_t value);

// RTC-memory backup of the boot counter. Survives resets even when LittleFS
// is unavailable; deliberately placed after eboot's 128-byte OTA command area.
bool boot_rtc_read(uint8_t* value);
void boot_rtc_write(uint8_t value);
