#include "preview.h"

#include <ESP8266WebServer.h>

#include "applog.h"
#include "draw_target.h"
#include "finance.h"
#include "ui.h"
#include "vlw.h"

namespace {
constexpr int32_t SCREEN_W = 240;
constexpr int32_t SCREEN_H = 240;
constexpr int32_t BAND_H = 4;
constexpr uint32_t PREVIEW_MIN_FREE_AFTER_ALLOC = 12000;

uint16_t* s_band = nullptr;
uint8_t s_out[512];
size_t s_out_len = 0;
uint32_t s_version = 0;
bool s_version_init = false;
bool s_rendering = false;

void ensure_version() {
  if (s_version_init) return;
  s_version_init = true;
  s_version = 0x80000000u ^ ((uint32_t)ESP.getChipId() << 8) ^ ((uint32_t)micros() & 0xFFFFu);
}

class BandTarget : public DrawTarget {
 public:
  BandTarget(int32_t y0, int32_t h) : y0_(y0), y1_(y0 + h) {}

  void fillScreen(uint16_t color) override { fillRect(0, 0, SCREEN_W, SCREEN_H, color); }

  void drawPixel(int32_t x, int32_t y, uint16_t color) override {
    if (x < 0 || x >= SCREEN_W || y < y0_ || y >= y1_ || !s_band) return;
    s_band[(y - y0_) * SCREEN_W + x] = color;
  }

  void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t color) override {
    int32_t x0 = x, x1 = x + w, yy0 = y, yy1 = y + h;
    if (x0 < 0) x0 = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (yy0 < y0_) yy0 = y0_;
    if (yy1 > y1_) yy1 = y1_;
    if (x1 <= x0 || yy1 <= yy0 || !s_band) return;
    for (int32_t yy = yy0; yy < yy1; yy++) {
      uint16_t* row = &s_band[(yy - y0_) * SCREEN_W];
      for (int32_t xx = x0; xx < x1; xx++) row[xx] = color;
    }
  }

  void drawFastHLine(int32_t x, int32_t y, int32_t w, uint16_t color) override {
    fillRect(x, y, w, 1, color);
  }
  void drawFastVLine(int32_t x, int32_t y, int32_t h, uint16_t color) override {
    fillRect(x, y, 1, h, color);
  }

  void fillCircle(int32_t x0, int32_t y0, int32_t r, uint16_t color) override {
    int32_t x = 0, dx = 1, dy = r + r, p = -(r >> 1);
    fillRect(x0 - r, y0, dy + 1, 1, color);
    while (x < r) {
      if (p >= 0) {
        fillRect(x0 - x, y0 + r, dx, 1, color);
        fillRect(x0 - x, y0 - r, dx, 1, color);
        dy -= 2;
        p -= dy;
        r--;
      }
      dx += 2;
      p += dx;
      x++;
      fillRect(x0 - r, y0 + x, dy + 1, 1, color);
      fillRect(x0 - r, y0 - x, dy + 1, 1, color);
    }
  }

