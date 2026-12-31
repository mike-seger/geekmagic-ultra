#pragma once
#include <Arduino.h>

enum StyleElement {
  EL_CLOCK = 0,
  EL_SECONDS,
  EL_DATE,
  EL_DAY,
  EL_HIGH,
  EL_LOW,
  EL_CUR_TEMP,
  EL_COUNT
};

struct ElementStyle {
  uint8_t font;    // StockFontId
  uint8_t size;    // cap height in pixels
  uint8_t weight;  // 0 = normal, 1 = synthetic bold
  uint16_t color;  // RGB565
};

struct AltStyle {
  ElementStyle el[EL_COUNT];
  uint16_t clock_accent;
  uint16_t border;
  uint16_t bg;
  uint8_t cur_icon_size;
  uint8_t fc_icon_size;
  uint8_t bottom_margin;
};

extern AltStyle g_style;

void style_set_defaults();
void style_get_defaults(AltStyle& out);
void style_validate();
void style_load();
bool style_save();
