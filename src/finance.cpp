#include "finance.h"

#include <ArduinoJson.h>
#include <ESP8266HTTPClient.h>
#include <LittleFS.h>
#include <TFT_eSPI.h>
#include "draw_target.h"
#include <math.h>
#include <string.h>
#include <time.h>

#include "config.h"
#include "applog.h"
#include "preview.h"
#include "responsive_client.h"
#include "ui.h"
#include "vlw.h"

extern volatile int16_t g_tz_offset_sec;

namespace {

constexpr uint8_t MAX_SYMBOLS = 8;
constexpr uint8_t SYMBOL_LEN = 20;
constexpr uint8_t MAX_POINTS = 24;
constexpr uint8_t DEFAULT_CYCLE_S = 8;
constexpr uint8_t DEFAULT_REFRESH_MIN = 5;
constexpr uint8_t DEFAULT_ROW_GAP = 4;

struct FinanceConfig {
  uint8_t count;
  char symbols[MAX_SYMBOLS][SYMBOL_LEN];
  uint8_t cycle_s;
  uint8_t refresh_min;
  uint8_t row_gap;
  int8_t stay;  // -1 = cycle all symbols, otherwise fixed symbol index
  FinanceColors colors;
};

struct FinanceQuote {
  bool valid;
  uint32_t last_ms;
  uint32_t last_epoch;
  double price;
  double change_pct;
  double change_abs;
  uint8_t npoints;
  float points[MAX_POINTS];
};

FinanceConfig s_cfg = {};
FinanceQuote s_quotes[MAX_SYMBOLS] = {};
uint8_t s_current = 0;
bool s_cycle_started = false;
uint32_t s_next_cycle_ms = 0;
uint32_t s_next_try_ms = 0;
uint32_t s_retry_ms = 15000;
uint32_t s_render_ver = 0;
uint32_t s_drawn_ver = 0;
uint8_t s_drawn_index = 255;
bool s_drawn = false;
bool s_layout_drawn = false;
char s_drawn_clock[8] = "";

const char* CONFIG_DIR = "/config/finance";
const char* CONFIG_PATH = "/config/finance/config.json";
const char* CONFIG_TMP = "/config/finance/config.tmp";
const char* STATE_PATH = "/config/finance/state.json";
const char* STATE_TMP = "/config/finance/state.tmp";

uint32_t s_last_attempt_epoch[MAX_SYMBOLS] = {};

void load_fetch_state();
void save_fetch_state();

uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

void set_color_defaults(FinanceColors& c) {
  c.bg = rgb565(7, 12, 24);
  c.quotes_bg = rgb565(15, 26, 48);
  c.chart_bg = rgb565(15, 26, 48);
  c.border = rgb565(28, 48, 80);
  c.badge = rgb565(60, 130, 246);
  c.badge_text = rgb565(245, 248, 255);
  c.symbol = rgb565(245, 248, 255);
  c.clock = rgb565(245, 248, 255);
  c.price = rgb565(245, 248, 255);
  c.up = rgb565(61, 220, 151);
  c.down = rgb565(255, 91, 91);
  c.muted = rgb565(150, 168, 196);
  c.grid = rgb565(27, 46, 76);
  c.range = rgb565(245, 248, 255);
  c.badge_auto = true;
}

bool ensure_dir_path(const char* path) {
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

void clear_quotes() {
  memset(s_quotes, 0, sizeof(s_quotes));
}

bool add_symbol(FinanceConfig& cfg, const char* raw, size_t len) {
  char sym[SYMBOL_LEN];
  uint8_t n = 0;
  for (size_t i = 0; i < len && n < SYMBOL_LEN - 1; i++) {
    char c = raw[i];
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) sym[n++] = c;
  }
  if (!n) return false;
  sym[n] = 0;
  static const char* ALIASES[][2] = {
      {"APPLE", "AAPL"}, {"NVIDIA", "NVDA"},     {"MICROSOFT", "MSFT"}, {"TESLA", "TSLA"},
      {"AMAZON", "AMZN"}, {"ALPHABET", "GOOGL"}, {"GOOGLE", "GOOGL"},    {"META", "META"}};
  for (const auto& a : ALIASES) {
    if (!strcmp(sym, a[0])) {
      strncpy(sym, a[1], SYMBOL_LEN - 1);
      sym[SYMBOL_LEN - 1] = 0;
      break;
    }
  }
  for (uint8_t i = 0; i < cfg.count; i++) {
    if (!strcmp(cfg.symbols[i], sym)) return false;
  }
  if (cfg.count >= MAX_SYMBOLS) return false;
  strcpy(cfg.symbols[cfg.count++], sym);
  return true;
}

void set_defaults(FinanceConfig& cfg) {
  memset(&cfg, 0, sizeof(cfg));
  set_color_defaults(cfg.colors);
  cfg.cycle_s = DEFAULT_CYCLE_S;
  cfg.refresh_min = DEFAULT_REFRESH_MIN;
  cfg.row_gap = DEFAULT_ROW_GAP;
  cfg.stay = -1;
  add_symbol(cfg, "BTC", 3);
  add_symbol(cfg, "ETH", 3);
  add_symbol(cfg, "SOL", 3);
}

void load_colors_json(JsonVariantConst v, FinanceColors& c) {
  if (!v.is<JsonObjectConst>()) return;
  c.bg = (uint16_t)(v["bg"] | (int)c.bg);
  if (v["panel"].is<int>()) {
    c.quotes_bg = (uint16_t)v["panel"].as<int>();
    c.chart_bg = c.quotes_bg;
  }
  c.quotes_bg = (uint16_t)(v["quotes_bg"] | (int)c.quotes_bg);
  c.chart_bg = (uint16_t)(v["chart_bg"] | (int)c.chart_bg);
  c.border = (uint16_t)(v["border"] | (int)c.border);
  c.badge = (uint16_t)(v["badge"] | (int)c.badge);
  c.badge_text = (uint16_t)(v["badge_text"] | (int)c.badge_text);
  c.symbol = (uint16_t)(v["symbol"] | (int)c.symbol);
  c.clock = (uint16_t)(v["clock"] | (int)c.clock);
  c.price = (uint16_t)(v["price"] | (int)c.price);
  c.up = (uint16_t)(v["up"] | (int)c.up);
  c.down = (uint16_t)(v["down"] | (int)c.down);
  c.muted = (uint16_t)(v["muted"] | (int)c.muted);
  c.grid = (uint16_t)(v["grid"] | (int)c.grid);
  c.range = (uint16_t)(v["range"] | (int)c.range);
  c.badge_auto = v["badge_auto"] | c.badge_auto;
}

bool load_config() {
  FinanceConfig cfg = {};
  set_color_defaults(cfg.colors);
  cfg.row_gap = DEFAULT_ROW_GAP;
  if (g_fs_ok) {
    ensure_dir_path(CONFIG_DIR);
    File f = LittleFS.open(CONFIG_PATH, "r");
    if (f) {
      JsonDocument doc;
      DeserializationError err = deserializeJson(doc, f);
      f.close();
      if (!err) {
        JsonArray arr = doc["symbols"];
        for (JsonVariant v : arr) {
          const char* s = v | "";
          add_symbol(cfg, s, strlen(s));
        }
        cfg.cycle_s = (uint8_t)constrain((int)(doc["cycle_s"] | DEFAULT_CYCLE_S), 3, 60);
        cfg.refresh_min = (uint8_t)constrain((int)(doc["refresh_min"] | DEFAULT_REFRESH_MIN), 1, 60);
        cfg.row_gap = (uint8_t)constrain((int)(doc["row_gap"] | DEFAULT_ROW_GAP), 0, 10);
        int stay = doc["stay"] | -1;
        cfg.stay = (stay >= 0 && stay < (int)cfg.count) ? (int8_t)stay : -1;
        load_colors_json(doc["colors"], cfg.colors);
      }
    }
  }
  if (!cfg.count) {
    set_defaults(cfg);
    s_cfg = cfg;
    if (g_fs_ok) {
      // Persist the defaults so /config/finance is populated on first boot.
      finance_set_config("BTC, ETH, SOL", cfg.cycle_s, cfg.refresh_min, -1);
      load_fetch_state();
      return true;
    }
  }
  s_cfg = cfg;
  load_fetch_state();
  return true;
}

bool save_config() {
  if (!g_fs_ok) return false;
  if (!ensure_dir_path(CONFIG_DIR)) return false;
  JsonDocument doc;
  JsonArray arr = doc["symbols"].to<JsonArray>();
  for (uint8_t i = 0; i < s_cfg.count; i++) arr.add(s_cfg.symbols[i]);
  doc["cycle_s"] = s_cfg.cycle_s;
  doc["refresh_min"] = s_cfg.refresh_min;
  doc["row_gap"] = s_cfg.row_gap;
  doc["stay"] = s_cfg.stay;
  JsonObject col = doc["colors"].to<JsonObject>();
  const FinanceColors& c = s_cfg.colors;
  col["bg"] = c.bg;
  col["quotes_bg"] = c.quotes_bg;
  col["chart_bg"] = c.chart_bg;
  col["border"] = c.border;
  col["badge"] = c.badge;
  col["badge_text"] = c.badge_text;
  col["symbol"] = c.symbol;
  col["clock"] = c.clock;
  col["price"] = c.price;
  col["up"] = c.up;
  col["down"] = c.down;
  col["muted"] = c.muted;
  col["grid"] = c.grid;
  col["range"] = c.range;
  col["badge_auto"] = c.badge_auto;
  File f = LittleFS.open(CONFIG_TMP, "w");
  if (!f) return false;
  size_t written = serializeJson(doc, f);
  f.close();
  if (written < 2) {
    LittleFS.remove(CONFIG_TMP);
    return false;
  }
  LittleFS.remove(CONFIG_PATH);
  return LittleFS.rename(CONFIG_TMP, CONFIG_PATH);
}

void load_fetch_state() {
  memset(s_last_attempt_epoch, 0, sizeof(s_last_attempt_epoch));
  if (!g_fs_ok) return;
  File f = LittleFS.open(STATE_PATH, "r");
  if (!f) return;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) return;
  JsonObjectConst attempts = doc["attempts"].as<JsonObjectConst>();
  JsonObjectConst quotes = doc["quotes"].as<JsonObjectConst>();
  for (uint8_t i = 0; i < s_cfg.count; i++) {
    const char* sym = s_cfg.symbols[i];
    JsonVariantConst av = attempts[sym];
    if (!av.isNull()) s_last_attempt_epoch[i] = av.as<uint32_t>();
    JsonVariantConst qv = quotes[sym];
    if (!qv.is<JsonObjectConst>()) continue;
    JsonObjectConst qo = qv.as<JsonObjectConst>();
    FinanceQuote q = {};
    q.valid = true;
    q.price = qo["price"] | 0.0;
    q.change_pct = qo["chg"] | 0.0;
    q.change_abs = qo["abs"] | 0.0;
    q.last_epoch = qo["epoch"] | (uint32_t)0;
    q.last_ms = millis();
    JsonArrayConst pts = qo["pts"].as<JsonArrayConst>();
    for (JsonVariantConst pv : pts) {
      if (q.npoints >= MAX_POINTS) break;
      q.points[q.npoints++] = pv.as<float>();
    }
    s_quotes[i] = q;
  }
}

