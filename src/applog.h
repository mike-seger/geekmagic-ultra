#pragma once
#include <Arduino.h>

// Persistent application log at /var/app.log with /var/app-old.log rotation.
void applog_init();
void applog_set_enabled(bool enabled);
bool applog_is_enabled();
void applog(const char* fmt, ...);
void applog_loop();
