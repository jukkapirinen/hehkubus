#pragma once

#include <stddef.h>
#include <stdint.h>

namespace ha {

enum class Command : uint8_t {
    None = 0,
    Start,
    Stop,
    Ota,
};

struct Telemetry {
    static constexpr uint8_t MAX_ERR_CODES = 8;
    uint16_t batteryMv = 0;
    int16_t coolantTempC = 0;
    bool hasCoolant = false;
    bool flame = false;
    bool heatingActive = false;
    uint8_t opState = 0;
    bool hasErrors = false;
    uint8_t errCode = 0;
    uint8_t errCount = 0;
    uint8_t errCodes[MAX_ERR_CODES] = {0};
    uint8_t errCodesLen = 0;
    int8_t rssi = 0;
    const char* netType = "none";      // "wifi" | "gprs" | "none"
    const char* wakeReason = "boot";   // "boot" | "timer" | "call" | "sms" | "manual"
    const char* fwVersion = "";        // e.g. "main-a1b2c3d" or "test-986f733"
};

struct Reply {
    bool valid = false;
    Command cmd = Command::None;
    uint8_t durationMin = 30;
    uint32_t sleepSec = 3600;
    char otaChannel[16] = {0};
};

// Serialize telemetry to compact JSON into outBuf. Returns bytes written (excluding NUL).
size_t buildTelemetryJson(const Telemetry& t, char* outBuf, size_t outBufCap);

// Serialize telemetry as a Home Assistant /api/states/sensor.hehkubus payload:
//   {"state":"heating"|"idle","attributes":{...}}
size_t buildHaStateJson(const Telemetry& t, char* outBuf, size_t outBufCap);

// Parse Home Assistant JSON response:
//   {"cmd": "start", "duration": 30, "sleep_sec": 3600}
// Clamps duration to [5, 60] min and sleep_sec to [60, 7200] sec (cold-weather RTC drift guard).
Reply parseReplyJson(const char* json, uint8_t defaultDurationMin = 30, uint32_t defaultSleepSec = 3600);

// Returns true if W-Bus operating state (0x50 0x07) indicates the heater is off,
// cooling down, or locked out (so the ESP32 should stop sending 0x44 keep-alives).
bool isHeaterStoppedOrFault(uint8_t opState);

}  // namespace ha