void save_fetch_state() {
  if (!g_fs_ok || !ensure_dir_path(CONFIG_DIR)) return;
  JsonDocument doc;
  JsonObject attempts = doc["attempts"].to<JsonObject>();
  JsonObject quotes = doc["quotes"].to<JsonObject>();
  for (uint8_t i = 0; i < s_cfg.count; i++) {
    const char* sym = s_cfg.symbols[i];
    if (s_last_attempt_epoch[i]) attempts[sym] = s_last_attempt_epoch[i];
    const FinanceQuote& q = s_quotes[i];
    if (!q.valid) continue;
    JsonObject qo = quotes[sym].to<JsonObject>();
    qo["price"] = q.price;
    qo["chg"] = q.change_pct;
    qo["abs"] = q.change_abs;
    qo["epoch"] = q.last_epoch;
    JsonArray pts = qo["pts"].to<JsonArray>();
    for (uint8_t k = 0; k < q.npoints; k++) pts.add(q.points[k]);
  }
  File f = LittleFS.open(STATE_TMP, "w");
  if (!f) return;
  size_t written = serializeJson(doc, f);
  f.close();
  if (written < 2) {
    LittleFS.remove(STATE_TMP);
    return;
  }
  LittleFS.remove(STATE_PATH);
  LittleFS.rename(STATE_TMP, STATE_PATH);
}

