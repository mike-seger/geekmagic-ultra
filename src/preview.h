#pragma once
#include <Arduino.h>
#include <ESP8266WebServer.h>

// Streams the current 240x240 TFT contents as raw RGB565 (big-endian pixels).
void preview_stream(ESP8266WebServer& server);

// Incremented whenever the real display contents change; snapshot rendering
// runs while preview_is_rendering() is true and does not mark dirty itself.
void preview_mark_dirty();
uint32_t preview_version();
bool preview_is_rendering();
