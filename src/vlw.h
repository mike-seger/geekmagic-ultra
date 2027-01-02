#pragma once
#include <Arduino.h>
#include "draw_target.h"

// Sparse legacy IDs keep existing /style.json font indexes valid.
enum StockFontId {
  STOCK_ALIBABA20 = 5,
  STOCK_APPS = 6,
  STOCK_AUTOMATE_REGULAR = 7,
  STOCK_AUTOMATE_LIGHT = 8,
  STOCK_AUTOMATA_REGULAR = 9,
  STOCK_AUTOMATA_LIGHT = 10,
  STOCK_DIGITAL7_MONO = 11,
};

constexpr uint8_t STOCK_FONT_COUNT = 7;

void vlw_preview_begin();
void vlw_preview_end();
uint8_t vlw_font_count();
uint8_t vlw_font_id_at(uint8_t index);
bool vlw_font_valid(uint8_t id);
const char* vlw_font_name(uint8_t id);
int8_t vlw_font_id(const char* name);

// Returns the advance width, or -1 if the primary font file is unavailable.
// y_top is the top of the cap-height box; digits are normalised to size px.
int16_t vlw_text_width(uint8_t font, uint8_t size, uint8_t weight, const char* str);
int16_t vlw_draw_text(DrawTarget& tft, uint8_t font, uint8_t size, uint8_t weight, int16_t x,
                      int16_t y_top, const char* str, uint16_t color, uint16_t bg);
// Draws glyph pixels only, preserving the pixels already on screen underneath.
int16_t vlw_draw_text_transparent(DrawTarget& tft, uint8_t font, uint8_t size, uint8_t weight,
                                  int16_t x, int16_t y_top, const char* str, uint16_t color);

// Date strings: in Digital7Mono, the MM-DD after the first '-' shifts left by 70% of a
// digit advance (clamped so the first month digit stays clear of the dash).
int16_t vlw_text_width_date(uint8_t font, uint8_t size, uint8_t weight, const char* str);
int16_t vlw_draw_text_date(DrawTarget& tft, uint8_t font, uint8_t size, uint8_t weight, int16_t x,
                           int16_t y_top, const char* str, uint16_t color, uint16_t bg);