bool is_crypto_symbol(const char* sym) {
  static const char* QUOTES[] = {"USDT", "USDC", "BUSD", "FDUSD", "TUSD", "EUR", "TRY",
                                 "USD", "GBP", "AUD", "JPY", "BRL", "BTC", "ETH", "BNB"};
  size_t n = strlen(sym);
  for (const char* q : QUOTES) {
    size_t ql = strlen(q);
    if (n > ql + 1 && !strcmp(sym + n - ql, q)) return true;
  }
  static const char* BASES[] = {"BTC", "ETH", "SOL", "BNB", "XRP", "DOGE", "ADA", "AVAX",
                                "LINK", "DOT", "LTC", "BCH", "XLM", "TRX", "SHIB", "UNI",
                                "ATOM", "MATIC", "NEAR", "ICP", "APT", "ARB", "OP", "TON",
                                "SUI", "FIL", "ETC", "AAVE", "ALGO", "VET", "SAND", "MANA"};
  for (const char* b : BASES) {
    if (!strcmp(sym, b)) return true;
  }
  return false;
}

void api_symbol(const char* display, char* out, size_t cap) {
  char sym[SYMBOL_LEN];
  uint8_t n = 0;
  for (const char* p = display; *p && n < SYMBOL_LEN - 1; p++) {
    char c = *p;
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) sym[n++] = c;
  }
  sym[n] = 0;
  static const char* QUOTES[] = {"USDT", "USDC", "BUSD", "FDUSD", "TUSD", "EUR", "TRY",
                                 "USD", "GBP", "AUD", "JPY", "BRL", "BTC", "ETH", "BNB"};
  bool has_quote = false;
  for (const char* q : QUOTES) {
    size_t ql = strlen(q);
    if (n > ql + 1 && !strcmp(sym + n - ql, q)) {
      has_quote = true;
      break;
    }
  }
  if (has_quote) snprintf(out, cap, "%s", sym);
  else snprintf(out, cap, "%sUSDT", sym);
}

bool parse_token_double(const char* p, size_t n, double* out) {
  if (!n || n >= 24) return false;
  char tmp[24];
  memcpy(tmp, p, n);
  tmp[n] = 0;
  char* endp = nullptr;
  double v = strtod(tmp, &endp);
  if (!endp || endp == tmp) return false;
  *out = v;
  return true;
}

bool parse_klines(const char* data, size_t len, FinanceQuote& q) {
  int depth = 0, field = 0, items = 0;
  bool item_close = false;
  double first_open = 0, last_close = 0;
  q.npoints = 0;
  const char* p = data;
  const char* end = data + len;
  while (p < end) {
    char c = *p;
    if (c == '[') {
      depth++;
      if (depth == 2) {
        field = 0;
        item_close = false;
      }
      p++;
      continue;
    }
    if (c == ']') {
      if (depth == 2 && item_close) {
        items++;
        last_close = q.points[q.npoints - 1];
      }
      depth--;
      if (depth < 0) break;
      p++;
      continue;
    }
    if (depth == 2) {
      if (c == '"') {
        const char* st = ++p;
        while (p < end && *p != '"') p++;
        size_t n = (size_t)(p - st);
        double v = 0;
        if (field == 1 && items == 0 && !item_close) {
          if (parse_token_double(st, n, &v) && v > 0) first_open = v;
        } else if (field == 4 && !item_close && q.npoints < MAX_POINTS) {
          if (parse_token_double(st, n, &v)) {
            q.points[q.npoints++] = (float)v;
            item_close = true;
          }
        }
        if (p < end) p++;
        continue;
      }
      if (c == ',') {
        field++;
        p++;
        continue;
      }
    }
    p++;
  }
  if (q.npoints < 2 || last_close <= 0) return false;
  if (first_open <= 0) first_open = q.points[0];
  q.price = last_close;
  q.change_abs = last_close - first_open;
  q.change_pct = first_open > 0 ? (last_close - first_open) / first_open * 100.0 : 0.0;
  return true;
}