  void fillRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r,
                     uint16_t color) override {
    fillRect(x, y + r, w, h - r - r, color);
    fillCircleHelper(x + r, y + h - r - 1, r, 1, w - r - r - 1, color);
    fillCircleHelper(x + r, y + r, r, 2, w - r - r - 1, color);
  }

  void drawRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r,
                     uint16_t color) override {
    drawFastHLine(x + r, y, w - r - r, color);
    drawFastHLine(x + r, y + h - 1, w - r - r, color);
    drawFastVLine(x, y + r, h - r - r, color);
    drawFastVLine(x + w - 1, y + r, h - r - r, color);
    drawCircleHelper(x + r, y + r, r, 1, color);
    drawCircleHelper(x + w - r - 1, y + r, r, 2, color);
    drawCircleHelper(x + w - r - 1, y + h - r - 1, r, 4, color);
    drawCircleHelper(x + r, y + h - r - 1, r, 8, color);
  }

  void drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t color) override {
    bool steep = abs(y1 - y0) > abs(x1 - x0);
    if (steep) {
      int32_t t = x0; x0 = y0; y0 = t;
      t = x1; x1 = y1; y1 = t;
    }
    if (x0 > x1) {
      int32_t t = x0; x0 = x1; x1 = t;
      t = y0; y0 = y1; y1 = t;
    }
    int32_t dx = x1 - x0, dy = abs(y1 - y0);
    int32_t err = dx >> 1, ystep = (y0 < y1) ? 1 : -1;
    int32_t xs = x0, dlen = 0;
    if (steep) {
      for (; x0 <= x1; x0++) {
        dlen++;
        err -= dy;
        if (err < 0) {
          if (dlen == 1) drawPixel(y0, xs, color);
          else drawFastVLine(y0, xs, dlen, color);
          dlen = 0;
          y0 += ystep;
          xs = x0 + 1;
          err += dx;
        }
      }
      if (dlen) drawFastVLine(y0, xs, dlen, color);
    } else {
      for (; x0 <= x1; x0++) {
        dlen++;
        err -= dy;
        if (err < 0) {
          if (dlen == 1) drawPixel(xs, y0, color);
          else drawFastHLine(xs, y0, dlen, color);
          dlen = 0;
          y0 += ystep;
          xs = x0 + 1;
          err += dx;
        }
      }
      if (dlen) drawFastHLine(xs, y0, dlen, color);
    }
  }

  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* data) override {
    blit(x, y, w, h, data, false, 0);
  }
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* data,
                 uint16_t transparent) override {
    blit(x, y, w, h, data, true, transparent);
  }
  int32_t clipY0() const override { return y0_; }
  int32_t clipY1() const override { return y1_; }

 private:
  int32_t y0_, y1_;

  void fillCircleHelper(int32_t x0, int32_t y0, int32_t r, uint8_t cornername, int32_t delta,
                        uint16_t color) {
    int32_t f = 1 - r, ddF_x = 1, ddF_y = -r - r, y = 0;
    delta++;
    while (y < r) {
      if (f >= 0) {
        if (cornername & 0x1) fillRect(x0 - y, y0 + r, y + y + delta, 1, color);
        if (cornername & 0x2) fillRect(x0 - y, y0 - r, y + y + delta, 1, color);
        r--;
        ddF_y += 2;
        f += ddF_y;
      }
      y++;
      ddF_x += 2;
      f += ddF_x;
      if (cornername & 0x1) fillRect(x0 - r, y0 + y, r + r + delta, 1, color);
      if (cornername & 0x2) fillRect(x0 - r, y0 - y, r + r + delta, 1, color);
    }
  }

  void drawCircleHelper(int32_t x0, int32_t y0, int32_t rr, uint8_t cornername, uint16_t color) {
    if (rr <= 0) return;
    int32_t f = 1 - rr, ddF_x = 1, ddF_y = -2 * rr, xe = 0, xs = 0, len = 0;
    do {
      while (f < 0) {
        ++xe;
        f += (ddF_x += 2);
      }
      f += (ddF_y += 2);
      if (xe - xs == 1) {
        if (cornername & 0x1) {
          drawPixel(x0 - xe, y0 - rr, color);
          drawPixel(x0 - rr, y0 - xe, color);
        }
        if (cornername & 0x2) {
          drawPixel(x0 + rr, y0 - xe, color);
          drawPixel(x0 + xs + 1, y0 - rr, color);
        }
        if (cornername & 0x4) {
          drawPixel(x0 + xs + 1, y0 + rr, color);
          drawPixel(x0 + rr, y0 + xs + 1, color);
        }
        if (cornername & 0x8) {
          drawPixel(x0 - rr, y0 + xs + 1, color);
          drawPixel(x0 - xe, y0 + rr, color);
        }
      } else {
        len = xe - xs++;
        if (cornername & 0x1) {
          drawFastHLine(x0 - xe, y0 - rr, len, color);
          drawFastVLine(x0 - rr, y0 - xe, len, color);
        }
        if (cornername & 0x2) {
          drawFastVLine(x0 + rr, y0 - xe, len, color);
          drawFastHLine(x0 + xs, y0 - rr, len, color);
        }
        if (cornername & 0x4) {
          drawFastHLine(x0 + xs, y0 + rr, len, color);
          drawFastVLine(x0 + rr, y0 + xs, len, color);
        }
        if (cornername & 0x8) {
          drawFastVLine(x0 - rr, y0 + xs, len, color);
          drawFastHLine(x0 - xe, y0 + rr, len, color);
        }
      }
      xs = xe;
    } while (xe < rr--);
  }

  void blit(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* data, bool use_key,
            uint16_t key) {
    if (w <= 0 || h <= 0) return;
    int32_t sx0 = 0, sx1 = w;
    if (x < 0) sx0 = -x;
    if (x + w > SCREEN_W) sx1 = SCREEN_W - x;
    if (sx1 <= sx0) return;
    if (!s_band) return;
    for (int32_t row = 0; row < h; row++) {
      int32_t gy = y + row;
      if (gy < y0_ || gy >= y1_) continue;
      const uint16_t* src = data + row * w;
      uint16_t* dst = &s_band[(gy - y0_) * SCREEN_W] + x + sx0;
      if (use_key) {
        for (int32_t sx = sx0; sx < sx1; sx++) {
          uint16_t v = src[sx];
          if (v != key) dst[sx - sx0] = v;
        }
      } else {
        for (int32_t sx = sx0; sx < sx1; sx++) dst[sx - sx0] = src[sx];
      }
    }
  }
};

