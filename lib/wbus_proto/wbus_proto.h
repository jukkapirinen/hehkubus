#pragma once

#include <stddef.h>
#include <stdint.h>

namespace wbus {

// W-Bus addresses (upper nibble = source, lower nibble = destination)
constexpr uint8_t ADDR_TO_HEATER = 0xF4;            // Tester/Clock (0xF) -> Heater (0x4)
constexpr uint8_t ADDR_FROM_HEATER = 0x4F;          // Heater (0x4) -> Tester/Clock (0xF)
constexpr uint8_t ADDR_TELESTART_TO_HEATER = 0x24;  // Telestart T91/T91R (0x2) -> Heater (0x4)
constexpr uint8_t ADDR_TIMER_TO_HEATER = 0x34;      // 1533 Timer (0x3) -> Heater (0x4)

constexpr uint8_t replyAddressFor(uint8_t txAddr) {
    return static_cast<uint8_t>(((txAddr & 0x0F) << 4) | ((txAddr >> 4) & 0x0F));
}

// W-Bus commands
constexpr uint8_t CMD_STOP = 0x10;
constexpr uint8_t CMD_TELESTART_ON = 0x20;          // VW Telestart T91R remote start
constexpr uint8_t CMD_PARKING_HEAT = 0x21;          // Standard Parking Heat
constexpr uint8_t CMD_KEEPALIVE = 0x44;
constexpr uint8_t CMD_READ_SENSOR = 0x50;
constexpr uint8_t CMD_READ_ERRORS = 0x56;
constexpr uint8_t ERROR_SUBCMD_LIST = 0x01;

// Common 0x50 sensor indices for Thermo Top V
constexpr uint8_t SENSOR_BASIC = 0x05;       // Temp, voltage, flame, power
constexpr uint8_t SENSOR_OP_STATE = 0x07;    // Operating state

constexpr size_t MAX_FRAME_LEN = 64;

struct Frame {
    uint8_t header = 0;
    uint8_t command = 0;
    uint8_t payload[MAX_FRAME_LEN] = {0};
    size_t payloadLen = 0;
    uint8_t checksum = 0;
    bool valid = false;
};

struct BasicSensors {
    bool valid = false;
    int16_t coolantTempC = 0;    // raw byte - 50
    uint16_t voltageMv = 0;      // big-endian mV
    uint8_t flameDetected = 0;   // 0 = off, 1 = on
    uint16_t heatingPowerW = 0;  // raw * 10 (or W depending on FW)
};

struct ErrorSummary {
    static constexpr uint8_t MAX_ERRORS = 8;
    bool valid = false;
    uint8_t count = 0;
    uint8_t latestCode = 0;      // 0 = no fault
    uint8_t codes[MAX_ERRORS] = {0};
    uint8_t codesLen = 0;
};

// Compute XOR checksum over data[0..len-1]
uint8_t computeChecksum(const uint8_t* data, size_t len);

// Build a W-Bus frame into outBuf. Returns total frame length, or 0 on error.
size_t buildFrame(uint8_t header,
                  uint8_t command,
                  const uint8_t* payload,
                  size_t payloadLen,
                  uint8_t* outBuf,
                  size_t outBufCap);

// Convenience builders for common commands
size_t buildStartParkingHeat(uint8_t durationMinutes, uint8_t* outBuf, size_t outBufCap, uint8_t header = ADDR_TO_HEATER);
size_t buildTelestartStart(uint8_t durationMinutes, uint8_t* outBuf, size_t outBufCap);
size_t buildKeepAlive(uint8_t activeCommand, uint8_t* outBuf, size_t outBufCap, uint8_t header = ADDR_TO_HEATER);
size_t buildStop(uint8_t* outBuf, size_t outBufCap, uint8_t header = ADDR_TO_HEATER);
size_t buildReadSensor(uint8_t sensorIndex, uint8_t* outBuf, size_t outBufCap);
size_t buildReadErrors(uint8_t* outBuf, size_t outBufCap);

// Strip leading TX echo from raw RX buffer (single-wire half-duplex bus).
// Sets echoMatched = true if rxBuf starts with the exact txBuf bytes.
// Returns pointer offset into rxBuf where the heater's reply starts.
size_t stripTxEcho(const uint8_t* txBuf,
                   size_t txLen,
                   const uint8_t* rxBuf,
                   size_t rxLen,
                   bool* echoMatched);

// Parse a W-Bus frame from buf[0..len-1].
// Scans for a valid frame starting with expectedHeader (e.g. ADDR_FROM_HEATER).
Frame parseFrame(const uint8_t* buf, size_t len, uint8_t expectedHeader = ADDR_FROM_HEATER);

// Decode sensor 0x05 response payload (after command ACK 0xD0 and index 0x05).
BasicSensors decodeBasicSensors(const Frame& frame);

// Decode 0x56 0x01 error list response payload (ACK 0xD6, subcmd 0x01, count, [code, flags]...).
ErrorSummary decodeErrorSummary(const Frame& frame);

// Human-readable name for common W-Bus operating state byte (sensor 0x07).
const char* operatingStateName(uint8_t state);

// Pure C++ virtual Thermo Top V responder for bench testing (no hardware needed).
class MockHeater {
public:
    void reset();

    // Given a TX request frame (0xF4 ...), builds a realistic 0x4F reply frame
    // into outBuf. Returns reply length, or 0 if the request is invalid/unsupported.
    size_t handleRequest(const uint8_t* reqBuf, size_t reqLen, uint8_t* outBuf, size_t outBufCap);

private:
    bool _running = false;
    uint8_t _tick = 0;
    int16_t _coolantTempC = 18;
    uint16_t _voltageMv = 12600;
};

}  // namespace wbus