bool fetch_crypto_quote(uint8_t idx) {
  char sym[24];
  api_symbol(s_cfg.symbols[idx], sym, sizeof(sym));
  char url[220];
  snprintf(url, sizeof(url),
           "http://data-api.binance.vision/api/v3/klines?symbol=%s&interval=1h&limit=24", sym);

  ResponsiveWiFiClient client;
  HTTPClient http;
  http.setTimeout(8000);
  http.setReuse(false);
  const uint32_t started = millis();
  if (!http.begin(client, url)) {
    applog("FIN begin failed sym=%s heap=%u", s_cfg.symbols[idx], ESP.getFreeHeap());
    return false;
  }
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    http.end();
    applog("FIN GET code=%d sym=%s ms=%lu heap=%u url=%s", code, s_cfg.symbols[idx],
           (unsigned long)(millis() - started), ESP.getFreeHeap(), url);
    return false;
  }
  String payload = http.getString();
  http.end();
  if (!payload.length()) {
    applog("FIN empty body sym=%s code=%d ms=%lu heap=%u", s_cfg.symbols[idx], code,
           (unsigned long)(millis() - started), ESP.getFreeHeap());
    return false;
  }

  FinanceQuote q = {};
  if (!parse_klines(payload.c_str(), payload.length(), q)) {
    applog("FIN klines parse failed sym=%s bytes=%u ms=%lu heap=%u", s_cfg.symbols[idx],
           (unsigned)payload.length(), (unsigned long)(millis() - started), ESP.getFreeHeap());
    return false;
  }
  q.valid = true;
  q.last_ms = millis();
  s_quotes[idx] = q;
  s_render_ver++;
  return true;
}

bool parse_tencent_quote(const String& payload, double& price, double& change, double& pct,
                         char* exch, size_t cap) {
  const char* s = payload.c_str();
  const char* start = strstr(s, "=\"");
  if (!start) return false;
  start += 2;
  const char* end = strchr(start, '"');
  if (!end) return false;
  double prev = 0;
  bool have_price = false, have_prev = false, have_chg = false, have_pct = false;
  int field = 0;
  const char* p = start;
  while (p <= end) {
    const char* fstart = p;
    while (p < end && *p != '~') p++;
    size_t flen = (size_t)(p - fstart);
    if (field == 2 && flen && flen < cap) {
      memcpy(exch, fstart, flen);
      exch[flen] = 0;
    } else if (field == 3) {
      have_price = parse_token_double(fstart, flen, &price);
    } else if (field == 4) {
      have_prev = parse_token_double(fstart, flen, &prev);
    } else if (field == 31) {
      have_chg = parse_token_double(fstart, flen, &change);
    } else if (field == 32) {
      have_pct = parse_token_double(fstart, flen, &pct);
    }
    field++;
    if (p >= end) break;
    p++;
  }
  if (!have_price) return false;
  if (!have_chg && have_prev) change = price - prev;
  if (!have_pct && have_prev && prev > 0) pct = (price - prev) / prev * 100.0;
  return true;
}

bool parse_tencent_klines(const String& payload, FinanceQuote& q) {
  const char* data = payload.c_str();
  const char* end = data + payload.length();
  const char* day = strstr(data, "\"day\":[");
  if (!day) return false;
  const char* p = day + 7;
  int field = 0;
  bool in_row = false;
  q.npoints = 0;
  while (p < end) {
    char c = *p;
    if (c == '[') {
      if (!in_row) {
        in_row = true;
        field = 0;
      }
      p++;
      continue;
    }
    if (c == ']') {
      if (in_row) in_row = false;
      else break;
      p++;
      continue;
    }
    if (in_row) {
      if (c == '"') {
        const char* st = ++p;
        while (p < end && *p != '"') p++;
        size_t n = (size_t)(p - st);
        if (field == 2 && q.npoints < MAX_POINTS) {
          double v;
          if (parse_token_double(st, n, &v) && v > 0) q.points[q.npoints++] = (float)v;
        }
        if (p < end) p++;
        continue;
      }
      if (c == ',') {
        field++;
        p++;
        continue;
      }
    }
    p++;
  }
  return q.npoints >= 2;
}

