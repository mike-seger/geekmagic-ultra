#include "ui.h"
#include "preview.h"

#include <LittleFS.h>
#include <TFT_eSPI.h>
#include <math.h>

#include "config.h"
#include "style.h"
#include "vlw.h"

static TFT_eSPI tft;
static TftDrawTarget hw_target(tft);
static DrawTarget* g_target = &hw_target;

TFT_eSPI& ui_tft() { return tft; }
DrawTarget& ui_target() { return *g_target; }
DrawTarget* ui_swap_target(DrawTarget* next) {
  DrawTarget* old = g_target;
  g_target = next ? next : &hw_target;
  return old;
}

static UiScreenMode g_screen_mode = UI_SCREEN_MESSAGE;
static char g_msg_lines[3][48] = {};
void ui_set_screen_mode(UiScreenMode mode) { g_screen_mode = mode; }
UiScreenMode ui_screen_mode() { return g_screen_mode; }

// Layout (240x240): one outer rounded box with a single 1px grid inside.
// The top cell hugs the date/time; the four cells below are NOW + 3 forecast days.
static const int OUTER_X = 4, OUTER_Y = 4, OUTER_W = 232, OUTER_H = 232;
static const int GRID_MID_X = OUTER_X + OUTER_W / 2;
static const int DATE_X = 8, DATE_Y = 8;
static const int TIME_X = 8;
static const int DATE_TIME_GAP = 7;
static const int TOP_TEXT_RIGHT = OUTER_X + OUTER_W - 4;

struct UiLayout {
  int top_div_y;
  int grid_y;
  int grid_bottom;
  int grid_mid_x;
  int grid_mid_y;
  int cell_left[2];
  int cell_right[2];
  int cell_top[2];
  int cell_bottom[2];
};

struct DateFit {
  uint8_t day_px;
  uint8_t date_px;
  int16_t gap;
  uint8_t k_day_font, k_day_size, k_day_weight;
  uint8_t k_date_font, k_date_size, k_date_weight;
  char k_wd[4];
  char k_ds[16];
  bool valid;
};

static DateFit g_date_fit = {};

static int16_t date_line_height() {
  int16_t dh = g_date_fit.valid ? g_date_fit.day_px : g_style.el[EL_DATE_DAY].size;
  int16_t dth = g_date_fit.valid ? g_date_fit.date_px : g_style.el[EL_DATE].size;
  if (dth > dh) dh = dth;
  return dh;
}

static int16_t time_y() { return (int16_t)(DATE_Y + date_line_height() + DATE_TIME_GAP); }

static UiLayout get_layout() {
  UiLayout L;
  int clock_h = g_style.el[EL_CLOCK].size;
  L.top_div_y = time_y() + clock_h + 7;
  int date_h = g_style.el[EL_DATE_DAY].size > g_style.el[EL_DATE].size
                   ? g_style.el[EL_DATE_DAY].size
                   : g_style.el[EL_DATE].size;
  int min_top = DATE_Y + date_h + 2;
  if (L.top_div_y < min_top) L.top_div_y = min_top;
  int grid_bottom = 239 - (int)g_style.bottom_margin;
  if (grid_bottom < 24) grid_bottom = 24;
  // Keep the inner grid height odd so both forecast rows have equal height.
  if (((grid_bottom - (L.top_div_y + 1) + 1) & 1) == 0) L.top_div_y++;
  L.grid_y = L.top_div_y + 1;
  L.grid_bottom = grid_bottom;
  L.grid_mid_x = GRID_MID_X;
  L.grid_mid_y = (L.grid_y + L.grid_bottom) / 2;
  L.cell_left[0] = OUTER_X + 1;
  L.cell_left[1] = L.grid_mid_x + 1;
  L.cell_right[0] = L.grid_mid_x - 1;
  L.cell_right[1] = OUTER_X + OUTER_W - 2;
  L.cell_top[0] = L.grid_y;
  L.cell_top[1] = L.grid_mid_y + 1;
  L.cell_bottom[0] = L.grid_mid_y - 1;
  L.cell_bottom[1] = L.grid_bottom;
  return L;
}

struct UiRect {
  int16_t x, y, w, h;
};

static int16_t g_sec_x = 0;
static int16_t g_sec_top = 0;
static int16_t g_date_x = 0;
static int16_t g_date_w = 0;
static UiRect g_time_rect = {0, 0, 0, 0};
static UiRect g_sec_rect = {0, 0, 0, 0};
static bool g_ui_ready = false;
static uint16_t g_icon_row[128];
static uint16_t g_icon_rows[2][64];

static const char* WD[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};

