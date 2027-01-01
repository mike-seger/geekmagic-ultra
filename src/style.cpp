#include "style.h"

#include <ArduinoJson.h>
#include <LittleFS.h>

#include "assets/themes.h"
#include "config.h"
#include "vlw.h"

AltStyle g_style;
static int8_t g_theme_index = -1;

static const char* STYLE_DIR = "/config/weather";
static const char* STYLE_PATH = "/config/weather/style.json";
static const char* STYLE_TMP = "/config/weather/style.tmp";
static const char* STYLE_OLD_APP = "/apps/weather/style.json";
static const char* STYLE_LEGACY = "/style.json";

static const uint8_t MIN_SIZE[EL_COUNT] = {20, 10, 8, 8, 8, 8, 8, 8};
static const uint8_t MAX_SIZE[EL_COUNT] = {58, 58, 20, 20, 20, 16, 16, 16};
static const uint8_t MIN_CUR_ICON = 20, MAX_CUR_ICON = 48;
static const uint8_t MIN_FC_ICON = 24, MAX_FC_ICON = 72;
static const uint8_t MAX_BOTTOM_MARGIN = 20;

static const ElementStyle DEFAULTS[EL_COUNT] = {
    {STOCK_ALIBABA20, 58, 0, 0xFFFF}, // clock (hour)
    {STOCK_ALIBABA20, 24, 0, 0x8EDF}, // seconds
    {STOCK_ALIBABA20, 15, 0, 0x3FED}, // date numbers
    {STOCK_APPS, 15, 0, 0x3FED},      // date-line weekday
    {STOCK_APPS, 15, 0, 0x3FED},      // forecast weekday / day names
    {STOCK_ALIBABA20, 13, 0, 0xF527}, // high temperature
    {STOCK_ALIBABA20, 13, 0, 0x8EDF}, // low temperature
    {STOCK_ALIBABA20, 13, 0, 0xFFFF}, // current temperature
};

static void load_el(JsonVariantConst v, ElementStyle& e) {
  if (!v.is<JsonObjectConst>()) return;
  e.font = (uint8_t)(v["f"] | (int)e.font);
  e.size = (uint8_t)(v["s"] | (int)e.size);
  e.weight = (uint8_t)(v["w"] | (int)e.weight);
  e.color = (uint16_t)(v["c"] | (int)e.color);
}

static void load_style(JsonVariantConst doc) {
  load_el(doc["clock"], g_style.el[EL_CLOCK]);
  load_el(doc["seconds"], g_style.el[EL_SECONDS]);
  load_el(doc["date"], g_style.el[EL_DATE]);
  load_el(doc["date_day"], g_style.el[EL_DATE_DAY]);
  load_el(doc["day"], g_style.el[EL_DAY]);
  load_el(doc["high"], g_style.el[EL_HIGH]);
  load_el(doc["low"], g_style.el[EL_LOW]);
  load_el(doc["curtemp"], g_style.el[EL_CUR_TEMP]);
  g_style.clock_accent = (uint16_t)(doc["accent"] | (int)g_style.clock_accent);
  g_style.border = (uint16_t)(doc["border"] | (int)g_style.border);
  g_style.bg = (uint16_t)(doc["bg"] | (int)g_style.bg);
  g_style.cur_icon_size = (uint8_t)(doc["cur_icon"] | (int)g_style.cur_icon_size);
  g_style.fc_icon_size = (uint8_t)(doc["fc_icon"] | (int)g_style.fc_icon_size);
  g_style.bottom_margin = (uint8_t)(doc["bottom_margin"] | (int)g_style.bottom_margin);
}

static void style_base_defaults() {
  for (uint8_t i = 0; i < EL_COUNT; i++) g_style.el[i] = DEFAULTS[i];
  g_style.clock_accent = 0xF527;
  g_style.border = 0x130E;
  g_style.bg = 0x0000;
  g_style.cur_icon_size = 42;
  g_style.fc_icon_size = 64;
  g_style.bottom_margin = 2;
}

static int8_t theme_find(const char* name) {
  if (!name || !name[0]) return -1;
  for (uint8_t i = 0; i < THEME_COUNT; i++) {
    if (!strcmp(name, THEMES[i].name)) return (int8_t)i;
  }
  return -1;
}

static bool style_apply_theme_index(uint8_t index) {
  if (index >= THEME_COUNT) return false;
  style_base_defaults();
  JsonDocument doc;
  if (deserializeJson(doc, THEMES[index].json)) return false;
  load_style(doc);
  style_validate();
  g_theme_index = (int8_t)index;
  return true;
}

uint8_t style_theme_count() { return THEME_COUNT; }

const char* style_theme_name_at(uint8_t index) {
  return index < THEME_COUNT ? THEMES[index].name : "";
}

