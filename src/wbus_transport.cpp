#include "wbus_transport.h"

#include <driver/gpio.h>

#include "config.h"

WBusTransport::WBusTransport(HardwareSerial& serial, int txPin, int rxPin, int slpPin)
    : _serial(serial), _txPin(txPin), _rxPin(rxPin), _slpPin(slpPin) {}

void WBusTransport::begin() {
    pinMode(_slpPin, OUTPUT);
    setTransceiverActive(false);
    _serial.begin(config::WBUS_BAUD, SERIAL_8E1, _rxPin, _txPin);
}

void WBusTransport::setTransceiverActive(bool active) {
    _active = active;
    if (_slpPin >= 0) {
        const gpio_num_t gpio = static_cast<gpio_num_t>(_slpPin);
        gpio_hold_dis(gpio);
        pinMode(_slpPin, OUTPUT);
        digitalWrite(_slpPin, active ? HIGH : LOW);
        if (!active) {
            // Keep LINTTL3 SLP actively pulled LOW during ESP32 deep sleep
            gpio_hold_en(gpio);
        }
    }
    if (active) {
        delay(config::WBUS_SLP_WAKE_MS);
    }
}

void WBusTransport::setSimulationMode(bool enabled) {
    _simEnabled = enabled;
    if (enabled) {
        _mockHeater.reset();
    }
}

void WBusTransport::flushRx() {
    while (_serial.available() > 0) {
        _serial.read();
    }
}

void WBusTransport::sendWakeBreak() {
    if (!_active) {
        setTransceiverActive(true);
    }
    Serial.println("[WBUS] Sending 25ms wake-up break pulse...");
    _serial.end();
    pinMode(_txPin, OUTPUT);
    digitalWrite(_txPin, LOW);
    delay(config::WBUS_BREAK_LOW_MS);
    digitalWrite(_txPin, HIGH);
    delay(config::WBUS_BREAK_HIGH_MS);
    _serial.begin(config::WBUS_BAUD, SERIAL_8E1, _rxPin, _txPin);
    flushRx();
}

void WBusTransport::printHex(const char* label, const uint8_t* buf, size_t len) {
    Serial.print(label);
    for (size_t i = 0; i < len; ++i) {
        if (buf[i] < 0x10) {
            Serial.print('0');
        }
        Serial.print(buf[i], HEX);
        if (i + 1 < len) {
            Serial.print(' ');
        }
    }
    Serial.println();
}

bool WBusTransport::exchange(const uint8_t* txBuf,
                             size_t txLen,
                             wbus::Frame& outReply,
                             bool* outEchoSeen,
                             uint32_t timeoutMs) {
    outReply = wbus::Frame{};
    if (outEchoSeen != nullptr) {
        *outEchoSeen = false;
    }

    if (!_active) {
        setTransceiverActive(true);
    }

    flushRx();
    printHex("[WBUS] TX -> ", txBuf, txLen);

    _serial.write(txBuf, txLen);
    _serial.flush();

    uint8_t rxBuf[128];
    size_t rxLen = 0;
    const uint32_t startMs = millis();
    uint32_t lastByteMs = startMs;

    while ((millis() - startMs) < timeoutMs && rxLen < sizeof(rxBuf)) {
        while (_serial.available() > 0 && rxLen < sizeof(rxBuf)) {
            rxBuf[rxLen++] = static_cast<uint8_t>(_serial.read());
            lastByteMs = millis();
        }
        // If we already received more than the echo and the bus has been quiet for 60ms, done.
        if (rxLen > txLen && (millis() - lastByteMs) > 60) {
            break;
        }
        delay(2);
    }

    if (rxLen == 0) {
        Serial.println("[WBUS] RX <- (none — check 12V on LINTTL3 VIN and TX/RX wiring)");
    } else {
        printHex("[WBUS] RX <- ", rxBuf, rxLen);

        bool echoMatched = false;
        const size_t offset = wbus::stripTxEcho(txBuf, txLen, rxBuf, rxLen, &echoMatched);
        if (outEchoSeen != nullptr) {
            *outEchoSeen = echoMatched;
        }

        if (echoMatched) {
            Serial.println("[WBUS] TX echo verified (LINTTL3 active)");
        }

        if (offset < rxLen) {
            const uint8_t expectedReply =
                (txLen > 0) ? wbus::replyAddressFor(txBuf[0]) : wbus::ADDR_FROM_HEATER;
            outReply = wbus::parseFrame(&rxBuf[offset], rxLen - offset, expectedReply);
            if (outReply.valid) {
                Serial.printf("[WBUS] Reply OK: cmd=0x%02X payloadLen=%u\n",
                              outReply.command,
                              static_cast<unsigned>(outReply.payloadLen));
                return true;
            }
            Serial.println("[WBUS] Invalid/unparsed reply frame");
        } else {
            Serial.println("[WBUS] No heater reply after echo (heater asleep or Pin 2 disconnected)");
        }
    }

    if (_simEnabled) {
        uint8_t simBuf[wbus::MAX_FRAME_LEN];
        const size_t simLen = _mockHeater.handleRequest(txBuf, txLen, simBuf, sizeof(simBuf));
        if (simLen > 0) {
            printHex("[WBUS] SIM <- ", simBuf, simLen);
            const uint8_t expectedReply =
                (txLen > 0) ? wbus::replyAddressFor(txBuf[0]) : wbus::ADDR_FROM_HEATER;
            outReply = wbus::parseFrame(simBuf, simLen, expectedReply);
            if (outReply.valid) {
                Serial.printf("[WBUS] Simulated Reply OK: cmd=0x%02X payloadLen=%u\n",
                              outReply.command,
                              static_cast<unsigned>(outReply.payloadLen));
                return true;
            }
        }
    }

    return false;
}