bool fetch_stock_quote(uint8_t idx) {
  char url[180];
  snprintf(url, sizeof(url), "http://qt.gtimg.cn/q=us%s", s_cfg.symbols[idx]);
  ResponsiveWiFiClient client;
  HTTPClient http;
  http.setTimeout(8000);
  http.setReuse(false);
  const uint32_t started = millis();
  if (!http.begin(client, url)) {
    applog("FIN begin failed sym=%s heap=%u", s_cfg.symbols[idx], ESP.getFreeHeap());
    return false;
  }
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    http.end();
    applog("FIN STOCK GET code=%d sym=%s ms=%lu heap=%u url=%s", code, s_cfg.symbols[idx],
           (unsigned long)(millis() - started), ESP.getFreeHeap(), url);
    return false;
  }
  String payload = http.getString();
  http.end();
  double price = 0, change = 0, pct = 0;
  char exch[24] = "";
  if (!parse_tencent_quote(payload, price, change, pct, exch, sizeof(exch))) {
    applog("FIN STOCK parse failed sym=%s bytes=%u ms=%lu heap=%u", s_cfg.symbols[idx],
           (unsigned)payload.length(), (unsigned long)(millis() - started), ESP.getFreeHeap());
    return false;
  }

  FinanceQuote q = {};
  q.price = price;
  q.change_abs = change;
  q.change_pct = pct;
  if (exch[0]) {
    char kurl[240];
    snprintf(kurl, sizeof(kurl),
             "http://proxy.finance.qq.com/ifzqgtimg/appstock/app/fqkline/get?param=us%s,day,,,24,qfq",
             exch);
    ResponsiveWiFiClient kclient;
    HTTPClient khttp;
    khttp.setTimeout(8000);
    khttp.setReuse(false);
    const uint32_t kstarted = millis();
    if (khttp.begin(kclient, kurl)) {
      int kcode = khttp.GET();
      if (kcode == HTTP_CODE_OK) {
        String kpayload = khttp.getString();
        if (!parse_tencent_klines(kpayload, q)) {
          applog("FIN KLINE parse failed sym=%s bytes=%u ms=%lu heap=%u",
                 s_cfg.symbols[idx], (unsigned)kpayload.length(),
                 (unsigned long)(millis() - kstarted), ESP.getFreeHeap());
        }
      } else {
        applog("FIN KLINE GET code=%d sym=%s ms=%lu heap=%u url=%s", kcode, s_cfg.symbols[idx],
               (unsigned long)(millis() - kstarted), ESP.getFreeHeap(), kurl);
      }
      khttp.end();
    } else {
      applog("FIN KLINE begin failed sym=%s heap=%u", s_cfg.symbols[idx], ESP.getFreeHeap());
    }
  }
  q.valid = true;
  q.last_ms = millis();
  s_quotes[idx] = q;
  s_render_ver++;
  return true;
}

bool fetch_quote(uint8_t idx) {
  if (is_crypto_symbol(s_cfg.symbols[idx])) return fetch_crypto_quote(idx);
  return fetch_stock_quote(idx);
}

void format_fixed(double v, int decimals, bool with_sign, char* out, size_t cap) {
  if (!isfinite(v)) {
    snprintf(out, cap, "--");
    return;
  }
  bool neg = v < 0;
  double av = fabs(v);
  uint64_t scale = 1;
  for (int i = 0; i < decimals; i++) scale *= 10;
  uint64_t scaled = (uint64_t)llround(av * (double)scale);
  uint64_t ip = scaled / scale;
  uint64_t fp = scaled % scale;
  char digits[24];
  int nd = 0;
  if (ip == 0) {
    digits[nd++] = '0';
  } else {
    while (ip) {
      digits[nd++] = (char)('0' + (ip % 10));
      ip /= 10;
    }
  }
  size_t o = 0;
  if (with_sign) {
    if (neg && o + 1 < cap) out[o++] = '-';
    else if (!neg && o + 1 < cap) out[o++] = '+';
  } else if (neg && o + 1 < cap) {
    out[o++] = '-';
  }
  for (int i = 0; i < nd && o + 1 < cap; i++) {
    out[o++] = digits[nd - 1 - i];
    int rem = nd - 1 - i;
    if (rem > 0 && rem % 3 == 0 && o + 1 < cap) out[o++] = ',';
  }
  if (decimals > 0 && o + (size_t)decimals + 1 < cap) {
    out[o++] = '.';
    char fb[8];
    for (int i = decimals - 1; i >= 0; i--) {
      fb[i] = (char)('0' + (fp % 10));
      fp /= 10;
    }
    for (int i = 0; i < decimals; i++) out[o++] = fb[i];
  }
  out[o] = 0;
}

void format_clock(char* out, size_t cap) {
  time_t now = time(nullptr);
  if (now <= 1600000000) {
    snprintf(out, cap, "--:--");
    return;
  }
  int32_t off = (g_cfg.tz_mode == 1) ? (int32_t)g_cfg.tz_minutes * 60 : (int32_t)g_tz_offset_sec;
  time_t lt = now + off;
  struct tm t;
  gmtime_r(&lt, &t);
  snprintf(out, cap, "%02d:%02d", t.tm_hour, t.tm_min);
}

uint16_t symbol_color(const char* sym) {
  if (!strncmp(sym, "BTC", 3)) return rgb565(247, 147, 26);
  if (!strncmp(sym, "ETH", 3)) return rgb565(98, 126, 234);
  if (!strncmp(sym, "SOL", 3)) return rgb565(153, 69, 255);
  if (!strncmp(sym, "BNB", 3)) return rgb565(243, 186, 47);
  if (!strncmp(sym, "XRP", 3)) return rgb565(35, 41, 47);
  if (!strncmp(sym, "DOGE", 4)) return rgb565(194, 166, 51);
  static const uint16_t PALETTE[] = {rgb565(60, 130, 246), rgb565(16, 185, 129),
                                     rgb565(236, 72, 153), rgb565(245, 158, 11)};
  uint32_t h = 0;
  for (const char* p = sym; *p; p++) h = h * 31 + (uint8_t)*p;
  return PALETTE[h & 3];
}

}  // namespace

void finance_begin() { load_config(); }