const char* style_theme_name() {
  return (g_theme_index >= 0 && g_theme_index < THEME_COUNT) ? THEMES[g_theme_index].name : "";
}

bool style_apply_theme(const char* name) {
  int8_t index = theme_find(name);
  if (index < 0) return false;
  return style_apply_theme_index((uint8_t)index);
}

void style_clear_theme() { g_theme_index = -1; }

void style_set_defaults() {
  if (!style_apply_theme_index(0)) {
    style_base_defaults();
    style_validate();
  }
}

void style_get_defaults(AltStyle& out) {
  AltStyle saved = g_style;
  int8_t saved_theme = g_theme_index;
  style_set_defaults();
  out = g_style;
  g_style = saved;
  g_theme_index = saved_theme;
}

void style_validate() {
  for (uint8_t i = 0; i < EL_COUNT; i++) {
    ElementStyle& e = g_style.el[i];
    if (!vlw_font_valid(e.font)) e.font = STOCK_ALIBABA20;
    if (e.size < MIN_SIZE[i]) e.size = MIN_SIZE[i];
    if (e.size > MAX_SIZE[i]) e.size = MAX_SIZE[i];
    e.weight = e.weight ? 1 : 0;
  }
  if (g_style.cur_icon_size < MIN_CUR_ICON) g_style.cur_icon_size = MIN_CUR_ICON;
  if (g_style.cur_icon_size > MAX_CUR_ICON) g_style.cur_icon_size = MAX_CUR_ICON;
  if (g_style.fc_icon_size < MIN_FC_ICON) g_style.fc_icon_size = MIN_FC_ICON;
  if (g_style.fc_icon_size > MAX_FC_ICON) g_style.fc_icon_size = MAX_FC_ICON;
  if (g_style.bottom_margin > MAX_BOTTOM_MARGIN) g_style.bottom_margin = MAX_BOTTOM_MARGIN;
}

void style_load() {
  style_set_defaults();
  if (!g_fs_ok) return;
  bool legacy = false;
  File f = LittleFS.open(STYLE_PATH, "r");
  if (!f) {
    f = LittleFS.open(STYLE_OLD_APP, "r");
    if (f) legacy = true;
  }
  if (!f) {
    f = LittleFS.open(STYLE_LEGACY, "r");
    if (f) legacy = true;
  }
  if (!f) return;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) return;
  load_style(doc);
  const char* theme = doc["theme"] | "";
  g_theme_index = theme_find(theme);
  style_validate();
  if (legacy) style_save();
}

static void save_el(JsonDocument& doc, const char* key, const ElementStyle& e) {
  JsonObject o = doc[key].to<JsonObject>();
  o["f"] = e.font;
  o["s"] = e.size;
  o["w"] = e.weight;
  o["c"] = e.color;
}

bool style_save() {
  if (!g_fs_ok) return false;
  if (!LittleFS.exists("/config") && !LittleFS.mkdir("/config")) return false;
  if (!LittleFS.exists(STYLE_DIR) && !LittleFS.mkdir(STYLE_DIR)) return false;
  style_validate();
  JsonDocument doc;
  save_el(doc, "clock", g_style.el[EL_CLOCK]);
  save_el(doc, "seconds", g_style.el[EL_SECONDS]);
  save_el(doc, "date", g_style.el[EL_DATE]);
  save_el(doc, "date_day", g_style.el[EL_DATE_DAY]);
  save_el(doc, "day", g_style.el[EL_DAY]);
  save_el(doc, "high", g_style.el[EL_HIGH]);
  save_el(doc, "low", g_style.el[EL_LOW]);
  save_el(doc, "curtemp", g_style.el[EL_CUR_TEMP]);
  doc["accent"] = g_style.clock_accent;
  doc["border"] = g_style.border;
  doc["bg"] = g_style.bg;
  doc["cur_icon"] = g_style.cur_icon_size;
  doc["fc_icon"] = g_style.fc_icon_size;
  doc["bottom_margin"] = g_style.bottom_margin;
  doc["theme"] = style_theme_name();

  File f = LittleFS.open(STYLE_TMP, "w");
  if (!f) return false;
  size_t written = serializeJson(doc, f);
  f.close();
  if (written < 2) {
    LittleFS.remove(STYLE_TMP);
    return false;
  }
  LittleFS.remove(STYLE_PATH);
  if (!LittleFS.rename(STYLE_TMP, STYLE_PATH)) return false;
  if (LittleFS.exists(STYLE_OLD_APP)) LittleFS.remove(STYLE_OLD_APP);
  if (LittleFS.exists(STYLE_LEGACY)) LittleFS.remove(STYLE_LEGACY);
  return true;
}
