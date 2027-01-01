#include "timesync.h"

#include <Arduino.h>
#include <limits.h>
#include <math.h>
#include <sys/time.h>

namespace {

constexpr uint32_t MIN_INTERVAL_MS = 5UL * 60UL * 1000UL;
constexpr uint32_t MAX_INTERVAL_MS = 1280UL * 60UL * 1000UL;
constexpr int64_t GROW_BELOW_US = 50000;    // < 50 ms drift: try a longer interval
constexpr int64_t SHRINK_ABOVE_US = 100000; // > 100 ms drift: shorten the interval
constexpr uint64_t MIN_ELAPSED_US = 60000000ULL;
constexpr uint32_t SLEW_PERIOD_MS = 10000;
constexpr double MAX_SKEW_PPM = 500.0;
constexpr double MAX_RESIDUAL_PPM = 2000.0;

volatile uint32_t s_interval_ms = MIN_INTERVAL_MS;
volatile int32_t s_last_drift_us = 0;
volatile uint32_t s_sync_count = 0;
volatile int32_t s_skew_mppm = 0;  // 1 mppm = 1e-9 relative correction

// Anchor snapshot is written from the SNTP callback and read by timesync_loop().
volatile uint32_t s_anchor_seq = 0;
uint64_t s_anchor_raw_us = 0;
uint64_t s_anchor_true_us = 0;
volatile bool s_anchor_valid = false;

uint64_t wall_now_us() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return (uint64_t)tv.tv_sec * 1000000ULL + (uint64_t)tv.tv_usec;
}

void anchor_set(uint64_t raw, uint64_t tru) {
  s_anchor_seq++;
  s_anchor_raw_us = raw;
  s_anchor_true_us = tru;
  s_anchor_valid = true;
  s_anchor_seq++;
}

bool anchor_get(uint64_t& raw, uint64_t& tru) {
  for (uint8_t tries = 0; tries < 4; tries++) {
    const uint32_t seq = s_anchor_seq;
    if ((seq & 1) || !s_anchor_valid) return false;
    const uint64_t r = s_anchor_raw_us;
    const uint64_t t = s_anchor_true_us;
    if (s_anchor_seq == seq) {
      raw = r;
      tru = t;
      return true;
    }
  }
  return false;
}

}  // namespace

uint32_t timesync_interval_ms() { return s_interval_ms; }
int32_t timesync_last_drift_us() { return s_last_drift_us; }
uint32_t timesync_sync_count() { return s_sync_count; }
int32_t timesync_skew_mppm() { return s_skew_mppm; }

// lwIP calls this right after a successful SNTP update to schedule the next one.
extern "C" uint32_t sntp_update_delay_MS_rfc_not_less_than_15000(void) {
  const uint64_t raw = micros64();
  const uint64_t now = wall_now_us();

  if (s_anchor_valid && raw >= s_anchor_raw_us) {
    const uint64_t elapsed = raw - s_anchor_raw_us;
    if (elapsed >= MIN_ELAPSED_US) {
      const int32_t skew_mppm = s_skew_mppm;
      const double skew = (double)skew_mppm * 1e-9;
      const int64_t predicted = (int64_t)s_anchor_true_us + (int64_t)elapsed +
                               (int64_t)llround((double)elapsed * skew);
      const int64_t drift = (int64_t)now - predicted;
      if (drift > INT32_MAX) {
        s_last_drift_us = INT32_MAX;
      } else if (drift < INT32_MIN) {
        s_last_drift_us = INT32_MIN;
      } else {
        s_last_drift_us = (int32_t)drift;
      }

      const double elapsed_s = (double)elapsed * 1e-6;
      const double residual_ppm = (double)drift / (double)elapsed * 1e6;
      if (fabs(residual_ppm) <= MAX_RESIDUAL_PPM) {
        double alpha = elapsed_s / (elapsed_s + 1800.0);
        if (alpha < 0.1) alpha = 0.1;
        if (alpha > 0.8) alpha = 0.8;
        double skew_ppm = (double)skew_mppm * 1e-3 + alpha * residual_ppm;
        if (skew_ppm > MAX_SKEW_PPM) skew_ppm = MAX_SKEW_PPM;
        if (skew_ppm < -MAX_SKEW_PPM) skew_ppm = -MAX_SKEW_PPM;
        s_skew_mppm = (int32_t)llround(skew_ppm * 1000.0);
      }

      const uint64_t abs_drift = drift < 0 ? (uint64_t)(-drift) : (uint64_t)drift;
      uint32_t next = s_interval_ms;
      if (abs_drift > (uint64_t)SHRINK_ABOVE_US) {
        next /= 2;
        if (next < MIN_INTERVAL_MS) next = MIN_INTERVAL_MS;
      } else if (abs_drift < (uint64_t)GROW_BELOW_US) {
        if (next <= MAX_INTERVAL_MS / 2) {
          next *= 2;
        } else {
          next = MAX_INTERVAL_MS;
        }
      }
      s_interval_ms = next;
    }
    s_sync_count++;
  } else {
    s_interval_ms = MIN_INTERVAL_MS;
    s_last_drift_us = 0;
    s_sync_count = 1;
  }

  anchor_set(raw, now);
  return s_interval_ms;
}

void timesync_loop() {
  static uint32_t last_slew_ms = 0;
  const int32_t skew_mppm = s_skew_mppm;
  if (!skew_mppm) return;
  const uint32_t now_ms = millis();
  if (now_ms - last_slew_ms < SLEW_PERIOD_MS) return;
  last_slew_ms = now_ms;

  uint64_t anchor_raw = 0, anchor_true = 0;
  if (!anchor_get(anchor_raw, anchor_true)) return;
  const uint64_t raw = micros64();
  if (raw <= anchor_raw) return;
  const uint64_t elapsed = raw - anchor_raw;
  if (elapsed < 1000000ULL) return;

  const int64_t corr_us = (int64_t)llround((double)elapsed * ((double)skew_mppm * 1e-9));
  const int64_t target_us = (int64_t)anchor_true + (int64_t)elapsed + corr_us;
  if (target_us < 0) return;
  struct timeval tv;
  tv.tv_sec = (time_t)(target_us / 1000000LL);
  tv.tv_usec = (suseconds_t)(target_us % 1000000LL);
  settimeofday(&tv, nullptr);
}
