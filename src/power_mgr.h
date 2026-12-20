#pragma once

#include <stdint.h>

namespace power {

// Human-readable wake reason ("boot" | "timer" | "gpio")
const char* wakeReasonName();

// Enter ESP32-C3 deep sleep for sleepSec (clamped to [60, config::MAX_SLEEP_SEC]).
// If wakeGpio is an ESP32-C3 RTC-capable GPIO (0..5), enables LOW-level wake so
// incoming BK-808 TXD serial activity (RING/+CMT) wakes the MCU immediately.
void enterDeepSleep(uint32_t sleepSec, int wakeGpio);

}  // namespace power
