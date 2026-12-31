#include "vlw.h"

#include <LittleFS.h>

#include "assets/embedded_fonts.h"

struct StockFontInfo {
  const char* name;
  uint16_t ref0_height;
  uint8_t id;
};

static const StockFontInfo FONTS[STOCK_FONT_COUNT] = {
    {"DX60", 43, STOCK_DX60},
    {"DD120", 77, STOCK_DD120},
    {"Alibaba20", 14, STOCK_ALIBABA20},
    {"apps", 21, STOCK_APPS},
    {"AutomateRegular", 43, STOCK_AUTOMATE_REGULAR},
    {"AutomateLight", 43, STOCK_AUTOMATE_LIGHT},
    {"AutomataRegular", 43, STOCK_AUTOMATA_REGULAR},
    {"AutomataLight", 43, STOCK_AUTOMATA_LIGHT},
    {"Digital7Mono", 43, STOCK_DIGITAL7_MONO},
};

static const StockFontInfo* font_info(uint8_t id) {
  for (uint8_t i = 0; i < STOCK_FONT_COUNT; i++) {
    if (FONTS[i].id == id) return &FONTS[i];
  }
  return nullptr;
}

static const uint8_t MAX_GLYPHS = 24;
static const uint8_t ROWBUF_W = 128;
static uint8_t s_raw[4800];
static uint16_t s_row[ROWBUF_W];

uint8_t vlw_font_count() { return STOCK_FONT_COUNT; }

uint8_t vlw_font_id_at(uint8_t index) {
  return index < STOCK_FONT_COUNT ? FONTS[index].id : STOCK_DX60;
}

bool vlw_font_valid(uint8_t id) { return font_info(id) != nullptr; }

const char* vlw_font_name(uint8_t id) {
  const StockFontInfo* info = font_info(id);
  return info ? info->name : FONTS[0].name;
}

int8_t vlw_font_id(const char* name) {
  if (!name) return -1;
  for (uint8_t i = 0; i < STOCK_FONT_COUNT; i++) {
    if (!strcmp(name, FONTS[i].name)) return (int8_t)FONTS[i].id;
  }
  return -1;
}

