#pragma once
#include <Arduino.h>
class TFT_eSPI;
TFT_eSPI& ui_tft();
#include <time.h>
#include "weather.h"

void ui_begin();
bool ui_is_ready();
void ui_set_brightness(uint8_t pct);
void ui_show_message(const char* l1, const char* l2 = nullptr, const char* l3 = nullptr);
void ui_draw_full(const struct tm& lt, const WeatherData& w);
void ui_draw_time(int hour, int minute, int second);
void ui_draw_seconds(int second);
bool ui_draw_date(const struct tm& lt);
void ui_request_full_redraw(uint32_t delay_ms = 0);