void flush_out(ESP8266WebServer& server) {
  if (!s_out_len) return;
  server.sendContent((const char*)s_out, s_out_len);
  s_out_len = 0;
}

void emit_byte(ESP8266WebServer& server, uint8_t b) {
  if (s_out_len >= sizeof(s_out)) flush_out(server);
  s_out[s_out_len++] = b;
}

void emit_literal(ESP8266WebServer& server, const uint16_t* pix, int32_t n) {
  if (n <= 0) return;
  emit_byte(server, (uint8_t)(n - 1));
  for (int32_t i = 0; i < n; i++) {
    uint16_t v = pix[i];
    emit_byte(server, (uint8_t)(v >> 8));
    emit_byte(server, (uint8_t)(v & 0xFF));
  }
}

void encode_band(ESP8266WebServer& server, const uint16_t* pix, int32_t count) {
  int32_t lit_start = 0, lit_len = 0;
  int32_t i = 0;
  while (i < count) {
    int32_t run = 1;
    while (i + run < count && pix[i + run] == pix[i] && run < 128) run++;
    if (run >= 2) {
      if (lit_len) {
        emit_literal(server, pix + lit_start, lit_len);
        lit_len = 0;
      }
      int32_t left = run;
      while (left > 0) {
        int32_t chunk = left > 128 ? 128 : left;
        emit_byte(server, (uint8_t)(0x80 | (chunk - 1)));
        uint16_t v = pix[i];
        emit_byte(server, (uint8_t)(v >> 8));
        emit_byte(server, (uint8_t)(v & 0xFF));
        left -= chunk;
      }
      i += run;
      lit_start = i;
    } else {
      if (!lit_len) lit_start = i;
      lit_len++;
      if (lit_len == 128) {
        emit_literal(server, pix + lit_start, lit_len);
        lit_len = 0;
      }
      i++;
    }
  }
  if (lit_len) emit_literal(server, pix + lit_start, lit_len);
}
}  // namespace

void preview_mark_dirty() {
  if (s_rendering) return;
  ensure_version();
  s_version++;
}

uint32_t preview_version() {
  ensure_version();
  return s_version;
}

bool preview_is_rendering() { return s_rendering; }

void preview_stream(ESP8266WebServer& server) {
  if (!ui_is_ready()) {
    server.send(503, "text/plain", "Display not ready");
    return;
  }
  const uint32_t ver = preview_version();
  if (server.hasArg("v")) {
    uint32_t want = (uint32_t)strtoul(server.arg("v").c_str(), nullptr, 10);
    if (want == ver) {
      server.sendHeader("Cache-Control", "no-store");
      server.sendHeader("X-Preview-Version", String(ver));
      server.send(304, "text/plain", "");
      return;
    }
  }
  const size_t band_bytes = sizeof(uint16_t) * SCREEN_W * BAND_H;
  if (ESP.getFreeHeap() < band_bytes + PREVIEW_MIN_FREE_AFTER_ALLOC) {
    applog("preview skipped low heap=%u", ESP.getFreeHeap());
    server.sendHeader("Cache-Control", "no-store");
    server.send(503, "text/plain", "Device busy");
    return;
  }
  s_band = (uint16_t*)malloc(band_bytes);
  if (!s_band) {
    applog("preview alloc failed heap=%u", ESP.getFreeHeap());
    server.send(503, "text/plain", "No memory");
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Preview-Width", String(SCREEN_W));
  server.sendHeader("X-Preview-Height", String(SCREEN_H));
  server.sendHeader("X-Preview-Format", "packbits565be");
  server.sendHeader("X-Preview-Version", String(ver));
  if (!server.chunkedResponseModeStart(200, "application/octet-stream")) {
    free(s_band);
    s_band = nullptr;
    server.send(503, "text/plain", "Chunked response required");
    return;
  }
  const uint32_t started = millis();
  applog("preview start ver=%lu heap=%u", (unsigned long)ver, ESP.getFreeHeap());
  s_out_len = 0;
  s_rendering = true;
  vlw_preview_begin();
  for (int32_t by = 0; by < SCREEN_H; by += BAND_H) {
    int32_t bh = SCREEN_H - by;
    if (bh > BAND_H) bh = BAND_H;
    memset(s_band, 0, sizeof(uint16_t) * SCREEN_W * (size_t)bh);
    BandTarget target(by, bh);
    if (ui_screen_mode() == UI_SCREEN_FINANCE) finance_render_snapshot(target);
    else ui_render_snapshot(target);
    const int32_t pixels = SCREEN_W * bh;
    encode_band(server, s_band, pixels);
    flush_out(server);
    yield();
  }
  vlw_preview_end();
  s_rendering = false;
  free(s_band);
  s_band = nullptr;
  server.chunkedResponseFinalize();
  applog("preview done %lums heap=%u", (unsigned long)(millis() - started), ESP.getFreeHeap());
}