static uint32_t be32(const uint8_t* p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

struct GlyphInfo {
  uint32_t bmOff;
  const uint8_t* rle;
  uint16_t rleLen;
  int16_t dy, dx;
  uint16_t adv;
  uint8_t gw, gh;
  uint8_t fid;
  bool found;
};

static const EmbeddedFont* embedded_font(uint8_t fid) {
  switch (fid) {
    case STOCK_AUTOMATE_REGULAR:
      return &automate_regular_font;
    case STOCK_AUTOMATE_LIGHT:
      return &automate_light_font;
    case STOCK_AUTOMATA_REGULAR:
      return &automata_regular_font;
    case STOCK_AUTOMATA_LIGHT:
      return &automata_light_font;
    case STOCK_DIGITAL7_MONO:
      return &digital7_mono_font;
    default:
      return nullptr;
  }
}

struct FontHandle {
  File file;
  bool embedded;
  EmbeddedFont ef;
};

static bool open_font(uint8_t fid, FontHandle& h) {
  const StockFontInfo* info = font_info(fid);
  if (!info) return false;
  if (const EmbeddedFont* p = embedded_font(fid)) {
    memcpy_P(&h.ef, p, sizeof(EmbeddedFont));
    h.embedded = true;
    return true;
  }
  h.embedded = false;
  char path[24];
  snprintf(path, sizeof(path), "/%s.vlw", info->name);
  h.file = LittleFS.open(path, "r");
  return (bool)h.file;
}

static void close_font(FontHandle& h) {
  if (!h.embedded) h.file.close();
}

static bool all_glyphs_found(const uint16_t* chars, const GlyphInfo* glyphs, uint8_t n) {
  for (uint8_t j = 0; j < n; j++) {
    if (chars[j] != ' ' && !glyphs[j].found) return false;
  }
  return true;
}

static bool collect_glyphs(FontHandle& h, uint8_t fid, const uint16_t* chars, GlyphInfo* glyphs,
                           uint8_t n) {
  if (h.embedded) {
    for (uint8_t i = 0; i < h.ef.count; i++) {
      EmbeddedGlyph eg;
      memcpy_P(&eg, &h.ef.glyphs[i], sizeof(EmbeddedGlyph));
      for (uint8_t j = 0; j < n; j++) {
        if (chars[j] == ' ' || glyphs[j].found) continue;
        if (chars[j] == eg.u) {
          glyphs[j].bmOff = 0;
          glyphs[j].rle = h.ef.bitmap + eg.off;
          glyphs[j].rleLen = eg.len;
          glyphs[j].gw = eg.gw;
          glyphs[j].gh = eg.gh;
          glyphs[j].adv = eg.adv;
          glyphs[j].dy = eg.dy;
          glyphs[j].dx = eg.dx;
          glyphs[j].fid = fid;
          glyphs[j].found = true;
        }
      }
      if (all_glyphs_found(chars, glyphs, n)) break;
    }
    return true;
  }
  File& f = h.file;
  uint8_t hdr[24];
  if (!f || !f.seek(0) || f.read(hdr, 24) != 24) return false;
  uint32_t gcount = be32(hdr);
  uint32_t bmOff = 24 + gcount * 28;
  if (!f.seek(24)) return false;

  for (uint32_t i = 0; i < gcount; i++) {
    uint8_t rec[28];
    int got = f.read(rec, 28);
    if (got != 28) return false;
    uint32_t u = be32(rec);
    int32_t gh = (int32_t)be32(rec + 4);
    int32_t gw = (int32_t)be32(rec + 8);
    int32_t adv = (int32_t)be32(rec + 12);
    int32_t dy = (int32_t)be32(rec + 16);
    int32_t dx = (int32_t)be32(rec + 20);
    for (uint8_t j = 0; j < n; j++) {
      if (chars[j] == ' ' || glyphs[j].found) continue;
      if ((uint32_t)chars[j] == u) {
        glyphs[j].bmOff = bmOff;
        glyphs[j].gw = (uint8_t)gw;
        glyphs[j].gh = (uint8_t)gh;
        glyphs[j].adv = (uint16_t)adv;
        glyphs[j].dy = (int16_t)dy;
        glyphs[j].dx = (int16_t)dx;
        glyphs[j].fid = fid;
        glyphs[j].found = true;
      }
    }
    bmOff += (uint32_t)((uint32_t)gw * (uint32_t)gh);
    if (all_glyphs_found(chars, glyphs, n)) break;
  }
  return true;
}

static bool unpack_lzss_a4(const uint8_t* src, uint16_t len, uint8_t* out, uint32_t out_len) {
  uint32_t packed_len = (out_len + 1) / 2;
  uint32_t i = 0, o = 0;
  while (i < len) {
    uint8_t flags = pgm_read_byte(src + i++);
    for (uint8_t bit = 0; bit < 8 && i < len; bit++) {
      if (flags & (1 << bit)) {
        if (o >= packed_len) return false;
        out[o++] = pgm_read_byte(src + i++);
      } else {
        if (i + 1 >= len || o >= packed_len) return false;
        uint16_t v = (uint16_t)pgm_read_byte(src + i) |
                     ((uint16_t)pgm_read_byte(src + i + 1) << 8);
        i += 2;
        uint32_t dist = (v & 0x7FF) + 1;
        uint32_t count = ((uint32_t)(v >> 11) & 0x1F) + 3;
        if (dist > o || count > packed_len - o) return false;
        for (uint32_t k = 0; k < count; k++) {
          out[o] = out[o - dist];
          o++;
        }
      }
    }
  }
  if (o != packed_len) return false;
  for (int32_t p = (int32_t)packed_len - 1; p >= 0; p--) {
    uint8_t v = out[p];
    uint32_t idx = (uint32_t)p * 2;
    out[idx] = (uint8_t)((v & 0x0F) * 17);
    if (idx + 1 < out_len) out[idx + 1] = (uint8_t)((v >> 4) * 17);
  }
  return true;
}

static bool load_glyph(FontHandle& h, const GlyphInfo& g, uint8_t* out, uint32_t bytes) {
  if (g.rle) return unpack_lzss_a4(g.rle, g.rleLen, out, bytes);
  return h.file && h.file.seek(g.bmOff) && h.file.read(out, bytes) == (int)bytes;
}

static uint16_t decode_utf8(const char*& p) {
  uint8_t c = (uint8_t)*p++;
  if (c < 0x80) return c;
  if ((c & 0xE0) == 0xC0 && *p) {
    return (uint16_t)(((c & 0x1F) << 6) | ((uint8_t)*p++ & 0x3F));
  }
  return c;
}

static int16_t space_adv(uint8_t size) {
  int16_t s = (int16_t)((size * 2) / 5);
  return s < 2 ? 2 : s;
}

static uint16_t blend565(uint16_t fg, uint16_t bg, uint8_t a) {
  uint32_t rxb = bg & 0xF81F;
  rxb += ((fg & 0xF81F) - rxb) * (a >> 2) >> 6;
  uint32_t xgx = bg & 0x07E0;
  xgx += ((fg & 0x07E0) - xgx) * a >> 8;
  return (uint16_t)((rxb & 0xF81F) | (xgx & 0x07E0));
}

static uint8_t sample_alpha(const uint8_t* src, uint32_t sw, uint32_t sh, int32_t fx, int32_t fy) {
  int32_t x0 = fx >> 8;
  int32_t y0 = fy >> 8;
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x0 >= (int32_t)sw) x0 = (int32_t)sw - 1;
  if (y0 >= (int32_t)sh) y0 = (int32_t)sh - 1;
  int32_t x1 = x0 + 1 < (int32_t)sw ? x0 + 1 : x0;
  int32_t y1 = y0 + 1 < (int32_t)sh ? y0 + 1 : y0;
  int32_t wx = fx & 255;
  int32_t wy = fy & 255;
  uint32_t a00 = src[y0 * (int32_t)sw + x0];
  uint32_t a10 = src[y0 * (int32_t)sw + x1];
  uint32_t a01 = src[y1 * (int32_t)sw + x0];
  uint32_t a11 = src[y1 * (int32_t)sw + x1];
  uint32_t top = a00 * (256 - wx) + a10 * wx;
  uint32_t bot = a01 * (256 - wx) + a11 * wx;
  return (uint8_t)((top * (256 - wy) + bot * wy) >> 16);
}

