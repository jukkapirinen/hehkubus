#pragma once

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>

#include "wbus_proto.h"

class WBusTransport {
public:
    WBusTransport(HardwareSerial& serial, int txPin, int rxPin, int slpPin);

    void begin();

    // Drive LINTTL3 SLP HIGH (active) or LOW (sleep)
    void setTransceiverActive(bool active);
    bool isTransceiverActive() const { return _active; }

    // Bench-test virtual Webasto simulator (defaults to false for real car use)
    void setSimulationMode(bool enabled);
    bool isSimulationMode() const { return _simEnabled; }

    // Control mode: true = VW Telestart (0x24/0x21, coding 0031012), false = Diagnostic (0xF4/0x21)
    void setTelestartMode(bool enabled) { _telestartMode = enabled; }
    bool isTelestartMode() const { return _telestartMode; }

    // Send 25ms LOW / 25ms HIGH break pulse to wake the Webasto W-Bus ECU
    void sendWakeBreak();

    // Transmit a pre-built W-Bus frame, strip TX echo, and parse any heater reply.
    // Returns true if a valid heater reply frame was received.
    bool exchange(const uint8_t* txBuf,
                  size_t txLen,
                  wbus::Frame& outReply,
                  bool* outEchoSeen = nullptr,
                  uint32_t timeoutMs = 350);

    // High-level helpers
    bool startParkingHeat(uint8_t durationMinutes, wbus::Frame& outReply, bool* outEchoSeen = nullptr);
    bool sendKeepAlive(wbus::Frame& outReply, bool* outEchoSeen = nullptr);
    bool stopHeater(wbus::Frame& outReply, bool* outEchoSeen = nullptr);
    bool readSensor(uint8_t sensorIndex, wbus::Frame& outReply, bool* outEchoSeen = nullptr);
    bool readErrors(wbus::Frame& outReply, bool* outEchoSeen = nullptr);

private:
    void flushRx();
    static void printHex(const char* label, const uint8_t* buf, size_t len);

    HardwareSerial& _serial;
    int _txPin;
    int _rxPin;
    int _slpPin;
    bool _active = false;
    bool _simEnabled = false;
    bool _telestartMode = false;
    wbus::MockHeater _mockHeater;
};