void finance_loop() {
  if (!s_cfg.count) return;
  uint32_t now = millis();
  if (s_cfg.stay >= 0 && s_cfg.stay < (int)s_cfg.count) {
    uint8_t want = (uint8_t)s_cfg.stay;
    if (s_current != want) {
      s_current = want;
      s_next_try_ms = 0;
      s_retry_ms = 15000;
      s_render_ver++;
    }
    s_cycle_started = true;
  } else if (!s_cycle_started || (int32_t)(now - s_next_cycle_ms) >= 0) {
    if (s_cycle_started) s_current = (uint8_t)((s_current + 1) % s_cfg.count);
    else s_current = 0;
    s_cycle_started = true;
    s_next_cycle_ms = now + (uint32_t)s_cfg.cycle_s * 1000UL;
    s_next_try_ms = 0;
    s_retry_ms = 15000;
    s_render_ver++;
  }

  FinanceQuote& q = s_quotes[s_current];
  const uint32_t refresh_s = (uint32_t)s_cfg.refresh_min * 60u;
  const uint32_t refresh_ms = refresh_s * 1000UL;
  const uint32_t now_epoch = (uint32_t)time(nullptr);
  const bool time_ok = now_epoch > 1600000000u;
  bool stale;
  if (q.valid && q.last_epoch && time_ok && now_epoch >= q.last_epoch) {
    stale = (now_epoch - q.last_epoch) >= refresh_s;
  } else {
    stale = !q.valid || (uint32_t)(now - q.last_ms) >= refresh_ms;
  }
  if (stale && (int32_t)(now - s_next_try_ms) >= 0) {
    bool allowed = true;
    if (time_ok) {
      uint32_t last = s_last_attempt_epoch[s_current];
      if (last && now_epoch >= last && now_epoch - last < refresh_s) {
        uint32_t remain_ms = (refresh_s - (now_epoch - last)) * 1000u;
        if (remain_ms > 60000u) remain_ms = 60000u;
        s_next_try_ms = now + remain_ms;
        allowed = false;
      }
    } else if (millis() < 30000u) {
      // Wait for NTP so a reboot loop cannot bypass the persisted quote throttle.
      s_next_try_ms = now + 5000u;
      allowed = false;
    }
    if (allowed) {
      if (time_ok) s_last_attempt_epoch[s_current] = now_epoch;
      if (fetch_quote(s_current)) {
        s_quotes[s_current].last_epoch = time_ok ? now_epoch : 0;
        s_retry_ms = 15000;
        s_next_try_ms = millis();
      } else {
        if (s_retry_ms < 300000) s_retry_ms *= 2;
        if (s_retry_ms > 300000) s_retry_ms = 300000;
        s_next_try_ms = millis() + s_retry_ms;
      }
      save_fetch_state();
      s_render_ver++;
    }
  }
}

void finance_ui_invalidate() {
  s_drawn = false;
  s_layout_drawn = false;
  s_render_ver++;
}

void fin_draw_right(DrawTarget& tft, uint8_t font, uint8_t size, int16_t right, int16_t y,
                    const char* str, uint16_t color, uint16_t bg) {
  int16_t w = vlw_text_width(font, size, 0, str);
  if (w < 0) w = 0;
  if (str && str[0]) vlw_draw_text(tft, font, size, 0, (int16_t)(right - w), y, str, color, bg);
}