static int16_t render_styled(TFT_eSPI* tft, uint8_t font, uint8_t size, uint8_t weight,
                             int16_t x, int16_t y_top, const char* str, uint16_t color,
                             uint16_t bg, bool draw) {
  if (!str || !str[0] || !vlw_font_valid(font) || size == 0) return 0;
  uint8_t n = 0;
  uint16_t chars[MAX_GLYPHS];
  const char* p = str;
  while (*p) {
    if (n >= MAX_GLYPHS) return -1;
    chars[n++] = decode_utf8(p);
  }
  GlyphInfo glyphs[MAX_GLYPHS];
  for (uint8_t i = 0; i < n; i++) glyphs[i] = GlyphInfo{0, nullptr, 0, 0, 0, 0, 0, 0, 0, false};

  FontHandle fp, ff;
  if (!open_font(font, fp)) return -1;
  if (!collect_glyphs(fp, font, chars, glyphs, n)) {
    close_font(fp);
    return -1;
  }

  bool missing = false;
  for (uint8_t i = 0; i < n; i++) {
    if (chars[i] != ' ' && !glyphs[i].found) {
      missing = true;
      break;
    }
  }
  bool has_ff = false;
  if (missing && font != STOCK_ALIBABA20) {
    if (open_font(STOCK_ALIBABA20, ff)) {
      has_ff = true;
      collect_glyphs(ff, STOCK_ALIBABA20, chars, glyphs, n);
    }
  }

  int16_t cx = x;
  for (uint8_t i = 0; i < n; i++) {
    uint16_t u = chars[i];
    if (u == ' ') {
      cx += space_adv(size);
      continue;
    }
    GlyphInfo& g = glyphs[i];
    if (!g.found) {
      cx += space_adv(size);
      continue;
    }
    const StockFontInfo* gi = font_info(g.fid);
    uint16_t refh = gi ? gi->ref0_height : FONTS[0].ref0_height;
    uint32_t sfp = ((uint32_t)size * 256 + refh / 2) / refh;
    uint32_t dw = ((uint32_t)g.gw * sfp + 128) >> 8;
    if (dw < 1) dw = 1;
    if (dw > ROWBUF_W) {
      cx += space_adv(size);
      continue;
    }
    uint32_t dh;
    int16_t top;
    bool digit = (u >= '0' && u <= '9');
    if (digit) {
      dh = size;
      top = y_top;
    } else if (u == ':' || u == '-') {
      dh = ((uint32_t)g.gh * sfp + 128) >> 8;
      if (dh < 1) dh = 1;
      top = y_top + (int16_t)((size - (int16_t)dh) / 2);
    } else {
      dh = ((uint32_t)g.gh * sfp + 128) >> 8;
      if (dh < 1) dh = 1;
      int16_t dhs = (int16_t)(((uint32_t)g.dy * sfp + 128) >> 8);
      top = y_top + (int16_t)size - dhs;
    }
    int16_t gx = cx + (int16_t)(((int32_t)g.dx * (int32_t)sfp + 128) >> 8);
    uint32_t bytes = (uint32_t)g.gw * g.gh;
    uint32_t adv = ((uint32_t)g.adv * sfp + 128) >> 8;
    if (adv < 1) adv = 1;
    // Push one opaque advance-width cell per glyph (background + glyph pixels
    // together). This overwrites the old character in a single pass instead of
    // clearing a rectangle first, which removes flicker on partial redraws.
    uint32_t cell_w = adv + (weight ? 1 : 0);
    bool can_draw = draw && gx > -200 && top > -200 && cell_w <= ROWBUF_W;
    if (can_draw) {
      FontHandle& fh = (g.fid == font) ? fp : ff;
      if (bytes > sizeof(s_raw) || !load_glyph(fh, g, s_raw, bytes)) {
        can_draw = false;
      }
    }
    if (can_draw) {
      long maxfx = ((long)g.gw - 1) * 256;
      long maxfy = ((long)g.gh - 1) * 256;
      int32_t xoff = (int32_t)gx - cx;
      int16_t line_bottom = (int16_t)(y_top + size);
      int16_t cell_top = top < y_top ? top : y_top;
      int16_t glyph_bottom = (int16_t)(top + (int16_t)dh);
      int16_t cell_bottom = glyph_bottom > line_bottom ? glyph_bottom : line_bottom;
      uint32_t cell_h = (uint32_t)(cell_bottom - cell_top);
      for (uint32_t ty = 0; ty < cell_h; ty++) {
        for (uint32_t k = 0; k < cell_w; k++) s_row[k] = bg;
        int32_t gy = (int32_t)cell_top + (int32_t)ty - (int32_t)top;
        if (gy >= 0 && gy < (int32_t)dh) {
          long fy = ((long)(2 * gy + 1) * g.gh * 128) / (long)dh - 128;
          if (fy < 0) fy = 0;
          if (fy > maxfy) fy = maxfy;
          for (uint32_t tx = 0; tx < dw; tx++) {
            long fx = ((long)(2 * tx + 1) * g.gw * 128) / (long)dw - 128;
            if (fx < 0) fx = 0;
            if (fx > maxfx) fx = maxfx;
            uint8_t a = sample_alpha(s_raw, g.gw, g.gh, (int32_t)fx, (int32_t)fy);
            if (a) {
              uint16_t c = blend565(color, bg, a);
              int32_t idx = xoff + (int32_t)tx;
              if (idx >= 0 && idx < (int32_t)cell_w) s_row[idx] = c;
              if (weight && idx + 1 >= 0 && idx + 1 < (int32_t)cell_w) s_row[idx + 1] = c;
            }
          }
        }
        tft->pushImage(cx, (int16_t)(cell_top + (int16_t)ty), (int32_t)cell_w, 1, s_row);
      }
    }
    cx += (int16_t)adv;
  }
  close_font(fp);
  if (has_ff) close_font(ff);
  int16_t width = (int16_t)(cx - x);
  if (weight) width++;
  return width;
}

