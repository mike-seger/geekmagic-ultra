#pragma once
#include <Arduino.h>
class DrawTarget;

struct FinanceColors {
  uint16_t bg;
  uint16_t quotes_bg;
  uint16_t chart_bg;
  uint16_t border;
  uint16_t badge;
  uint16_t badge_text;
  uint16_t symbol;
  uint16_t clock;
  uint16_t price;
  uint16_t up;
  uint16_t down;
  uint16_t muted;
  uint16_t grid;
  uint16_t range;
  bool badge_auto;
};

void finance_begin();
void finance_loop();
void finance_ui_update(bool force);
void finance_ui_invalidate();

uint8_t finance_symbol_count();
const char* finance_symbol_at(uint8_t i);
uint8_t finance_cycle_seconds();
uint8_t finance_refresh_minutes();
uint8_t finance_row_gap();
int8_t finance_stay_index();
const FinanceColors& finance_colors();
void finance_get_default_colors(FinanceColors& out);
bool finance_set_config(const String& symbols_csv, uint8_t cycle_s, uint8_t refresh_min,
                        int8_t stay_index, const FinanceColors* colors = nullptr,
                        int row_gap = -1);

void finance_render_snapshot(DrawTarget& target);
const char* finance_current_symbol();
bool finance_current_quote(double* price, double* change_pct, double* change_abs);
