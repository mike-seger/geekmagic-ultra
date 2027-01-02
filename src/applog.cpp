#include "applog.h"

#include <LittleFS.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "assets/build_version.h"
#include "config.h"

extern volatile int16_t g_tz_offset_sec;

namespace {
const char* LOG_DIR = "/var";
const char* LOG_PATH = "/var/app.log";
const char* LOG_OLD_PATH = "/var/app-old.log";
constexpr size_t LOG_MAX_BYTES = 50 * 1024;
constexpr uint32_t HEAP_LOG_INTERVAL_MS = 60000;
constexpr uint32_t LOW_HEAP_LOG_INTERVAL_MS = 5000;
constexpr uint32_t LOW_HEAP_BYTES = 9000;

bool s_enabled = false;
uint32_t s_last_heap_log_ms = 0;
uint32_t s_last_low_heap_ms = 0;
uint32_t s_min_heap = 0xFFFFFFFFu;

void format_timestamp(char* out, size_t cap) {
  time_t now = time(nullptr);
  if (now > 1600000000) {
    int32_t off = (g_cfg.tz_mode == 1) ? (int32_t)g_cfg.tz_minutes * 60 : (int32_t)g_tz_offset_sec;
    time_t lt = now + off;
    struct tm t;
    gmtime_r(&lt, &t);
    snprintf(out, cap, "%04d-%02d-%02d %02d:%02d:%02d", t.tm_year + 1900, t.tm_mon + 1,
             t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
  } else {
    snprintf(out, cap, "uptime %lus", (unsigned long)(millis() / 1000));
  }
}

void append_line(const char* line, size_t len) {
  if (!g_fs_ok || !line || !len) return;
  if (!LittleFS.exists(LOG_DIR)) LittleFS.mkdir(LOG_DIR);
  size_t cur = 0;
  File old = LittleFS.open(LOG_PATH, "r");
  if (old) {
    cur = old.size();
    old.close();
  }
  if (cur && cur + len > LOG_MAX_BYTES) {
    LittleFS.remove(LOG_OLD_PATH);
    LittleFS.rename(LOG_PATH, LOG_OLD_PATH);
  }
  File f = LittleFS.open(LOG_PATH, "a");
  if (!f) return;
  f.write((const uint8_t*)line, len);
  f.close();
}
}  // namespace

void applog_init() {
  if (g_fs_ok && !LittleFS.exists(LOG_DIR)) LittleFS.mkdir(LOG_DIR);
  s_enabled = g_cfg.log_enabled != 0;
  s_last_heap_log_ms = millis();
  s_min_heap = ESP.getFreeHeap();
  if (s_enabled) {
    applog("boot fw=%s reset=%s heap=%u maxblk=%u frag=%u app=%u", ALT_FW_VERSION,
           ESP.getResetReason().c_str(), ESP.getFreeHeap(), ESP.getMaxFreeBlockSize(),
           ESP.getHeapFragmentation(), g_cfg.active_app);
  }
}

void applog_set_enabled(bool enabled) {
  if (enabled && !s_enabled) {
    s_enabled = true;
    s_last_heap_log_ms = millis();
    s_min_heap = ESP.getFreeHeap();
    applog("logging enabled heap=%u", ESP.getFreeHeap());
  } else if (!enabled && s_enabled) {
    applog("logging disabled");
    s_enabled = false;
  }
}

bool applog_is_enabled() { return s_enabled; }

void applog(const char* fmt, ...) {
  if (!s_enabled || !g_fs_ok || !fmt) return;
  char msg[176];
  va_list args;
  va_start(args, fmt);
  vsnprintf(msg, sizeof(msg), fmt, args);
  va_end(args);
  char ts[32];
  format_timestamp(ts, sizeof(ts));
  char line[224];
  int n = snprintf(line, sizeof(line), "%s %s\n", ts, msg);
  if (n <= 0) return;
  if ((size_t)n >= sizeof(line)) n = (int)sizeof(line) - 1;
  append_line(line, (size_t)n);
}

void applog_loop() {
  if (!s_enabled || !g_fs_ok) return;
  uint32_t now = millis();
  uint32_t free_heap = ESP.getFreeHeap();
  if (free_heap < s_min_heap) s_min_heap = free_heap;

  if (free_heap < LOW_HEAP_BYTES && now - s_last_low_heap_ms >= LOW_HEAP_LOG_INTERVAL_MS) {
    s_last_low_heap_ms = now;
    applog("LOW HEAP free=%u min=%u maxblk=%u frag=%u app=%u uptime=%lu", free_heap, s_min_heap,
           ESP.getMaxFreeBlockSize(), ESP.getHeapFragmentation(), g_cfg.active_app,
           (unsigned long)(now / 1000));
  }
  if (now - s_last_heap_log_ms >= HEAP_LOG_INTERVAL_MS) {
    s_last_heap_log_ms = now;
    applog("heap free=%u min=%u maxblk=%u frag=%u app=%u uptime=%lu", free_heap, s_min_heap,
           ESP.getMaxFreeBlockSize(), ESP.getHeapFragmentation(), g_cfg.active_app,
           (unsigned long)(now / 1000));
    s_min_heap = free_heap;
  }
}