int16_t vlw_text_width(uint8_t font, uint8_t size, uint8_t weight, const char* str) {
  return render_styled(nullptr, font, size, weight, 0, 0, str, 0, 0, false);
}

int16_t vlw_draw_text(TFT_eSPI& tft, uint8_t font, uint8_t size, uint8_t weight, int16_t x,
                      int16_t y_top, const char* str, uint16_t color, uint16_t bg) {
  return render_styled(&tft, font, size, weight, x, y_top, str, color, bg, true);
}

static int16_t date_dash_shift(uint8_t font, uint8_t size, uint8_t weight, const char* str) {
  if (font != STOCK_DIGITAL7_MONO || !str) return 0;
  const char* dash = strchr(str, '-');
  if (!dash || !dash[1]) return 0;
  const char* nextp = dash + 1;
  uint16_t chars[2] = {(uint16_t)'-', decode_utf8(nextp)};
  GlyphInfo g[2] = {};
  FontHandle fp, ff;
  if (!open_font(font, fp)) return 0;
  collect_glyphs(fp, font, chars, g, 2);
  bool has_ff = false;
  if ((!g[0].found || !g[1].found) && font != STOCK_ALIBABA20) {
    if (open_font(STOCK_ALIBABA20, ff)) {
      has_ff = true;
      collect_glyphs(ff, STOCK_ALIBABA20, chars, g, 2);
    }
  }
  int16_t shift = 0;
  if (g[0].found && g[1].found) {
    const StockFontInfo* d_info = font_info(g[0].fid);
    const StockFontInfo* n_info = font_info(g[1].fid);
    uint16_t d_ref = d_info ? d_info->ref0_height : FONTS[0].ref0_height;
    uint16_t n_ref = n_info ? n_info->ref0_height : FONTS[0].ref0_height;
    int32_t dsfp = ((int32_t)size * 256 + d_ref / 2) / d_ref;
    int32_t nsfp = ((int32_t)size * 256 + n_ref / 2) / n_ref;
    int32_t adv = ((int32_t)g[0].adv * dsfp + 128) >> 8;
    if (adv < 1) adv = 1;
    int32_t dash_right = ((int32_t)(g[0].dx + g[0].gw) * dsfp + 128) >> 8;
    int32_t next_left = ((int32_t)g[1].dx * nsfp + 128) >> 8;
    int32_t right_pad = adv - dash_right;
    if (right_pad < 0) right_pad = 0;
    right_pad += weight ? 1 : 0;
    int32_t free_gap = adv + next_left - dash_right;
    int32_t max_shift = (adv * 7 + 5) / 10;
    int32_t allow = free_gap - right_pad;
    if (allow < 0) allow = 0;
    shift = (int16_t)(max_shift < allow ? max_shift : allow);
  }
  close_font(fp);
  if (has_ff) close_font(ff);
  return shift;
}

