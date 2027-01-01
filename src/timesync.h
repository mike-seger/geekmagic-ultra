#pragma once
#include <stdint.h>

uint32_t timesync_interval_ms();
int32_t timesync_last_drift_us();
uint32_t timesync_sync_count();
int32_t timesync_skew_mppm();
void timesync_loop();
