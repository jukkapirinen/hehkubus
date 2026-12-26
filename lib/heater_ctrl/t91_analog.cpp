#include "t91_analog.h"

namespace t91 {

AnalogTriggerLogic::AnalogTriggerLogic(TriggerMode mode, uint32_t pulseMs)
    : _mode(mode), _pulseMs(pulseMs > 0 ? pulseMs : 500) {}

void AnalogTriggerLogic::setMode(TriggerMode mode) {
    _mode = mode;
    if (!_sessionActive) {
        _outputHigh = false;
        _pulseActive = false;
    }
}

void AnalogTriggerLogic::startHeating(uint32_t nowMs, bool statusActive) {
    _sessionActive = true;
    _sawStatusActive = statusActive;

    if (_mode == TriggerMode::Hold) {
        _pulseActive = false;
        _outputHigh = true;
    } else {
        // Pulse mode: only toggle if the heater isn't already confirmed running via Pin 3
        if (!statusActive) {
            _pulseActive = true;
            _pulseStartMs = nowMs;
            _outputHigh = true;
        } else {
            _pulseActive = false;
            _outputHigh = false;
        }
    }
}

void AnalogTriggerLogic::stopHeating(uint32_t nowMs, bool statusActive) {
    const bool wasActive = _sessionActive;
    const bool hadStatus = _sawStatusActive;
    _sessionActive = false;
    _sawStatusActive = false;

    if (_mode == TriggerMode::Hold) {
        _pulseActive = false;
        _outputHigh = false;
    } else {
        // Pulse mode: send stop toggle pulse only if heater is still running (or Pin 3 wasn't wired)
        if (statusActive || (wasActive && !hadStatus)) {
            _pulseActive = true;
            _pulseStartMs = nowMs;
            _outputHigh = true;
        } else {
            _pulseActive = false;
            _outputHigh = false;
        }
    }
}

void AnalogTriggerLogic::tick(uint32_t nowMs, bool statusActive) {
    if (_sessionActive && statusActive) {
        _sawStatusActive = true;
    }
    if (_pulseActive && (nowMs - _pulseStartMs) >= _pulseMs) {
        _pulseActive = false;
        _outputHigh = false;
    }
}

uint8_t AnalogTriggerLogic::syntheticOpState(bool statusActive) const {
    if (statusActive) {
        return 0x06;  // Combustion (running)
    }
    if (_sessionActive && !_sawStatusActive) {
        // Pin 3 not wired (or heater still starting up) -> stay active until timer expires
        return 0x06;
    }
    return 0x04;  // Off
}

}  // namespace t91