static int16_t render_date_styled(TFT_eSPI* tft, uint8_t font, uint8_t size, uint8_t weight,
                                  int16_t x, int16_t y_top, const char* str, uint16_t color,
                                  uint16_t bg, bool draw) {
  int16_t shift = date_dash_shift(font, size, weight, str);
  const char* dash = str ? strchr(str, '-') : nullptr;
  if (shift <= 0 || !dash) return render_styled(tft, font, size, weight, x, y_top, str, color, bg, draw);
  size_t pre_len = (size_t)(dash - str) + 1;
  char pre[16];
  char suffix[16];
  size_t suf_len = strlen(dash + 1);
  if (pre_len >= sizeof(pre) || suf_len >= sizeof(suffix) || suf_len == 0) {
    return render_styled(tft, font, size, weight, x, y_top, str, color, bg, draw);
  }
  memcpy(pre, str, pre_len);
  pre[pre_len] = 0;
  memcpy(suffix, dash + 1, suf_len + 1);
  int16_t pre_adv = render_styled(nullptr, font, size, 0, 0, 0, pre, 0, 0, false);
  int16_t suf_w = render_styled(nullptr, font, size, weight, 0, 0, suffix, 0, 0, false);
  if (pre_adv < 0 || suf_w < 0) return render_styled(tft, font, size, weight, x, y_top, str, color, bg, draw);
  if (draw) {
    render_styled(tft, font, size, weight, (int16_t)(x + pre_adv - shift), y_top, suffix, color, bg, true);
    render_styled(tft, font, size, weight, x, y_top, pre, color, bg, true);
  }
  return (int16_t)(pre_adv - shift + suf_w);
}

int16_t vlw_text_width_date(uint8_t font, uint8_t size, uint8_t weight, const char* str) {
  return render_date_styled(nullptr, font, size, weight, 0, 0, str, 0, 0, false);
}

int16_t vlw_draw_text_date(TFT_eSPI& tft, uint8_t font, uint8_t size, uint8_t weight, int16_t x,
                           int16_t y_top, const char* str, uint16_t color, uint16_t bg) {
  return render_date_styled(&tft, font, size, weight, x, y_top, str, color, bg, true);
}