void finance_ui_update(bool force) {
  if (!ui_is_ready() || !s_cfg.count) return;
  char clock[8];
  format_clock(clock, sizeof(clock));
  const bool layout = force || !s_layout_drawn;
  const bool data_changed = layout || !s_drawn || s_drawn_index != s_current ||
                            s_drawn_ver != s_render_ver;
  const bool clock_changed = layout || !s_drawn || strcmp(s_drawn_clock, clock) != 0;
  if (!layout && !data_changed && !clock_changed) return;
  ui_set_screen_mode(UI_SCREEN_FINANCE);
  preview_mark_dirty();

  DrawTarget& tft = ui_target();
  const FinanceQuote& q = s_quotes[s_current];
  const char* sym = s_cfg.symbols[s_current];
  const FinanceColors& c = s_cfg.colors;

  if (layout) {
    // Cover the screen in fixed regions instead of clearing it all first, so
    // switching apps does not show a blank full-screen background flash.
    tft.fillRect(8, 8, 224, 130, c.bg);
    tft.fillRect(8, 144, 224, 88, c.bg);
    tft.fillRect(0, 0, 240, 8, c.bg);
    tft.fillRect(0, 8, 8, 224, c.bg);
    tft.fillRect(232, 8, 8, 224, c.bg);
    tft.fillRect(8, 138, 224, 6, c.bg);
    tft.fillRect(0, 232, 240, 8, c.bg);
    s_layout_drawn = true;
  }

  if (data_changed || clock_changed) {
    // Repainting the whole card wipes all previous glyphs, including
    // descenders and punctuation that extend outside the nominal row boxes.
    tft.fillRoundRect(8, 8, 224, 130, 10, c.quotes_bg);
    tft.drawRoundRect(8, 8, 224, 130, 10, c.border);

    uint16_t badge_color = c.badge;
    uint16_t badge_text_color = c.badge_text;
    if (c.badge_auto) {
      badge_color = symbol_color(sym);
      const bool light_badge = !strncmp(sym, "BTC", 3) || !strncmp(sym, "BNB", 3) ||
                               !strncmp(sym, "DOGE", 4);
      badge_text_color = light_badge ? rgb565(10, 16, 30) : rgb565(245, 248, 255);
    }
    const int16_t row_gap = (int16_t)s_cfg.row_gap;
    const int16_t header_top = 17;
    const int16_t header_h = 30;

    tft.fillCircle(32, 32, 15, badge_color);
    char badge[2] = {sym[0] ? sym[0] : '?', 0};
    int16_t bw = vlw_text_width(STOCK_AUTOMATE_REGULAR, 22, 0, badge);
    if (bw < 0) bw = 0;
    vlw_draw_text(tft, STOCK_AUTOMATE_REGULAR, 22, 0, (int16_t)(32 - bw / 2), 21, badge,
                  badge_text_color, badge_color);

    uint8_t sym_size = 18;
    while (sym_size > 10 && vlw_text_width(STOCK_AUTOMATE_REGULAR, sym_size, 0, sym) > 118) {
      sym_size--;
    }
    vlw_draw_text(tft, STOCK_AUTOMATE_REGULAR, sym_size, 0, 56,
                  (int16_t)(header_top + (header_h - sym_size) / 2), sym, c.symbol,
                  c.quotes_bg);
    fin_draw_right(tft, STOCK_AUTOMATE_LIGHT, 16, 224, 24, clock, c.clock, c.quotes_bg);

    char pricebuf[32];
    if (q.valid) {
      format_fixed(q.price, q.price < 1.0 ? 4 : 2, false, pricebuf, sizeof(pricebuf));
    } else {
      snprintf(pricebuf, sizeof(pricebuf), "--");
    }
    const int16_t price_top = (int16_t)(header_top + header_h + row_gap);
    // The three lower rows fill the fixed area down to the panel bottom. The
    // price uses its width-fitted size; percentage/absolute rows scale
    // proportionally to absorb the remaining height so bottom padding is constant.
    const int16_t lower_rows_h = (int16_t)(89 - 3 * (int16_t)row_gap);
    uint8_t price_size = 42;
    while (price_size > 12 &&
           vlw_text_width(STOCK_AUTOMATE_REGULAR, price_size, 0, pricebuf) > 212) {
      price_size--;
    }
    int16_t lower_sum = (int16_t)(lower_rows_h - (int16_t)price_size);
    if (lower_sum < 16) {
      int16_t max_price_h = (int16_t)(lower_rows_h - 16);
      if (max_price_h < 8) max_price_h = 8;
      if ((int16_t)price_size > max_price_h) price_size = (uint8_t)max_price_h;
      lower_sum = (int16_t)(lower_rows_h - (int16_t)price_size);
      if (lower_sum < 2) lower_sum = 2;
    }
    uint8_t pct_size = (uint8_t)lroundf(20.0f * (float)lower_sum / 35.0f);
    if ((int16_t)pct_size >= lower_sum) pct_size = (uint8_t)(lower_sum > 1 ? lower_sum - 1 : 1);
    uint8_t abs_size = (uint8_t)(lower_sum - (int16_t)pct_size);
    if (!abs_size) abs_size = 1;
    vlw_draw_text(tft, STOCK_AUTOMATE_REGULAR, price_size, 0, 14, price_top, pricebuf, c.price,
                  c.quotes_bg);

    const int16_t pct_y = (int16_t)(price_top + price_size + row_gap);
    const int16_t abs_y = (int16_t)(pct_y + pct_size + row_gap);
    if (q.valid) {
      const uint16_t chg = q.change_abs < 0 ? c.down : c.up;
      char pctbuf[24], absbuf[24];
      format_fixed(q.change_pct, 1, true, pctbuf, sizeof(pctbuf));
      strncat(pctbuf, "%", sizeof(pctbuf) - strlen(pctbuf) - 1);
      format_fixed(q.change_abs, 2, true, absbuf, sizeof(absbuf));
      fin_draw_right(tft, STOCK_AUTOMATE_REGULAR, pct_size, 224, pct_y, pctbuf, chg,
                     c.quotes_bg);
      fin_draw_right(tft, STOCK_AUTOMATE_LIGHT, abs_size, 224, abs_y, absbuf, chg,
                     c.quotes_bg);
    }
  }

  if (data_changed) {
    tft.fillRoundRect(8, 144, 224, 88, 10, c.chart_bg);
    tft.drawRoundRect(8, 144, 224, 88, 10, c.border);
    if (q.valid) {
      const uint16_t chg = q.change_abs < 0 ? c.down : c.up;
      const int16_t cx0 = 11, cx1 = 228, cy0 = 149, cy1 = 226;
      for (uint8_t k = 1; k < 4; k++) {
        int16_t x = (int16_t)(cx0 + (cx1 - cx0) * k / 4);
        tft.drawFastVLine(x, cy0, cy1 - cy0 + 1, c.grid);
      }
      for (uint8_t k = 1; k < 3; k++) {
        int16_t y = (int16_t)(cy0 + (cy1 - cy0) * k / 3);
        tft.drawFastHLine(cx0, y, cx1 - cx0 + 1, c.grid);
      }
      if (q.npoints >= 2) {
        float lo = q.points[0], hi = q.points[0];
        for (uint8_t i = 1; i < q.npoints; i++) {
          if (q.points[i] < lo) lo = q.points[i];
          if (q.points[i] > hi) hi = q.points[i];
        }
        if (hi - lo < 1e-9f) {
          hi += 1.0f;
          lo -= 1.0f;
        }
        int16_t prev_x = -1, prev_y = -1;
        for (uint8_t i = 0; i < q.npoints; i++) {
          int16_t x = (int16_t)(cx0 + (cx1 - cx0) * i / (q.npoints - 1));
          float t = (q.points[i] - lo) / (hi - lo);
          int16_t y = (int16_t)lroundf((float)cy1 - t * (float)(cy1 - cy0));
          if (prev_x >= 0) {
            tft.drawLine(prev_x, prev_y, x, y, chg);
            tft.drawLine(prev_x, prev_y + 1, x, y + 1, chg);
            tft.drawLine(prev_x + 1, prev_y, x + 1, y, chg);
          }
          prev_x = x;
          prev_y = y;
        }
      }
    } else {
      vlw_draw_text(tft, STOCK_AUTOMATE_LIGHT, 12, 0, 86, 170, "loading...", c.muted,
                    c.chart_bg);
    }

    vlw_draw_text_transparent(tft, STOCK_AUTOMATE_LIGHT, 16, 0, 16, 206,
                              is_crypto_symbol(sym) ? "24h" : "24d", c.range);
  }

  s_drawn = true;
  s_drawn_index = s_current;
  s_drawn_ver = s_render_ver;
  strncpy(s_drawn_clock, clock, sizeof(s_drawn_clock) - 1);
  s_drawn_clock[sizeof(s_drawn_clock) - 1] = 0;
}

