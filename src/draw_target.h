#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>

// Minimal drawing surface shared by the real TFT and the preview band rasterizer.
class DrawTarget {
 public:
  virtual ~DrawTarget() {}
  virtual void fillScreen(uint16_t color) = 0;
  virtual void drawPixel(int32_t x, int32_t y, uint16_t color) = 0;
  virtual void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t color) = 0;
  virtual void fillRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r,
                             uint16_t color) = 0;
  virtual void drawRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r,
                             uint16_t color) = 0;
  virtual void fillCircle(int32_t x, int32_t y, int32_t r, uint16_t color) = 0;
  virtual void drawFastHLine(int32_t x, int32_t y, int32_t w, uint16_t color) = 0;
  virtual void drawFastVLine(int32_t x, int32_t y, int32_t h, uint16_t color) = 0;
  virtual void drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t color) = 0;
  virtual void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* data) = 0;
  virtual void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* data,
                         uint16_t transparent) = 0;
  virtual int32_t clipY0() const = 0;
  virtual int32_t clipY1() const = 0;
};

class TftDrawTarget : public DrawTarget {
 public:
  explicit TftDrawTarget(TFT_eSPI& tft) : tft_(tft) {}
  void fillScreen(uint16_t color) override { tft_.fillScreen(color); }
  void drawPixel(int32_t x, int32_t y, uint16_t color) override { tft_.drawPixel(x, y, color); }
  void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t color) override {
    tft_.fillRect(x, y, w, h, color);
  }
  void fillRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r,
                     uint16_t color) override {
    tft_.fillRoundRect(x, y, w, h, r, color);
  }
  void drawRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r,
                     uint16_t color) override {
    tft_.drawRoundRect(x, y, w, h, r, color);
  }
  void fillCircle(int32_t x, int32_t y, int32_t r, uint16_t color) override {
    tft_.fillCircle(x, y, r, color);
  }
  void drawFastHLine(int32_t x, int32_t y, int32_t w, uint16_t color) override {
    tft_.drawFastHLine(x, y, w, color);
  }
  void drawFastVLine(int32_t x, int32_t y, int32_t h, uint16_t color) override {
    tft_.drawFastVLine(x, y, h, color);
  }
  void drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t color) override {
    tft_.drawLine(x0, y0, x1, y1, color);
  }
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* data) override {
    tft_.pushImage(x, y, w, h, (uint16_t*)data);
  }
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* data,
                 uint16_t transparent) override {
    tft_.pushImage(x, y, w, h, (uint16_t*)data, transparent);
  }
  int32_t clipY0() const override { return 0; }
  int32_t clipY1() const override { return 240; }

 private:
  TFT_eSPI& tft_;
};
