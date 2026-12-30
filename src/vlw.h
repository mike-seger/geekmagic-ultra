#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>

enum StockFontId {
  STOCK_DX60 = 0,
  STOCK_AF120,
  STOCK_AF80,
  STOCK_AF40,
  STOCK_DD120,
  STOCK_ALIBABA20,
  STOCK_APPS,
  STOCK_FONT_COUNT
};

uint8_t vlw_font_count();
const char* vlw_font_name(uint8_t id);
int8_t vlw_font_id(const char* name);

// Returns the advance width, or -1 if the primary font file is unavailable.
// y_top is the top of the cap-height box; digits are normalised to size px.
int16_t vlw_text_width(uint8_t font, uint8_t size, uint8_t weight, const char* str);
int16_t vlw_draw_text(TFT_eSPI& tft, uint8_t font, uint8_t size, uint8_t weight, int16_t x,
                      int16_t y_top, const char* str, uint16_t color, uint16_t bg);
