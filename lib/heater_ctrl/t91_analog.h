#pragma once

#include <stdint.h>

namespace t91 {

enum class TriggerMode : uint8_t {
    Hold = 0,   // Hold +12V on T91 Pin 4 continuously while heating; drop to 0V on stop/timeout
    Pulse = 1,  // Send a short +12V toggle pulse (e.g. 500ms) on T91 Pin 4 to start or stop
};

// Pure-C++ state machine for Telestart T91 / T100HTM analog Pin 4 trigger + Pin 3 status feedback.
// Designed to be fail-safe OFF (output defaults LOW, pulse auto-clears after pulseMs).
class AnalogTriggerLogic {
public:
    explicit AnalogTriggerLogic(TriggerMode mode = TriggerMode::Hold, uint32_t pulseMs = 500);

    void setMode(TriggerMode mode);
    TriggerMode mode() const { return _mode; }

    // Command heater ON / OFF.
    // statusActive = current reading from T91 Pin 3 status opto (true when +12V present).
    void startHeating(uint32_t nowMs, bool statusActive);
    void stopHeating(uint32_t nowMs, bool statusActive);

    // Periodic tick: clears expired pulse in Pulse mode and tracks whether Pin 3 status
    // has been observed active during the current heating session.
    void tick(uint32_t nowMs, bool statusActive);

    // Desired state of PIN_T91_OUT (HIGH = opto ON = +12V MOSFET ON).
    bool outputHigh() const { return _outputHigh; }

    // True if the controller believes a heating session is active.
    bool isSessionActive() const { return _sessionActive; }

    // True once Pin 3 status opto was observed active during the current session.
    bool sawStatusActive() const { return _sawStatusActive; }

    // Synthesize a W-Bus-compatible operating state byte for HeaterController:
    // - Returns 0x06 (Combustion / running) when statusActive is true, OR when in an active
    //   session and Pin 3 has never been seen active (supports Pin-4-only wiring without Pin 3).
    // - Returns 0x04 (Off) when idle, or when Pin 3 WAS active and later dropped (external fob/dash stop).
    uint8_t syntheticOpState(bool statusActive) const;

private:
    TriggerMode _mode;
    uint32_t _pulseMs;
    bool _sessionActive = false;
    bool _outputHigh = false;
    bool _pulseActive = false;
    uint32_t _pulseStartMs = 0;
    bool _sawStatusActive = false;
};

}  // namespace t91
