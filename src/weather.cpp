#include "weather.h"

#include <ArduinoJson.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <math.h>

#include "applog.h"
#include "responsive_client.h"
#include "web.h"

WeatherData g_weather;
WeatherStats g_weather_stats = {};

int days_from_civil(int y, int m, int d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int)doe - 719468;
}

uint8_t weekday_from_ymd(int y, int m, int d) {
  int days = days_from_civil(y, m, d);
  int wd = (days + 4) % 7;
  if (wd < 0) wd += 7;
  return (uint8_t)wd;
}

static uint8_t wmo_to_wicon(int code) {
  if (code == 0) return WICON_01;          // clear sky
  if (code == 1) return WICON_02;          // mainly clear
  if (code == 2) return WICON_03;          // partly cloudy
  if (code == 3) return WICON_04;          // overcast
  if (code == 45 || code == 48) return WICON_50; // fog
  if (code >= 51 && code <= 57) return WICON_09; // drizzle
  if (code == 61 || code == 63 || code == 65) return WICON_10; // rain
  if (code == 66 || code == 67) return WICON_10; // freezing rain
  if (code >= 71 && code <= 77) return WICON_13; // snow
  if (code == 80 || code == 81) return WICON_09; // rain showers
  if (code == 82) return WICON_10;
  if (code == 85 || code == 86) return WICON_13; // snow showers
  if (code >= 95) return WICON_11;         // thunderstorm
  return WICON_03;
}

static void weather_record(bool ok, int code, uint32_t start_ms) {
  g_weather_stats.attempted = true;
  g_weather_stats.ok = ok;
  g_weather_stats.http_code = code > 0 ? (uint16_t)code : 0;
  g_weather_stats.last_start_ms = start_ms;
  g_weather_stats.duration_ms = millis() - start_ms;
  g_weather_stats.requests++;
  if (ok) g_weather_stats.ok_count++;
  else g_weather_stats.fail_count++;
}

bool weather_fetch(float lat, float lon) {
  const uint32_t started = millis();
  char url[300];
  snprintf(url, sizeof(url),
           "http://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code,is_day"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min"
           "&forecast_days=4&timezone=auto",
           lat, lon);

  ResponsiveWiFiClient client;
  HTTPClient http;
  http.setTimeout(8000);
  http.setReuse(false);
  const char* hdr_keys[] = {"Date"};
  http.collectHeaders(hdr_keys, 1);
  if (!http.begin(client, url)) {
    applog("WX begin failed heap=%u", ESP.getFreeHeap());
    weather_record(false, 0, started);
    return false;
  }
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    http.end();
    applog("WX GET code=%d ms=%lu heap=%u url=%s", code, (unsigned long)(millis() - started),
           ESP.getFreeHeap(), url);
    weather_record(false, code, started);
    return false;
  }

  time_t http_date = 0;
  {
    String date_hdr = http.header((size_t)0);  // key 0 = "Date"
    if (date_hdr.length() > 10) {
      static const char* MONTHS = "JanFebMarAprMayJunJulAugSepOctNovDec";
      char wkday[4] = {0};
      char mon[4] = {0};
      int day = 0, year = 0, hh = 0, mm = 0, ss = 0;
      if (sscanf(date_hdr.c_str(), "%3s, %d %3s %d %d:%d:%d", wkday, &day, mon, &year, &hh, &mm,
                 &ss) == 7) {
        const char* p = strstr(MONTHS, mon);
        if (p) {
          int month = 1 + (int)(p - MONTHS) / 3;
          http_date = (time_t)((long)days_from_civil(year, month, day) * 86400L + hh * 3600L +
                               mm * 60L + ss);
        }
      }
    }
  }

  JsonDocument filter;
  JsonObject fc = filter["current"].to<JsonObject>();
  fc["temperature_2m"] = true;
  fc["weather_code"] = true;
  fc["is_day"] = true;
  fc["time"] = true;
  JsonObject fd = filter["daily"].to<JsonObject>();
  fd["time"] = true;
  fd["weather_code"] = true;
  fd["temperature_2m_max"] = true;
  fd["temperature_2m_min"] = true;
  filter["utc_offset_seconds"] = true;

  String payload = http.getString();  // getString() de-chunks the response
  http.end();
  if (!payload.length()) {
    applog("WX empty body code=%d ms=%lu heap=%u", code, (unsigned long)(millis() - started),
           ESP.getFreeHeap());
    weather_record(false, code, started);
    return false;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
  if (err) {
    applog("WX parse failed err=%s code=%d ms=%lu heap=%u", err.c_str(), code,
           (unsigned long)(millis() - started), ESP.getFreeHeap());
    weather_record(false, code, started);
    return false;
  }

  int offset = doc["utc_offset_seconds"] | 0;

  int cur_code = doc["current"]["weather_code"] | 3;
  float cur_temp_f = doc["current"]["temperature_2m"] | 0.0f;

  JsonArray tarr = doc["daily"]["time"];
  JsonArray wc = doc["daily"]["weather_code"];
  JsonArray tmax = doc["daily"]["temperature_2m_max"];
  JsonArray tmin = doc["daily"]["temperature_2m_min"];
  int n = (int)tarr.size();
  if (n < 2 || (int)wc.size() < n || (int)tmax.size() < n) {
    weather_record(false, code, started);
    return false;
  }

  WeatherData next;
  memset(&next, 0, sizeof(next));
  next.cur_icon = wmo_to_wicon(cur_code);
  next.is_day = (doc["current"]["is_day"] | 1) ? 1 : 0;
  next.cur_temp = (int16_t)lroundf(cur_temp_f);
  next.tz_offset_sec = (int16_t)offset;
  next.has_tz = true;
  next.has_http_date = http_date > 1600000000;
  next.http_date_utc = http_date;

  const char* ct = doc["current"]["time"] | "";
  int cy = 0, cm = 0, cd = 0, ch = 0, cmi = 0;
  if (sscanf(ct, "%d-%d-%dT%d:%d", &cy, &cm, &cd, &ch, &cmi) == 5) {
    long local = (long)days_from_civil(cy, cm, cd) * 86400L + ch * 3600L + cmi * 60L;
    next.current_utc = (time_t)(local - offset);
    next.has_time = true;
  }

  for (int i = 0; i < 4; i++) {
    int idx = i;  // today -> NOW cell, then +1 .. +3 days
    if (idx >= n) idx = n - 1;
    const char* ds = tarr[idx] | "2000-01-01";
    int y = 2000, m = 1, d = 1;
    sscanf(ds, "%d-%d-%d", &y, &m, &d);
    next.days[i].wday = weekday_from_ymd(y, m, d);
    next.days[i].icon = wmo_to_wicon(wc[idx] | 3);
    next.days[i].tmax = (int16_t)lroundf(tmax[idx] | 0.0f);
    next.days[i].tmin = (int16_t)lroundf(tmin[idx] | 0.0f);
  }

  next.valid = true;
  next.fetched_ms = millis();
  g_weather = next;
  weather_record(true, code, started);
  return true;
}

