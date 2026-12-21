#pragma once

#include <Arduino.h>

#include "config_store.h"

namespace ota_updater {

// Call once after clean boot to confirm this OTA slot is healthy (cancels auto-rollback).
void markBootValid();

// Return the target board slug ("esp32-c3" or "esp32-s2-mini") for OTA manifest lookup.
const char* targetBoardName();

// Check GitLab OTA manifest over Home Wi-Fi and flash update if available (or force=true).
// Reboots automatically on successful flash; returns false if up-to-date or failed.
bool checkAndApplyOverWifi(const RuntimeConfig& cfg,
                           const char* channelOverride = nullptr,
                           bool force = false);

}  // namespace ota_updater
