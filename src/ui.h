#pragma once
#include <Arduino.h>
#include <time.h>
#include "draw_target.h"
#include "weather.h"

TFT_eSPI& ui_tft();
DrawTarget& ui_target();
DrawTarget* ui_swap_target(DrawTarget* next);

enum UiScreenMode : uint8_t { UI_SCREEN_MESSAGE = 0, UI_SCREEN_WEATHER = 1, UI_SCREEN_FINANCE = 2 };
void ui_set_screen_mode(UiScreenMode mode);
UiScreenMode ui_screen_mode();
void ui_render_snapshot(DrawTarget& target);

void ui_begin();
bool ui_is_ready();
void ui_set_brightness(uint8_t pct);
void ui_show_message(const char* l1, const char* l2 = nullptr, const char* l3 = nullptr);
void ui_draw_full(const struct tm& lt, const WeatherData& w);
void ui_draw_time(int hour, int minute, int second);
void ui_draw_seconds(int second);
bool ui_draw_date(const struct tm& lt);
void ui_request_full_redraw(uint32_t delay_ms = 0);