static void url_encode(const char* in, char* out, size_t out_size) {
  static const char* hex = "0123456789ABCDEF";
  size_t o = 0;
  for (; *in && o + 4 < out_size; in++) {
    unsigned char c = (unsigned char)*in;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
        c == '-' || c == '_' || c == '.' || c == '~') {
      out[o++] = (char)c;
    } else if (c == ' ') {
      out[o++] = '+';
    } else {
      out[o++] = '%';
      out[o++] = hex[c >> 4];
      out[o++] = hex[c & 0x0F];
    }
  }
  out[o] = '\0';
}

bool weather_geocode(const char* query, String& outJson) {
  char q[100];
  url_encode(query, q, sizeof(q));

  char url[220];
  snprintf(url, sizeof(url),
           "http://geocoding-api.open-meteo.com/v1/search?name=%s&count=3&language=en&format=json",
           q);

  ResponsiveWiFiClient client;
  HTTPClient http;
  http.setTimeout(8000);
  http.setReuse(false);
  if (!http.begin(client, url)) {
    applog("GEO begin failed heap=%u", ESP.getFreeHeap());
    return false;
  }
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    http.end();
    applog("GEO GET code=%d url=%s heap=%u", code, url, ESP.getFreeHeap());
    return false;
  }

  JsonDocument filter;
  JsonObject r = filter["results"][0].to<JsonObject>();
  r["name"] = true;
  r["country"] = true;
  r["admin1"] = true;
  r["latitude"] = true;
  r["longitude"] = true;

  String payload = http.getString();  // getString() de-chunks the response
  http.end();
  if (!payload.length()) {
    applog("GEO empty body code=%d heap=%u", code, ESP.getFreeHeap());
    return false;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
  if (err) {
    applog("GEO parse failed err=%s code=%d heap=%u", err.c_str(), code, ESP.getFreeHeap());
    return false;
  }

  JsonDocument out;
  JsonArray arr = out.to<JsonArray>();
  JsonArray res = doc["results"];
  for (JsonObject item : res) {
    JsonObject o = arr.add<JsonObject>();
    o["name"] = item["name"] | "";
    o["country"] = item["country"] | "";
    o["admin1"] = item["admin1"] | "";
    o["lat"] = item["latitude"] | 0.0f;
    o["lon"] = item["longitude"] | 0.0f;
  }
  outJson.clear();
  serializeJson(out, outJson);
  return true;
}

bool weather_geocode_first(const char* query, float& lat, float& lon, char* display,
                           size_t display_size) {
  String js;
  bool ok = weather_geocode(query, js) && js.length() > 5;
  if (!ok) {
    // Stock stores "City,CC"; Open-Meteo wants just the city name.
    const char* comma = strchr(query, ',');
    if (comma && comma != query) {
      char part[80];
      size_t n = (size_t)(comma - query);
      if (n >= sizeof(part)) n = sizeof(part) - 1;
      memcpy(part, query, n);
      part[n] = '\0';
      ok = weather_geocode(part, js) && js.length() > 5;
    }
  }
  if (!ok) return false;

  JsonDocument doc;
  if (deserializeJson(doc, js)) return false;
  JsonArray arr = doc.as<JsonArray>();
  if (arr.size() == 0) return false;
  JsonObject o = arr[0];
  lat = o["lat"] | 0.0f;
  lon = o["lon"] | 0.0f;
  const char* name = o["name"] | "";
  const char* country = o["country"] | "";
  if (country[0]) {
    snprintf(display, display_size, "%s, %s", name, country);
  } else {
    snprintf(display, display_size, "%s", name);
  }
  return lat >= -90.0f && lat <= 90.0f && lon >= -180.0f && lon <= 180.0f;
}
