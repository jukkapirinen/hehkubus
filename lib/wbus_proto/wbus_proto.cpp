#include "wbus_proto.h"

#include <string.h>

namespace wbus {

uint8_t computeChecksum(const uint8_t* data, size_t len) {
    uint8_t x = 0;
    for (size_t i = 0; i < len; ++i) {
        x ^= data[i];
    }
    return x;
}

size_t buildFrame(uint8_t header,
                  uint8_t command,
                  const uint8_t* payload,
                  size_t payloadLen,
                  uint8_t* outBuf,
                  size_t outBufCap) {
    // Total bytes: header(1) + length(1) + command(1) + payload(payloadLen) + checksum(1)
    const size_t totalLen = 4 + payloadLen;
    if (outBuf == nullptr || totalLen > outBufCap || totalLen > MAX_FRAME_LEN) {
        return 0;
    }
    if (payloadLen > 0 && payload == nullptr) {
        return 0;
    }

    outBuf[0] = header;
    outBuf[1] = static_cast<uint8_t>(payloadLen + 2);  // cmd + payload + checksum
    outBuf[2] = command;
    if (payloadLen > 0) {
        memcpy(&outBuf[3], payload, payloadLen);
    }
    outBuf[totalLen - 1] = computeChecksum(outBuf, totalLen - 1);
    return totalLen;
}

size_t buildStartParkingHeat(uint8_t durationMinutes, uint8_t* outBuf, size_t outBufCap, uint8_t header) {
    return buildFrame(header, CMD_PARKING_HEAT, &durationMinutes, 1, outBuf, outBufCap);
}

size_t buildTelestartStart(uint8_t durationMinutes, uint8_t* outBuf, size_t outBufCap) {
    return buildFrame(ADDR_TELESTART_TO_HEATER, CMD_TELESTART_ON, &durationMinutes, 1, outBuf, outBufCap);
}

size_t buildKeepAlive(uint8_t activeCommand, uint8_t* outBuf, size_t outBufCap, uint8_t header) {
    const uint8_t payload[2] = {activeCommand, 0x00};
    return buildFrame(header, CMD_KEEPALIVE, payload, sizeof(payload), outBuf, outBufCap);
}

size_t buildStop(uint8_t* outBuf, size_t outBufCap, uint8_t header) {
    return buildFrame(header, CMD_STOP, nullptr, 0, outBuf, outBufCap);
}

size_t buildReadSensor(uint8_t sensorIndex, uint8_t* outBuf, size_t outBufCap) {
    return buildFrame(ADDR_TO_HEATER, CMD_READ_SENSOR, &sensorIndex, 1, outBuf, outBufCap);
}

size_t buildReadErrors(uint8_t* outBuf, size_t outBufCap) {
    const uint8_t sub = ERROR_SUBCMD_LIST;
    return buildFrame(ADDR_TO_HEATER, CMD_READ_ERRORS, &sub, 1, outBuf, outBufCap);
}

size_t stripTxEcho(const uint8_t* txBuf,
                   size_t txLen,
                   const uint8_t* rxBuf,
                   size_t rxLen,
                   bool* echoMatched) {
    if (echoMatched != nullptr) {
        *echoMatched = false;
    }
    if (txBuf == nullptr || rxBuf == nullptr || txLen == 0 || rxLen < txLen) {
        return 0;
    }
    if (memcmp(txBuf, rxBuf, txLen) == 0) {
        if (echoMatched != nullptr) {
            *echoMatched = true;
        }
        return txLen;
    }
    return 0;
}

Frame parseFrame(const uint8_t* buf, size_t len, uint8_t expectedHeader) {
    Frame result;
    if (buf == nullptr || len < 4) {
        return result;
    }

    for (size_t i = 0; i + 4 <= len; ++i) {
        if (buf[i] != expectedHeader) {
            continue;
        }
        const uint8_t fieldLen = buf[i + 1];
        if (fieldLen < 2) {
            continue;
        }
        const size_t totalLen = static_cast<size_t>(fieldLen) + 2;
        if (totalLen > MAX_FRAME_LEN || i + totalLen > len) {
            continue;
        }

        const uint8_t expectedCs = computeChecksum(&buf[i], totalLen - 1);
        const uint8_t actualCs = buf[i + totalLen - 1];
        if (expectedCs != actualCs) {
            continue;
        }

        result.header = buf[i];
        result.command = buf[i + 2];
        result.payloadLen = fieldLen - 2;
        if (result.payloadLen > 0) {
            memcpy(result.payload, &buf[i + 3], result.payloadLen);
        }
        result.checksum = actualCs;
        result.valid = true;
        return result;
    }

    return result;
}

BasicSensors decodeBasicSensors(const Frame& frame) {
    BasicSensors s;
    // Expected: ACK command 0xD0 (0x50 | 0x80), payload[0] == 0x05,
    // payload[1] = temp (+50 offset), payload[2..3] = voltage mV (BE),
    // payload[4] = flame detector, payload[5..6] = heating power (optional)
    if (!frame.valid || frame.command != (CMD_READ_SENSOR | 0x80)) {
        return s;
    }
    if (frame.payloadLen < 5 || frame.payload[0] != SENSOR_BASIC) {
        return s;
    }

    s.coolantTempC = static_cast<int16_t>(frame.payload[1]) - 50;
    s.voltageMv = (static_cast<uint16_t>(frame.payload[2]) << 8) | frame.payload[3];
    s.flameDetected = frame.payload[4];
    if (frame.payloadLen >= 7) {
        s.heatingPowerW = (static_cast<uint16_t>(frame.payload[5]) << 8) | frame.payload[6];
    }
    s.valid = true;
    return s;
}

ErrorSummary decodeErrorSummary(const Frame& frame) {
    ErrorSummary e;
    // Expected: ACK command 0xD6 (0x56 | 0x80), payload[0] == 0x01, payload[1] == count,
    // followed by (code, flags) pairs when count > 0.
    if (!frame.valid || frame.command != (CMD_READ_ERRORS | 0x80)) {
        return e;
    }
    if (frame.payloadLen < 2 || frame.payload[0] != ERROR_SUBCMD_LIST) {
        return e;
    }
    e.count = frame.payload[1];
    const uint8_t pairsAvail = (frame.payloadLen > 2)
                                   ? static_cast<uint8_t>((frame.payloadLen - 2) / 2)
                                   : 0;
    // Also handle single trailing code byte if the frame omitted the last flags byte.
    uint8_t parsed = 0;
    for (uint8_t i = 0; i < e.count && parsed < ErrorSummary::MAX_ERRORS; ++i) {
        const size_t idx = 2 + static_cast<size_t>(i) * 2;
        if (idx >= frame.payloadLen) {
            break;
        }
        e.codes[parsed++] = frame.payload[idx];
    }
    (void)pairsAvail;
    e.codesLen = parsed;
    e.latestCode = (e.codesLen > 0) ? e.codes[0] : 0;
    e.valid = true;
    return e;
}

const char* operatingStateName(uint8_t state) {
    switch (state) {
        case 0x00: return "Burn out";
        case 0x01: return "Deactivation";
        case 0x02: return "Burn out ADR";
        case 0x03: return "Burn out ramp";
        case 0x04: return "Off";
        case 0x05: return "Combustion (part load)";
        case 0x06: return "Combustion (full load)";
        case 0x07: return "Fuel supply";
        case 0x08: return "Combustion air fan start";
        case 0x09: return "Fuel supply interruption";
        case 0x0A: return "Diagnostic state";
        case 0x0B: return "Fuel pump interruption";
        case 0x0C: return "EMF measurement";
        case 0x0D: return "Debounce";
        case 0x0E: return "Deactivation";
        case 0x0F: return "Flame detector interrogation";
        case 0x10: return "Flame detector cooling";
        case 0x11: return "Flame detector measuring";
        case 0x12: return "Flame detector measuring (ZUE)";
        case 0x13: return "Fan start-up";
        case 0x14: return "Glow plug ramp";
        case 0x15: return "Heater interlock";
        case 0x1A: return "Cooling";
        case 0x1C: return "Ventilation";
        case 0x1F: return "Controlled operation";
        case 0x20: return "Control idle period";
        case 0x21: return "Soft start";
        case 0x22: return "Safety time";
        case 0x23: return "Purge";
        case 0x24: return "Start";
        case 0x25: return "Stabilization";
        case 0x26: return "Start ramp";
        case 0x28: return "Interlock";
        case 0x2E: return "Glowing";
        case 0x34: return "Ignition";
        case 0x45: return "Heater off after-run";
        case 0x47: return "After-run due to failure";
        case 0x54: return "Heater interlock permanent";
        case 0x5F: return "Combustion process";
        default:   return "Unknown";
    }
}

void MockHeater::reset() {
    _running = false;
    _tick = 0;
    _coolantTempC = 18;
    _voltageMv = 12600;
}

size_t MockHeater::handleRequest(const uint8_t* reqBuf,
                                 size_t reqLen,
                                 uint8_t* outBuf,
                                 size_t outBufCap) {
    if (reqBuf == nullptr || reqLen < 4) {
        return 0;
    }
    const uint8_t hdr = reqBuf[0];
    if (hdr != ADDR_TO_HEATER && hdr != ADDR_TELESTART_TO_HEATER && hdr != ADDR_TIMER_TO_HEATER) {
        return 0;
    }
    const Frame req = parseFrame(reqBuf, reqLen, hdr);
    if (!req.valid) {
        return 0;
    }

    const uint8_t replyHdr = replyAddressFor(hdr);
    const uint8_t ackCmd = static_cast<uint8_t>(req.command | 0x80);

    switch (req.command) {
        case CMD_TELESTART_ON:
        case CMD_PARKING_HEAT: {
            _running = true;
            _tick = 1;
            const uint8_t minutes = (req.payloadLen >= 1) ? req.payload[0] : 30;
            return buildFrame(replyHdr, ackCmd, &minutes, 1, outBuf, outBufCap);
        }

        case CMD_KEEPALIVE: {
            if (_running) {
                if (_tick < 255) {
                    ++_tick;
                }
                if (_coolantTempC < 75) {
                    _coolantTempC += 4;
                }
            }
            const uint8_t payload[2] = {
                (req.payloadLen >= 1) ? req.payload[0] : CMD_PARKING_HEAT,
                0x00,
            };
            return buildFrame(replyHdr, ackCmd, payload, sizeof(payload), outBuf, outBufCap);
        }

        case CMD_STOP: {
            _running = false;
            _tick = 0;
            return buildFrame(replyHdr, ackCmd, nullptr, 0, outBuf, outBufCap);
        }

        case CMD_READ_ERRORS: {
            const uint8_t payload[2] = {ERROR_SUBCMD_LIST, 0x00};
            return buildFrame(replyHdr, ackCmd, payload, sizeof(payload), outBuf, outBufCap);
        }

        case CMD_READ_SENSOR: {
            if (req.payloadLen < 1) {
                return 0;
            }
            const uint8_t idx = req.payload[0];
            if (idx == SENSOR_BASIC) {
                const uint8_t tempByte = static_cast<uint8_t>(_coolantTempC + 50);
                const uint8_t flame = (_running && _tick >= 2) ? 1 : 0;
                const uint16_t powerW = flame ? 5000 : (_running ? 150 : 0);
                const uint8_t payload[7] = {
                    SENSOR_BASIC,
                    tempByte,
                    static_cast<uint8_t>(_voltageMv >> 8),
                    static_cast<uint8_t>(_voltageMv & 0xFF),
                    flame,
                    static_cast<uint8_t>(powerW >> 8),
                    static_cast<uint8_t>(powerW & 0xFF),
                };
                return buildFrame(ADDR_FROM_HEATER, ackCmd, payload, sizeof(payload), outBuf, outBufCap);
            }
            if (idx == SENSOR_OP_STATE) {
                uint8_t opState = 0x04;  // Off
                if (_running) {
                    if (_tick <= 1) {
                        opState = 0x0D;  // Pre-glow
                    } else if (_tick == 2) {
                        opState = 0x0E;  // Ignition
                    } else {
                        opState = 0x10;  // Full load
                    }
                }
                const uint8_t payload[2] = {SENSOR_OP_STATE, opState};
                return buildFrame(ADDR_FROM_HEATER, ackCmd, payload, sizeof(payload), outBuf, outBufCap);
            }
            return 0;
        }

        default:
            return 0;
    }
}

}  // namespace wbus