bool WBusTransport::startParkingHeat(uint8_t durationMinutes,
                                     wbus::Frame& outReply,
                                     bool* outEchoSeen) {
    uint8_t tx[wbus::MAX_FRAME_LEN];
    const struct {
        uint8_t addr;
        uint8_t cmd;
        const char* label;
    } attempts[] = {
        {wbus::ADDR_TELESTART_TO_HEATER, wbus::CMD_PARKING_HEAT, "Telestart 0x24/0x21"},
        {wbus::ADDR_TELESTART_TO_HEATER, wbus::CMD_TELESTART_ON, "Telestart 0x24/0x20"},
    };

    for (const auto& a : attempts) {
        const size_t len = wbus::buildFrame(a.addr, a.cmd, &durationMinutes, 1, tx, sizeof(tx));
        if (exchange(tx, len, outReply, outEchoSeen, config::WBUS_RX_TIMEOUT_MS) &&
            outReply.command == static_cast<uint8_t>(a.cmd | 0x80)) {
            wbus::Frame kaReply;
            const size_t kaLen = wbus::buildKeepAlive(a.cmd, tx, sizeof(tx), a.addr);
            if (exchange(tx, kaLen, kaReply, nullptr, config::WBUS_RX_TIMEOUT_MS) &&
                kaReply.command == (wbus::CMD_KEEPALIVE | 0x80) &&
                (kaReply.payloadLen == 0 || kaReply.payload[0] == 0x00)) {
                _activeAddr = a.addr;
                _activeCmd = a.cmd;
                Serial.printf("[WBUS] %s ACTIVE!\n", a.label);
                return true;
            }
            Serial.printf("[WBUS] %s keep-alive rejected -> trying next...\n", a.label);
        }
    }

    _activeAddr = wbus::ADDR_TO_HEATER;
    _activeCmd = wbus::CMD_PARKING_HEAT;
    Serial.println("[WBUS] Falling back to diagnostic 0xF4/0x21");
    const size_t len = wbus::buildStartParkingHeat(durationMinutes, tx, sizeof(tx), _activeAddr);
    return exchange(tx, len, outReply, outEchoSeen, config::WBUS_RX_TIMEOUT_MS);
}

bool WBusTransport::sendKeepAlive(wbus::Frame& outReply, bool* outEchoSeen) {
    uint8_t tx[wbus::MAX_FRAME_LEN];
    const size_t len = wbus::buildKeepAlive(_activeCmd, tx, sizeof(tx), _activeAddr);
    return exchange(tx, len, outReply, outEchoSeen, config::WBUS_RX_TIMEOUT_MS);
}

bool WBusTransport::stopHeater(wbus::Frame& outReply, bool* outEchoSeen) {
    uint8_t tx[wbus::MAX_FRAME_LEN];
    const uint8_t hdr = _activeAddr;
    _activeAddr = wbus::ADDR_TO_HEATER;
    _activeCmd = wbus::CMD_PARKING_HEAT;
    const size_t len = wbus::buildStop(tx, sizeof(tx), hdr);
    return exchange(tx, len, outReply, outEchoSeen, config::WBUS_RX_TIMEOUT_MS);
}

bool WBusTransport::readSensor(uint8_t sensorIndex, wbus::Frame& outReply, bool* outEchoSeen) {
    uint8_t tx[wbus::MAX_FRAME_LEN];
    const size_t len = wbus::buildReadSensor(sensorIndex, tx, sizeof(tx));
    return exchange(tx, len, outReply, outEchoSeen, config::WBUS_RX_TIMEOUT_MS);
}

bool WBusTransport::readErrors(wbus::Frame& outReply, bool* outEchoSeen) {
    uint8_t tx[wbus::MAX_FRAME_LEN];
    const size_t len = wbus::buildReadErrors(tx, sizeof(tx));
    return exchange(tx, len, outReply, outEchoSeen, config::WBUS_RX_TIMEOUT_MS);
}
