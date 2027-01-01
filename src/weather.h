#pragma once
#include <Arduino.h>
// Weather icon indices match the entries in the LittleFS /alt_icons.bin pack.
enum WeatherIconId {
  WICON_01 = 0, WICON_02, WICON_03, WICON_04, WICON_09,
  WICON_10, WICON_11, WICON_13, WICON_50, WICON_COUNT
};

struct ForecastDay {
  uint8_t icon;   // WeatherIconId (day variant)
  int16_t tmax;   // °C
  int16_t tmin;   // °C
  uint8_t wday;   // 0 = Sunday
};

struct WeatherData {
  bool valid;
  uint8_t cur_icon;   // WeatherIconId
  uint8_t is_day;     // 0 = night
  int16_t cur_temp;   // °C
  ForecastDay days[4]; // [0] = today (NOW cell), [1..3] = next three days
  int16_t tz_offset_sec;
  bool has_tz;
  bool has_time;
  time_t current_utc; // UTC epoch from the API payload
  bool has_http_date;
  time_t http_date_utc; // exact UTC time from the HTTP Date response header
  uint32_t fetched_ms;
};

extern WeatherData g_weather;

struct WeatherStats {
  bool attempted;
  bool ok;
  uint16_t http_code;
  uint32_t last_start_ms;
  uint32_t duration_ms;
  uint32_t requests;
  uint32_t ok_count;
  uint32_t fail_count;
};
extern WeatherStats g_weather_stats;

bool weather_fetch(float lat, float lon);
bool weather_geocode(const char* query, String& outJson);
bool weather_geocode_first(const char* query, float& lat, float& lon, char* display,
                           size_t display_size);

// Civil date helpers (also used by the UI for the date/weekday display).
int days_from_civil(int y, int m, int d);
uint8_t weekday_from_ymd(int y, int m, int d);