static int16_t date_gap_for(uint8_t date_px) {
  int16_t gap = (int16_t)((date_px * 2) / 5);
  return gap < 3 ? 3 : gap;
}

static void date_fit_update(const struct tm& lt) {
  char wd[4];
  char ds[16];
  snprintf(wd, sizeof(wd), "%s", WD[lt.tm_wday]);
  snprintf(ds, sizeof(ds), "%04d-%02d-%02d", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
  const ElementStyle& day = g_style.el[EL_DATE_DAY];
  const ElementStyle& date = g_style.el[EL_DATE];
  if (g_date_fit.valid && g_date_fit.k_day_font == day.font &&
      g_date_fit.k_day_size == day.size && g_date_fit.k_day_weight == day.weight &&
      g_date_fit.k_date_font == date.font && g_date_fit.k_date_size == date.size &&
      g_date_fit.k_date_weight == date.weight && strcmp(g_date_fit.k_wd, wd) == 0 &&
      strcmp(g_date_fit.k_ds, ds) == 0) {
    return;
  }

  DateFit nf = {};
  nf.valid = true;
  nf.k_day_font = day.font;
  nf.k_day_size = day.size;
  nf.k_day_weight = day.weight;
  nf.k_date_font = date.font;
  nf.k_date_size = date.size;
  nf.k_date_weight = date.weight;
  snprintf(nf.k_wd, sizeof(nf.k_wd), "%s", wd);
  snprintf(nf.k_ds, sizeof(nf.k_ds), "%s", ds);

  int day0 = day.size;
  int date0 = date.size;
  nf.day_px = (uint8_t)day0;
  nf.date_px = (uint8_t)date0;
  nf.gap = date_gap_for(nf.date_px);

  int16_t wd0 = vlw_text_width(day.font, day0, day.weight, wd);
  int16_t wt0 = vlw_text_width_date(date.font, date0, date.weight, ds);
  if (wd0 < 0 || wt0 < 0) {
    nf.valid = false;
    g_date_fit = nf;
    return;
  }

  const int target = TOP_TEXT_RIGHT - DATE_X;
  int base_w = wd0 + date_gap_for((uint8_t)date0) + wt0;
  int cur_day = day0;
  int cur_date = date0;
  if (base_w > 0) {
    float scale = (float)target / (float)base_w;
    cur_day = (int)lroundf(day0 * scale);
    cur_date = (int)lroundf(date0 * scale);
    if (cur_day < 1) cur_day = 1;
    if (cur_date < 1) cur_date = 1;
  }

  int best_day = 0, best_date = 0, best_w = -1;
  for (int iter = 0; iter < 5; iter++) {
    int16_t dw = vlw_text_width(day.font, (uint8_t)cur_day, day.weight, wd);
    int16_t tw = vlw_text_width_date(date.font, (uint8_t)cur_date, date.weight, ds);
    if (dw < 0 || tw < 0) break;
    int gap = date_gap_for((uint8_t)cur_date);
    int width = dw + gap + tw;
    if (width <= target && width > best_w) {
      best_w = width;
      best_day = cur_day;
      best_date = cur_date;
    }
    if (width == target) break;
    float ratio = (float)target / (float)width;
    int next_day = (int)lroundf(cur_day * ratio);
    int next_date = (int)lroundf(cur_date * ratio);
    if (next_day < 1) next_day = 1;
    if (next_date < 1) next_date = 1;
    if (next_day == cur_day && next_date == cur_date) {
      if (width > target) {
        if (cur_day >= cur_date) next_day = cur_day > 1 ? cur_day - 1 : cur_day;
        else next_date = cur_date > 1 ? cur_date - 1 : cur_date;
      } else {
        break;
      }
      if (next_day == cur_day && next_date == cur_date) break;
    }
    cur_day = next_day;
    cur_date = next_date;
  }
  if (best_w >= 0) {
    nf.day_px = (uint8_t)best_day;
    nf.date_px = (uint8_t)best_date;
    nf.gap = date_gap_for(nf.date_px);
  }
  g_date_fit = nf;
}

static uint16_t blend565(uint16_t fg, uint16_t bg, uint8_t a) {
  uint32_t rxb = bg & 0xF81F;
  rxb += ((fg & 0xF81F) - rxb) * (a >> 2) >> 6;
  uint32_t xgx = bg & 0x07E0;
  xgx += ((fg & 0x07E0) - xgx) * a >> 8;
  return (uint16_t)((rxb & 0xF81F) | (xgx & 0x07E0));
}

static int16_t fallback_width(uint8_t px, uint8_t weight, const char* str) {
  int16_t w = vlw_text_width(STOCK_ALIBABA20, px, weight, str);
  return w < 0 ? 0 : w;
}

static int16_t fallback_draw(int16_t x, int16_t y_top, const char* str, uint8_t px, uint8_t weight,
                             uint16_t color) {
  int16_t w = vlw_draw_text(ui_target(), STOCK_ALIBABA20, px, weight, x, y_top, str, color, g_style.bg);
  return w < 0 ? x : x + w;
}

static int16_t styled_width(uint8_t el, const char* str) {
  const ElementStyle& s = g_style.el[el];
  int16_t w = vlw_text_width(s.font, s.size, s.weight, str);
  if (w >= 0) return w;
  return fallback_width(s.size, s.weight, str);
}

static int16_t styled_width_px(uint8_t el, uint8_t px, const char* str) {
  const ElementStyle& s = g_style.el[el];
  int16_t w = vlw_text_width(s.font, px, s.weight, str);
  if (w >= 0) return w;
  return fallback_width(px, s.weight, str);
}

static int16_t styled_draw(uint8_t el, int16_t x, int16_t y_top, const char* str, uint16_t color) {
  const ElementStyle& s = g_style.el[el];
  int16_t w = vlw_draw_text(ui_target(), s.font, s.size, s.weight, x, y_top, str, color, g_style.bg);
  if (w < 0) return fallback_draw(x, y_top, str, s.size, s.weight, color);
  return x + w;
}

static int16_t styled_draw_px(uint8_t el, uint8_t px, int16_t x, int16_t y_top, const char* str,
                              uint16_t color) {
  const ElementStyle& s = g_style.el[el];
  int16_t w = vlw_draw_text(ui_target(), s.font, px, s.weight, x, y_top, str, color, g_style.bg);
  if (w < 0) return fallback_draw(x, y_top, str, px, s.weight, color);
  return x + w;
}

static int16_t styled_width_px_date(uint8_t el, uint8_t px, const char* str) {
  const ElementStyle& s = g_style.el[el];
  int16_t w = vlw_text_width_date(s.font, px, s.weight, str);
  if (w >= 0) return w;
  return fallback_width(px, s.weight, str);
}

static int16_t styled_draw_px_date(uint8_t el, uint8_t px, int16_t x, int16_t y_top,
                                   const char* str, uint16_t color) {
  const ElementStyle& s = g_style.el[el];
  int16_t w = vlw_draw_text_date(ui_target(), s.font, px, s.weight, x, y_top, str, color, g_style.bg);
  if (w < 0) return fallback_draw(x, y_top, str, px, s.weight, color);
  return x + w;
}

static uint16_t mix565(uint16_t c00, uint16_t c10, uint16_t c01, uint16_t c11,
                       uint16_t wx, uint16_t wy) {
  uint32_t r0 = ((c00 >> 11) & 0x1F) * (256 - wx) + ((c10 >> 11) & 0x1F) * wx;
  uint32_t r1 = ((c01 >> 11) & 0x1F) * (256 - wx) + ((c11 >> 11) & 0x1F) * wx;
  uint32_t g0 = ((c00 >> 5) & 0x3F) * (256 - wx) + ((c10 >> 5) & 0x3F) * wx;
  uint32_t g1 = ((c01 >> 5) & 0x3F) * (256 - wx) + ((c11 >> 5) & 0x3F) * wx;
  uint32_t b0 = (c00 & 0x1F) * (256 - wx) + (c10 & 0x1F) * wx;
  uint32_t b1 = (c01 & 0x1F) * (256 - wx) + (c11 & 0x1F) * wx;
  uint32_t r = (r0 * (256 - wy) + r1 * wy) >> 16;
  uint32_t g = (g0 * (256 - wy) + g1 * wy) >> 16;
  uint32_t b = (b0 * (256 - wy) + b1 * wy) >> 16;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

struct IconReader {
  const uint8_t* runs;
  uint16_t nruns;
  uint16_t idx;
  uint16_t left;
  uint16_t px;
};

static void decode_icon_row(IconReader& r, uint16_t* out, uint16_t w, uint16_t bg) {
  uint16_t x = 0;
  while (x < w) {
    if (r.left == 0) {
      if (r.idx >= r.nruns) {
        while (x < w) out[x++] = bg;
        return;
      }
      const uint8_t* p = r.runs + (uint32_t)r.idx * 3;
      r.idx++;
      uint32_t v = (uint32_t)pgm_read_byte(p) | ((uint32_t)pgm_read_byte(p + 1) << 8) |
                   ((uint32_t)pgm_read_byte(p + 2) << 16);
      r.left = (uint16_t)((v >> 20) & 0x0F);
      uint8_t a4 = (uint8_t)((v >> 16) & 0x0F);
      uint16_t c = (uint16_t)(v & 0xFFFF);
      r.px = a4 ? blend565(c, bg, (uint8_t)(a4 * 17)) : bg;
    }
    uint16_t n = r.left;
    if (n > (uint16_t)(w - x)) n = (uint16_t)(w - x);
    for (uint16_t k = 0; k < n; k++) out[x + k] = r.px;
    x += n;
    r.left -= n;
  }
}

struct IconData {
  uint16_t w, h, nruns;
  const uint8_t* runs;
};

static uint8_t s_icon_data[4352];

static bool load_icon_file(uint8_t idx, IconData& icon) {
  if (!g_fs_ok || idx >= WICON_COUNT) return false;
  File f = LittleFS.open("/apps/weather/icons/alt_icons.bin", "r");
  if (!f) f = LittleFS.open("/icons/alt_icons.bin", "r");
  if (!f) f = LittleFS.open("/alt_icons.bin", "r");
  if (!f) return false;
  uint8_t hdr[8];
  uint8_t ent[8];
  if (f.read(hdr, 8) != 8 || memcmp(hdr, "AIC1", 4) || idx >= hdr[4]) {
    f.close();
    return false;
  }
  if (!f.seek(8 + (uint32_t)idx * 8) || f.read(ent, 8) != 8) {
    f.close();
    return false;
  }
  uint16_t off = (uint16_t)(ent[0] | ((uint16_t)ent[1] << 8));
  uint16_t len = (uint16_t)(ent[2] | ((uint16_t)ent[3] << 8));
  uint8_t w = ent[4], h = ent[5];
  if (!len || (len % 3) || len > sizeof(s_icon_data) || !w || !h || w > 64 || h > 64 ||
      !f.seek(off) || f.read(s_icon_data, len) != (int)len) {
    f.close();
    return false;
  }
  f.close();
  icon.w = w;
  icon.h = h;
  icon.nruns = len / 3;
  icon.runs = s_icon_data;
  return true;
}

static void draw_icon_rle(uint8_t idx, int16_t x, int16_t y, uint8_t size, uint16_t bg) {
  if (size < 1) return;
  if (size > sizeof(g_icon_row) / sizeof(g_icon_row[0])) size = sizeof(g_icon_row) / sizeof(g_icon_row[0]);
  IconData icon;
  if (!load_icon_file(idx, icon)) return;

  // RLE runs are continuous across rows; each 24-bit run is
  // count(4) | alpha(4) | rgb565(16).  Rows are composited against
  // bg while decoding, then sampled bilinearly at the target size.
  IconReader reader = {icon.runs, icon.nruns, 0, 0, 0};
  int16_t decoded = 0;
  const int32_t maxfx = (int32_t)(icon.w - 1) * 256;
  const int32_t maxfy = (int32_t)(icon.h - 1) * 256;
  const int32_t clip0 = ui_target().clipY0(), clip1 = ui_target().clipY1();
  for (int16_t ty = 0; ty < size; ty++) {
    int32_t fy = ((int32_t)(2 * ty + 1) * icon.h * 128) / size - 128;
    if (fy < 0) fy = 0;
    if (fy > maxfy) fy = maxfy;
    uint16_t y0 = (uint16_t)(fy >> 8);
    uint16_t y1 = y0 + 1 < icon.h ? (uint16_t)(y0 + 1) : (uint16_t)(icon.h - 1);
    while (decoded <= (int16_t)y1) {
      decode_icon_row(reader, g_icon_rows[decoded & 1], icon.w, bg);
      decoded++;
    }
    int32_t out_y = (int32_t)y + ty;
    if (out_y < clip0 || out_y >= clip1) continue;
    const uint16_t* row0 = g_icon_rows[y0 & 1];
    const uint16_t* row1 = g_icon_rows[y1 & 1];
    uint16_t wy = (uint16_t)(fy & 255);
    for (uint16_t tx = 0; tx < size; tx++) {
      int32_t fx = ((int32_t)(2 * tx + 1) * icon.w * 128) / size - 128;
      if (fx < 0) fx = 0;
      if (fx > maxfx) fx = maxfx;
      uint16_t x0 = (uint16_t)(fx >> 8);
      uint16_t x1 = x0 + 1 < icon.w ? (uint16_t)(x0 + 1) : (uint16_t)(icon.w - 1);
      g_icon_row[tx] = mix565(row0[x0], row0[x1], row1[x0], row1[x1], (uint16_t)(fx & 255), wy);
    }
    ui_target().pushImage(x, y + ty, size, 1, g_icon_row);
  }
}

static void format_temp(int16_t celsius, char* buf, size_t n) {
  int v = celsius;
  if (g_cfg.temp_unit) v = (int)lroundf(celsius * 9.0f / 5.0f + 32.0f);
  snprintf(buf, n, "%d°", v);
}

void ui_begin() {
  tft.init();
  tft.setRotation(0);
  // pushImage() (used for text glyphs) defaults to the opposite byte order
  // from fillRect()/pushBlock() on ESP8266; match it to keep colours exact.
  tft.setSwapBytes(true);
  ui_target().fillScreen(g_style.bg);
  analogWriteRange(255);
  analogWriteFreq(500);
  g_ui_ready = true;
}

bool ui_is_ready() { return g_ui_ready; }

void ui_set_brightness(uint8_t pct) {
  if (!g_ui_ready) return;
  if (pct > 100) pct = 100;
  uint16_t duty = (uint16_t)pct * 255 / 100;
  analogWrite(TFT_BL, 255 - duty);  // backlight is active low
}

static int16_t msg_text_width(const char* str) { return fallback_width(13, 0, str); }

static void msg_text_draw(const char* str, int16_t x, int16_t y) {
  fallback_draw(x, y, str, 13, 0, 0xFFFF);
}

static bool target_hits(int32_t y, int32_t h) {
  return !((int32_t)(y + h) <= ui_target().clipY0() || (int32_t)y >= ui_target().clipY1());
}

void ui_show_message(const char* l1, const char* l2, const char* l3) {
  g_screen_mode = UI_SCREEN_MESSAGE;
  const char* lines[3] = {l1, l2, l3};
  for (int i = 0; i < 3; i++) {
    if (lines[i]) snprintf(g_msg_lines[i], sizeof(g_msg_lines[i]), "%s", lines[i]);
    else g_msg_lines[i][0] = 0;
  }
  preview_mark_dirty();
  if (!g_ui_ready) return;
  ui_target().fillScreen(g_style.bg);
  int y = 84;
  for (int i = 0; i < 3; i++) {
    if (!g_msg_lines[i][0]) continue;
    int16_t w = msg_text_width(g_msg_lines[i]);
    msg_text_draw(g_msg_lines[i], (240 - w) / 2, y);
    y += 24;
  }
}

bool ui_draw_date(const struct tm& lt) {
  if (!g_ui_ready) return false;
  int16_t old_h = date_line_height();
  if (!target_hits(DATE_Y, old_h)) {
    date_fit_update(lt);
    return false;
  }
  date_fit_update(lt);
  preview_mark_dirty();
  int16_t new_h = date_line_height();
  char wdbuf[4];
  char datebuf[16];
  snprintf(wdbuf, sizeof(wdbuf), "%s", WD[lt.tm_wday]);
  snprintf(datebuf, sizeof(datebuf), "%04d-%02d-%02d", lt.tm_year + 1900, lt.tm_mon + 1,
           lt.tm_mday);
  const ElementStyle& day = g_style.el[EL_DATE_DAY];
  const ElementStyle& date = g_style.el[EL_DATE];
  uint8_t day_px = g_date_fit.day_px;
  uint8_t date_px = g_date_fit.date_px;
  int16_t maxh = day_px > date_px ? day_px : date_px;
  int16_t top_day = DATE_Y + (maxh - day_px);
  int16_t top_date = DATE_Y + (maxh - date_px);
  int16_t gap = g_date_fit.gap;
  int16_t line_w = styled_width_px(EL_DATE_DAY, day_px, wdbuf) + gap +
                   styled_width_px_date(EL_DATE, date_px, datebuf);
  const int16_t target = TOP_TEXT_RIGHT - DATE_X;
  int16_t start_x = DATE_X;
  if (line_w < target) start_x += (int16_t)((target - line_w) / 2);
  int16_t day_end = styled_draw_px(EL_DATE_DAY, day_px, start_x, top_day, wdbuf, day.color);
  int16_t date_x = day_end + gap;
  int16_t date_end = styled_draw_px_date(EL_DATE, date_px, date_x, top_date, datebuf, date.color);
  if (gap > 0) ui_target().fillRect(day_end, DATE_Y, gap, maxh, g_style.bg);
  int16_t new_w = date_end - start_x;
  int16_t new_end = start_x + new_w;
  int16_t old_end = g_date_x + g_date_w;
  int16_t clear_h = old_h > maxh ? old_h : maxh;
  if (g_date_w > 0) {
    if (g_date_x < start_x) {
      int16_t end = old_end < start_x ? old_end : start_x;
      ui_target().fillRect(g_date_x, DATE_Y, end - g_date_x, clear_h, g_style.bg);
    }
    if (old_end > new_end) {
      int16_t begin = g_date_x > new_end ? g_date_x : new_end;
      ui_target().fillRect(begin, DATE_Y, old_end - begin, clear_h, g_style.bg);
    }
  }
  g_date_x = start_x;
  g_date_w = new_w;
  return new_h != old_h;
}

static bool rects_overlap(const UiRect& a, const UiRect& b) {
  return a.w > 0 && a.h > 0 && b.w > 0 && b.h > 0 && a.x < b.x + b.w && b.x < a.x + a.w &&
         a.y < b.y + b.h && b.y < a.y + a.h;
}

// Clear the parts of an old text rectangle that are not covered by the new
// glyph cells. Called after the new text is drawn so there is no blank flash.
static void clear_old_rect(const UiRect& oldr, const UiRect& keep1, const UiRect& keep2) {
  if (oldr.w <= 0 || oldr.h <= 0) return;
  UiRect parts[16];
  UiRect next[16];
  int n = 1;
  parts[0] = oldr;
  UiRect cuts[2] = {keep1, keep2};
  for (int ci = 0; ci < 2; ci++) {
    const UiRect& cut = cuts[ci];
    if (cut.w <= 0 || cut.h <= 0) continue;
    int m = 0;
    for (int i = 0; i < n && m < 16; i++) {
      UiRect a = parts[i];
      if (!rects_overlap(a, cut)) {
        next[m++] = a;
        continue;
      }
      int16_t ax2 = (int16_t)(a.x + a.w), ay2 = (int16_t)(a.y + a.h);
      int16_t cx2 = (int16_t)(cut.x + cut.w), cy2 = (int16_t)(cut.y + cut.h);
      if (cut.y > a.y && m < 16) next[m++] = {a.x, a.y, a.w, (int16_t)(cut.y - a.y)};
      if (cy2 < ay2 && m < 16) next[m++] = {a.x, cy2, a.w, (int16_t)(ay2 - cy2)};
      int16_t y0 = cut.y > a.y ? cut.y : a.y;
      int16_t y1 = cy2 < ay2 ? cy2 : ay2;
      if (y1 > y0) {
        if (cut.x > a.x && m < 16)
          next[m++] = {a.x, y0, (int16_t)(cut.x - a.x), (int16_t)(y1 - y0)};
        if (cx2 < ax2 && m < 16)
          next[m++] = {cx2, y0, (int16_t)(ax2 - cx2), (int16_t)(y1 - y0)};
      }
    }
    n = m;
    for (int i = 0; i < n; i++) parts[i] = next[i];
  }
  for (int i = 0; i < n; i++) {
    if (parts[i].w > 0 && parts[i].h > 0)
      ui_target().fillRect(parts[i].x, parts[i].y, parts[i].w, parts[i].h, g_style.bg);
  }
}

static UiRect draw_seconds_now(int second) {
  char buf[4];
  snprintf(buf, sizeof(buf), "%02d", second);
  const ElementStyle& s = g_style.el[EL_SECONDS];
  int16_t end = styled_draw(EL_SECONDS, g_sec_x, g_sec_top, buf, s.color);
  return {g_sec_x, g_sec_top, (int16_t)(end - g_sec_x), (int16_t)s.size};
}

void ui_draw_seconds(int second) {
  if (!g_ui_ready) return;
  preview_mark_dirty();
  UiRect new_sec = draw_seconds_now(second);
  clear_old_rect(g_sec_rect, new_sec, g_time_rect);
  g_sec_rect = new_sec;
}

void ui_draw_time(int hour, int minute, int second) {
  if (!g_ui_ready) return;
  if (!target_hits(time_y(), g_style.el[EL_CLOCK].size)) return;
  preview_mark_dirty();
  char hbuf[4], mbuf[4];
  snprintf(hbuf, sizeof(hbuf), "%02d", hour);
  snprintf(mbuf, sizeof(mbuf), "%02d", minute);
  const ElementStyle& c = g_style.el[EL_CLOCK];
  const ElementStyle& sec = g_style.el[EL_SECONDS];

  int16_t ty = time_y();
  int16_t x = styled_draw(EL_CLOCK, TIME_X, ty, hbuf, c.color);
  x = styled_draw(EL_CLOCK, x, ty, ":", g_style.clock_accent);
  x = styled_draw(EL_CLOCK, x, ty, mbuf, g_style.clock_accent);
  UiRect new_time = {TIME_X, ty, (int16_t)(x - TIME_X), (int16_t)c.size};

  g_sec_x = x + 3;
  g_sec_top = ty + (int16_t)c.size - (int16_t)sec.size;
  if (g_sec_top < 0) g_sec_top = 0;
  UiRect new_sec = draw_seconds_now(second);
  clear_old_rect(g_time_rect, new_time, new_sec);
  clear_old_rect(g_sec_rect, new_time, new_sec);
  g_time_rect = new_time;
  g_sec_rect = new_sec;
}

static int16_t calc_text_col_w(const WeatherData& w) {
  char tbuf[16];
  int16_t text_col_w = 0;
  for (int i = 0; i < 4; i++) {
    const char* label = i == 0 ? "NOW" : WD[w.days[i].wday];
    int16_t wt = styled_width(EL_DAY, label);
    if (wt > text_col_w) text_col_w = wt;
    format_temp(w.days[i].tmax, tbuf, sizeof(tbuf));
    wt = styled_width(EL_HIGH, tbuf);
    if (wt > text_col_w) text_col_w = wt;
    format_temp(w.days[i].tmin, tbuf, sizeof(tbuf));
    wt = styled_width(EL_LOW, tbuf);
    if (wt > text_col_w) text_col_w = wt;
  }
  return text_col_w;
}

static void draw_cell_icon(const WeatherData& w, int i, const UiLayout& L, int16_t text_col_w) {
  int x0 = L.cell_left[i & 1];
  int x1 = L.cell_right[i & 1];
  int y0 = L.cell_top[i >> 1];
  int y1 = L.cell_bottom[i >> 1];
  int ic_size = i == 0 ? g_style.cur_icon_size : g_style.fc_icon_size;
  uint8_t idx = i == 0 ? w.cur_icon : w.days[i].icon;
  int16_t area_x0 = x0 + 4 + text_col_w + 4;
  int16_t area_x1 = x1;
  int16_t area_y0 = y0;
  int16_t area_y1 = y1;
  if (i == 0) {
    // Largest free rectangle in the NOW cell: right of the left text column and
    // below the current temperature at the top-right, inset from the border.
    area_x1 = x1 - 4;
    area_y0 = y0 + 6 + (int16_t)g_style.el[EL_CUR_TEMP].size + 4;
    area_y1 = y1 - 4;
    if (area_y0 > area_y1) area_y0 = area_y1;
    if (area_x0 > area_x1) area_x0 = area_x1;
  }
  int16_t area_w = area_x1 - area_x0 + 1;
  int16_t area_h = area_y1 - area_y0 + 1;
  int16_t cell_h = y1 - y0 + 1;
  if (ic_size > cell_h) ic_size = cell_h;
  int16_t icon_x = area_x0 + (area_w - ic_size) / 2;
  if (icon_x < x0 + 1) icon_x = x0 + 1;
  if (icon_x + ic_size - 1 > x1) icon_x = x1 - ic_size + 1;
  int16_t icon_y = area_y0 + (area_h - ic_size) / 2;
  if (icon_y < y0 + 1) icon_y = y0 + 1;
  if (icon_y + ic_size - 1 > y1) icon_y = y1 - ic_size + 1;
  if (!target_hits(icon_y, ic_size)) return;
  draw_icon_rle(idx, icon_x, icon_y, (uint8_t)ic_size, g_style.bg);
}

static void draw_high_low(const WeatherData& w, int i, const UiLayout& L) {
  int x0 = L.cell_left[i & 1];
  int y1 = L.cell_bottom[i >> 1];
  const ElementStyle& high = g_style.el[EL_HIGH];
  const ElementStyle& low = g_style.el[EL_LOW];
  char tbuf[16];
  int16_t low_top = y1 - low.size - 4;
  int16_t high_top = low_top - high.size - 7;
  format_temp(w.days[i].tmax, tbuf, sizeof(tbuf));
  styled_draw(EL_HIGH, x0 + 4, high_top, tbuf, high.color);
  format_temp(w.days[i].tmin, tbuf, sizeof(tbuf));
  styled_draw(EL_LOW, x0 + 4, low_top, tbuf, low.color);
}

void ui_draw_full(const struct tm& lt, const WeatherData& w) {
  g_screen_mode = UI_SCREEN_WEATHER;
  if (!g_ui_ready) return;
  preview_mark_dirty();
  date_fit_update(lt);
  UiLayout L = get_layout();
  const uint16_t bg = g_style.bg;

  g_date_w = 0;
  g_date_x = 0;
  g_time_rect = {0, 0, 0, 0};
  g_sec_rect = {0, 0, 0, 0};

  // Clear and paint one band at a time so an app switch never presents a
  // completely blank frame between the old and new screens.
  const int16_t ty = time_y();
  ui_target().fillRect(0, 0, 240, ty, bg);
  (void)ui_draw_date(lt);

  const int16_t time_h = L.top_div_y > ty ? (int16_t)(L.top_div_y - ty) : 0;
  if (time_h > 0) ui_target().fillRect(0, ty, 240, time_h, bg);
  ui_draw_time(lt.tm_hour, lt.tm_min, lt.tm_sec);

  const int16_t div_h = L.grid_y > L.top_div_y ? (int16_t)(L.grid_y - L.top_div_y) : 1;
  ui_target().fillRect(0, L.top_div_y, 240, div_h, bg);
  ui_target().drawFastHLine(0, L.top_div_y, 240, g_style.border);

  const int16_t text_col_w = calc_text_col_w(w);
  const ElementStyle& day = g_style.el[EL_DAY];

  const int16_t row0_h = L.grid_mid_y >= L.grid_y ? (int16_t)(L.grid_mid_y - L.grid_y + 1) : 0;
  if (row0_h > 0) ui_target().fillRect(0, L.grid_y, 240, row0_h, bg);
  for (int i = 0; i < 2; i++) draw_cell_icon(w, i, L, text_col_w);
  for (int i = 0; i < 2; i++) {
    int x0 = L.cell_left[i & 1];
    int y0 = L.cell_top[i >> 1];
    styled_draw(EL_DAY, x0 + 4, y0 + 4, i == 0 ? "NOW" : WD[w.days[i].wday], day.color);
    draw_high_low(w, i, L);
  }
  const ElementStyle& curtemp = g_style.el[EL_CUR_TEMP];
  char tbuf[16];
  format_temp(w.cur_temp, tbuf, sizeof(tbuf));
  int16_t cw = styled_width(EL_CUR_TEMP, tbuf);
  int16_t ctx = L.cell_right[0] - 3 - cw;
  if (ctx < L.cell_left[0] + 4) ctx = L.cell_left[0] + 4;
  styled_draw(EL_CUR_TEMP, ctx, L.cell_top[0] + 6, tbuf, curtemp.color);
  ui_target().drawFastHLine(0, L.grid_mid_y, 240, g_style.border);

  const int16_t row1_top = (int16_t)(L.grid_mid_y + 1);
  const int16_t row1_h = row1_top < 240 ? (int16_t)(240 - row1_top) : 0;
  if (row1_h > 0) ui_target().fillRect(0, row1_top, 240, row1_h, bg);
  for (int i = 2; i < 4; i++) draw_cell_icon(w, i, L, text_col_w);
  for (int i = 2; i < 4; i++) {
    int x0 = L.cell_left[i & 1];
    int y0 = L.cell_top[i >> 1];
    styled_draw(EL_DAY, x0 + 4, y0 + 4, WD[w.days[i].wday], day.color);
    draw_high_low(w, i, L);
  }
  ui_target().drawFastVLine(L.grid_mid_x, L.grid_y, L.grid_bottom - L.grid_y + 1, g_style.border);
}

extern volatile int16_t g_tz_offset_sec;

void ui_render_snapshot(DrawTarget& target) {
  DrawTarget* old = ui_swap_target(&target);
  const int16_t old_date_x = g_date_x, old_date_w = g_date_w;
  const UiRect old_time_rect = g_time_rect, old_sec_rect = g_sec_rect;
  const DateFit old_fit = g_date_fit;
  if (g_screen_mode == UI_SCREEN_MESSAGE) {
    ui_target().fillScreen(g_style.bg);
    int y = 84;
    for (int i = 0; i < 3; i++) {
      if (!g_msg_lines[i][0]) continue;
      int16_t w = msg_text_width(g_msg_lines[i]);
      msg_text_draw(g_msg_lines[i], (240 - w) / 2, y);
      y += 24;
    }
  } else {
    time_t now = time(nullptr);
    int32_t off = (g_cfg.tz_mode == 1) ? (int32_t)g_cfg.tz_minutes * 60 : (int32_t)g_tz_offset_sec;
    time_t lt = now + off;
    struct tm tm_local;
    gmtime_r(&lt, &tm_local);
    ui_draw_full(tm_local, g_weather);
  }
  g_date_x = old_date_x;
  g_date_w = old_date_w;
  g_time_rect = old_time_rect;
  g_sec_rect = old_sec_rect;
  g_date_fit = old_fit;
  ui_swap_target(old);
}