void finance_render_snapshot(DrawTarget& target) {
  if (!ui_is_ready() || !s_cfg.count) return;
  const bool old_drawn = s_drawn;
  const bool old_layout = s_layout_drawn;
  const uint32_t old_drawn_ver = s_drawn_ver;
  const uint8_t old_drawn_index = s_drawn_index;
  char old_clock[8];
  memcpy(old_clock, s_drawn_clock, sizeof(old_clock));

  DrawTarget* old_target = ui_swap_target(&target);
  finance_ui_update(true);
  ui_swap_target(old_target);

  s_drawn = old_drawn;
  s_layout_drawn = old_layout;
  s_drawn_ver = old_drawn_ver;
  s_drawn_index = old_drawn_index;
  memcpy(s_drawn_clock, old_clock, sizeof(s_drawn_clock));
}

uint8_t finance_symbol_count() { return s_cfg.count; }
const char* finance_symbol_at(uint8_t i) { return i < s_cfg.count ? s_cfg.symbols[i] : ""; }
uint8_t finance_cycle_seconds() { return s_cfg.cycle_s; }
uint8_t finance_refresh_minutes() { return s_cfg.refresh_min; }
uint8_t finance_row_gap() { return s_cfg.row_gap; }
int8_t finance_stay_index() { return s_cfg.stay; }

const char* finance_current_symbol() {
  return s_cfg.count ? s_cfg.symbols[s_current] : "";
}

bool finance_current_quote(double* price, double* change_pct, double* change_abs) {
  if (!s_cfg.count || !s_quotes[s_current].valid) return false;
  if (price) *price = s_quotes[s_current].price;
  if (change_pct) *change_pct = s_quotes[s_current].change_pct;
  if (change_abs) *change_abs = s_quotes[s_current].change_abs;
  return true;
}

const FinanceColors& finance_colors() { return s_cfg.colors; }

void finance_get_default_colors(FinanceColors& out) { set_color_defaults(out); }

bool finance_set_config(const String& symbols_csv, uint8_t cycle_s, uint8_t refresh_min,
                        int8_t stay_index, const FinanceColors* colors, int row_gap) {
  FinanceConfig cfg = {};
  cfg.colors = colors ? *colors : s_cfg.colors;
  cfg.cycle_s = (uint8_t)constrain((int)cycle_s, 3, 60);
  cfg.refresh_min = (uint8_t)constrain((int)refresh_min, 1, 60);
  cfg.row_gap = row_gap >= 0 ? (uint8_t)constrain(row_gap, 0, 10) : s_cfg.row_gap;
  const char* s = symbols_csv.c_str();
  const char* p = s;
  while (*p) {
    while (*p == ',' || *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ';') p++;
    const char* start = p;
    while (*p && *p != ',' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && *p != ';') p++;
    if (p > start) add_symbol(cfg, start, (size_t)(p - start));
  }
  if (!cfg.count) return false;
  cfg.stay = (stay_index >= 0 && stay_index < (int)cfg.count) ? stay_index : -1;

  const FinanceConfig old = s_cfg;
  bool symbols_changed = cfg.count != old.count;
  if (!symbols_changed) {
    for (uint8_t i = 0; i < cfg.count; i++) {
      if (strcmp(cfg.symbols[i], old.symbols[i])) {
        symbols_changed = true;
        break;
      }
    }
  }
  const bool colors_changed = memcmp(&cfg.colors, &old.colors, sizeof(FinanceColors)) != 0;
  const bool gap_changed = cfg.row_gap != old.row_gap;
  const bool cycle_changed = cfg.cycle_s != old.cycle_s;
  s_cfg = cfg;
  if (!save_config()) {
    s_cfg = old;
    return false;
  }
  if (symbols_changed) {
    clear_quotes();
    load_fetch_state();
    s_current = 0;
    s_cycle_started = false;
    s_next_try_ms = 0;
    s_retry_ms = 15000;
  } else if (s_current >= s_cfg.count) {
    s_current = 0;
  }
  if (cycle_changed && s_cycle_started) s_next_cycle_ms = millis() + (uint32_t)cfg.cycle_s * 1000UL;
  if (colors_changed || gap_changed) s_layout_drawn = false;
  s_render_ver++;
  s_drawn = false;
  return true;
}
