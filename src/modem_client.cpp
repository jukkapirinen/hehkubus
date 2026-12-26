#include "modem_client.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <PPP.h>
#include <driver/gpio.h>

#include "config.h"

ModemClient::ModemClient(HardwareSerial& serial,
                           int txPin,
                           int rxPin,
                           int sleepPin,
                           const char* allowedPhone,
                           const char* apn)
    : _serial(serial),
      _txPin(txPin),
      _rxPin(rxPin),
      _sleepPin(sleepPin),
      _allowedPhone(allowedPhone),
      _apn(apn) {}

void ModemClient::setSleep(bool sleep) {
    if (_sleepPin < 0) {
        return;
    }
    const gpio_num_t gpio = static_cast<gpio_num_t>(_sleepPin);
    gpio_hold_dis(gpio);
    pinMode(_sleepPin, OUTPUT);
#if defined(HEHKUBUS_BOARD_TCALL_A7670)
    // T-Call-A7670 V1.0 has a dedicated RI pin (GPIO 13 -> EXT0 deep-sleep wake),
    // so DTR HIGH + AT+CSCLK=1 safely puts A7670E into low-power sleep while keeping Call/SMS wake!
    // Also hold MODEM_RESET_PIN (GPIO 27, active-LOW) HIGH across deep sleep per LilyGO WakeupByRingOrSMS.ino.
    if (config::PIN_SIM_RESET >= 0) {
        const gpio_num_t rstGpio = static_cast<gpio_num_t>(config::PIN_SIM_RESET);
        gpio_hold_dis(rstGpio);
        pinMode(config::PIN_SIM_RESET, OUTPUT);
        digitalWrite(config::PIN_SIM_RESET, HIGH);
        if (sleep) {
            gpio_hold_en(rstGpio);
        }
    }
    if (sleep) {
        sendAtWait("AT+CSCLK=1", "OK", 600);
        digitalWrite(_sleepPin, HIGH);
    } else {
        digitalWrite(_sleepPin, LOW);
        delay(100);
    }
#else
    // Keep DTR LOW (AT+CSCLK=0, ~16 mA GSM idle paging on BK-808 v2):
    // Bench-verified that AT+CSCLK=1 only saves ~1 mA while muting UART TXD RING/+CMTI
    // (BK-808 v2 has no RI pin on CN1, so TXD on GPIO 5 must stay active to wake ESP32-C3).
    (void)sleep;
    digitalWrite(_sleepPin, LOW);
#endif
    gpio_hold_en(gpio);
}

bool ModemClient::begin() {
    setSleep(false);
    _serial.begin(config::SIM_BAUD, SERIAL_8N1, _rxPin, _txPin);
    delay(100);

    while (_serial.available() > 0) {
        _serial.read();
    }

    bool ok = false;
    for (int i = 0; i < 3; ++i) {
        if (sendAtWait("AT", "OK", 600)) {
            ok = true;
            break;
        }
        delay(200);
    }

#if defined(HEHKUBUS_BOARD_TCALL_A7670)
    bool coldBooted = false;
    if (!ok && config::PIN_SIM_PWRKEY >= 0) {
        // Power on A7670E via PWRKEY (GPIO 4) if it was powered down (cold boot)
        Serial.println("[GSM] A7670E not responding -> pulsing PWRKEY...");
        if (config::PIN_SIM_RESET >= 0) {
            const gpio_num_t rstGpio = static_cast<gpio_num_t>(config::PIN_SIM_RESET);
            gpio_hold_dis(rstGpio);
            pinMode(config::PIN_SIM_RESET, OUTPUT);
            digitalWrite(config::PIN_SIM_RESET, HIGH);  // inactive (reset is active-LOW)
        }
        pinMode(config::PIN_SIM_PWRKEY, OUTPUT);
        digitalWrite(config::PIN_SIM_PWRKEY, LOW);
        delay(100);
        digitalWrite(config::PIN_SIM_PWRKEY, HIGH);
        delay(1000);
        digitalWrite(config::PIN_SIM_PWRKEY, LOW);
        delay(3000);
        for (int i = 0; i < 6; ++i) {
            if (sendAtWait("AT", "OK", 800)) {
                ok = true;
                coldBooted = true;
                break;
            }
            delay(500);
        }
    }
#endif

    if (!ok) {
        // Modem may still be in PPP data mode; try standard +++ escape + ATH
        delay(1100);
        _serial.print("+++");
        delay(1100);
        sendAtWait("ATH", "OK", 1000);
        ok = sendAtWait("AT", "OK", 600);
    }

    if (!ok) {
        Serial.println("[GSM] No response to AT on boot (check modem power & type 'gsm' to retry)");
        return false;
    }

    sendAtWait("ATE0", "OK", 600);               // Disable echo for clean parsing
    sendAtWait("AT+CLIP=1", "OK", 600);          // Enable Caller ID on incoming calls
#if defined(HEHKUBUS_BOARD_TCALL_A7670)
    // On A7670E cold boot, SIM SMS subsystem takes ~5-10s after AT is ready ("SMS DONE").
    // Retry AT+CMGF=1 briefly on cold boot so +CNMI never fails with "+CMS ERROR: SIM busy".
    if (coldBooted) {
        const uint32_t smsWaitStart = millis();
        while (!sendAtWait("AT+CMGF=1", "OK", 800) && (millis() - smsWaitStart) < 10000UL) {
            delay(500);
        }
        sendAtWait("AT+CGNSSPWR=0", "OK", 600);  // Ensure GNSS stays off to save 30-40 mA standby
    } else {
        sendAtWait("AT+CMGF=1", "OK", 600);
    }
    sendAtWait("AT+CFGRI=1", "OK", 600);         // Ensure RI pin (GPIO 13) pulses LOW on both calls & SMS
#else
    sendAtWait("AT+CMGF=1", "OK", 600);          // SMS text mode
#endif
    sendAtWait("AT+CNMI=2,1,0,0,0", "OK", 600);  // Store SMS to SIM + push +CMTI (survives ESP32 deep-sleep wake!)
    sendAtWait("AT+CSCLK=0", "OK", 600);         // Keep awake while active (CSCLK=1 enabled on sleep)
    Serial.println("[GSM] Modem ready (Caller ID + deep-sleep-safe SMS enabled)");
    return true;
}

bool ModemClient::sendAtWait(const char* cmd,
                              const char* expectedToken,
                              uint32_t timeoutMs,
                              String* outResp) {
    while (_serial.available() > 0) {
        _serial.read();
    }

    _serial.print(cmd);
    _serial.print("\r\n");

    String resp;
    const uint32_t startMs = millis();
    while ((millis() - startMs) < timeoutMs) {
        while (_serial.available() > 0) {
            resp += static_cast<char>(_serial.read());
        }
        if (expectedToken != nullptr && resp.indexOf(expectedToken) >= 0) {
            if (outResp != nullptr) {
                *outResp = resp;
            }
            return true;
        }
        if (resp.indexOf("ERROR") >= 0) {
            break;
        }
        delay(10);
    }

    if (outResp != nullptr) {
        *outResp = resp;
    }
    return false;
}

void ModemClient::sendRawAt(const char* cmd, uint32_t timeoutMs) {
    String resp;
    Serial.printf("[GSM] >> %s\n", cmd);
    sendAtWait(cmd, "OK", timeoutMs, &resp);
    resp.trim();
    if (resp.length() == 0) {
        Serial.println("[GSM] << (timeout / no response)");
    } else {
        Serial.println(resp);
    }
}

String ModemClient::queryQuickHealth() {
    String csq, cbc;
    sendAtWait("AT+CSQ", "OK", 800, &csq);
    sendAtWait("AT+CBC", "OK", 800, &cbc);
    csq.replace("\r", " ");
    csq.replace("\n", " ");
    cbc.replace("\r", " ");
    cbc.replace("\n", " ");
    csq.trim();
    cbc.trim();
    return csq + " | " + cbc;
}

void ModemClient::printStatus() {
    Serial.println("\n[GSM] --- Cellular Modem Status ---");
    sendRawAt("AT", 600);
    sendRawAt("AT+CBC", 800);
    sendRawAt("AT+CSQ", 800);
    sendRawAt("AT+CREG?", 800);
#if defined(HEHKUBUS_BOARD_TCALL_A7670)
    sendRawAt("AT+CEREG?", 800);
    sendRawAt("AT+CPSI?", 1000);
#endif
    sendRawAt("AT+COPS?", 1000);
    sendRawAt("AT+CGATT?", 800);
    Serial.println("[GSM] -----------------------------");
}

bool ModemClient::sendSms(const char* number, const char* message) {
    Serial.printf("\n[GSM] Sending SMS to %s: \"%s\"\n", number, message);

    if (!sendAtWait("AT+CMGF=1", "OK", 800)) {
        Serial.println("[GSM] Failed to set SMS text mode");
        return false;
    }

    char cmd[64];
    snprintf(cmd, sizeof(cmd), "AT+CMGS=\"%s\"", number);
    String resp;
    if (!sendAtWait(cmd, ">", 3000, &resp)) {
        Serial.println("[GSM] No '>' prompt for SMS:");
        Serial.println(resp);
        return false;
    }

    _serial.print(message);
    _serial.write(0x1A);  // Ctrl+Z to send

    String sendResp;
    const uint32_t startMs = millis();
    while ((millis() - startMs) < 15000) {
        while (_serial.available() > 0) {
            sendResp += static_cast<char>(_serial.read());
        }
        if (sendResp.indexOf("+CMGS:") >= 0 && sendResp.indexOf("OK") >= 0) {
            Serial.println("[GSM] SMS SENT OK!");
            return true;
        }
        if (sendResp.indexOf("ERROR") >= 0) {
            break;
        }
        delay(20);
    }

    Serial.println("[GSM] SMS send failed:");
    Serial.println(sendResp);
    return false;
}

bool ModemClient::openPpp(int8_t* outRssi) {
    setSleep(false);
#if !defined(HEHKUBUS_BOARD_TCALL_A7670)
    sendAtWait("AT+CIPSHUT", "SHUT OK", 2000);
#endif
    _serial.end();
    delay(100);

    PPP.setApn(_apn);
    PPP.setPin(nullptr);
    PPP.setResetPin(-1, false, 0);
    PPP.setPins(_txPin, _rxPin, -1, -1, ESP_MODEM_FLOW_CONTROL_NONE);

    Serial.printf("[GSM] Starting PPPoS (APN: %s)...\n", _apn);
#if defined(HEHKUBUS_BOARD_TCALL_A7670)
    constexpr ppp_modem_model_t kModemModel = PPP_MODEM_SIM7600;
#else
    constexpr ppp_modem_model_t kModemModel = PPP_MODEM_SIM800;
#endif
    if (!PPP.begin(kModemModel, config::SIM_UART_NUM, config::SIM_BAUD)) {
        Serial.println("[GSM] PPP.begin() failed!");
        begin();
        return false;
    }

    bool attached = PPP.attached();
    const uint32_t attachStart = millis();
    while (!attached && (millis() - attachStart) < 15000) {
        delay(250);
        attached = PPP.attached();
    }

    if (!attached) {
        Serial.println("[GSM] Modem not attached to GPRS network!");
        closePpp();
        return false;
    }

    const int rssi = PPP.RSSI();
    if (outRssi != nullptr) {
        *outRssi = static_cast<int8_t>(rssi);
    }
    Serial.printf("[GSM] Attached! Operator: %s | RSSI: %d\n",
                  PPP.operatorName().c_str(),
                  rssi);

    const bool modeOk = PPP.mode(ESP_MODEM_MODE_DATA);
    Serial.printf("[GSM] PPP.mode(DATA)=%d, waiting for IP...\n", modeOk ? 1 : 0);
    if (!modeOk || !PPP.waitStatusBits(ESP_NETIF_HAS_IP_BIT, 25000)) {
        Serial.printf("[GSM] Failed to obtain PPP IP (connected=%d hasIP=%d IP=%s)\n",
                      PPP.connected() ? 1 : 0,
                      PPP.hasIP() ? 1 : 0,
                      PPP.localIP().toString().c_str());
        closePpp();
        return false;
    }

    Serial.printf("[GSM] PPP CONNECTED! IP: %s | DNS: %s\n",
                  PPP.localIP().toString().c_str(),
                  PPP.dnsIP().toString().c_str());
    return true;
}

void ModemClient::closePpp() {
    Serial.println("[GSM] Closing PPP and returning to AT mode (Call/SMS ready)...");
    PPP.mode(ESP_MODEM_MODE_COMMAND);
    PPP.end();
    delay(500);
    begin();
}

bool ModemClient::testInternet() {
    Serial.printf("\n[GSM] === Testing 2G/GPRS Internet via PPPoS (APN: %s) ===\n", _apn);
    if (!openPpp()) {
        Serial.println("[GSM] === PPPoS HTTPS Test FAILED ===");
        return false;
    }

    bool httpsOk = false;
    Serial.println("[GSM] Running native ESP32 TLS HTTPS GET https://httpbin.org/ip ...");
    NetworkClientSecure client;
    client.setInsecure();
    client.setTimeout(25000);

    HTTPClient http;
    http.setTimeout(25000);
    if (http.begin(client, "https://httpbin.org/ip")) {
        const int code = http.GET();
        Serial.printf("[GSM] HTTPS status: %d\n", code);
        if (code == 200) {
            String body = http.getString();
            body.trim();
            Serial.println("[GSM] HTTPS 200 OK! Response:");
            Serial.println(body);
            httpsOk = true;
        } else {
            Serial.printf("[GSM] HTTPS error: %s\n", http.errorToString(code).c_str());
        }
        http.end();
    } else {
        Serial.println("[GSM] http.begin() failed!");
    }

    closePpp();
    Serial.printf("[GSM] === PPPoS HTTPS Test %s ===\n", httpsOk ? "PASSED" : "FAILED");
    return httpsOk;
}

void ModemClient::handleIncomingSms(const String& sender, const String& body) {
    Serial.printf("\n[GSM] Incoming SMS from %s: \"%s\"\n", sender.c_str(), body.c_str());

    if (!modem::phoneNumbersMatch(sender.c_str(), _allowedPhone)) {
        Serial.println("[GSM] Ignored SMS from non-whitelisted number");
        return;
    }

    Serial.println("[GSM] Sender WHITELISTED!");
    const modem::SmsCommand cmd = modem::parseSmsCommand(body.c_str(), config::DEFAULT_HEAT_MINUTES);
    if (_onSms != nullptr) {
        _onSms(sender.c_str(), cmd, body.c_str());
    } else {
        String reply = "HehkuBus OK! " + queryQuickHealth();
        if (reply.length() > 140) reply = reply.substring(0, 140);
        sendSms(sender.c_str(), reply.c_str());
    }
}

bool ModemClient::checkRingingCall() {
    String resp;
    if (!sendAtWait("AT+CLCC", "OK", 1500, &resp)) {
        return false;
    }

    // +CLCC: <id>,<dir>,<stat>,<mode>,<mpty>,"<number>",<type>
    // dir=1 (incoming), stat=4 (incoming ringing)
    const int idx = resp.indexOf("+CLCC:");
    if (idx < 0) {
        return false;
    }
    const int lineEnd = resp.indexOf('\n', idx);
    String line = (lineEnd > idx) ? resp.substring(idx, lineEnd) : resp.substring(idx);
    line.trim();
    Serial.printf("[GSM] Active call on wake: %s\n", line.c_str());

    const int q1 = line.indexOf('"');
    const int q2 = (q1 >= 0) ? line.indexOf('"', q1 + 1) : -1;
    if (q1 < 0 || q2 <= q1 + 1) {
        return false;
    }
    String num = line.substring(q1 + 1, q2);
    const bool allowed = modem::phoneNumbersMatch(num.c_str(), _allowedPhone);
    Serial.printf("[GSM] Ringing call from %s -> %s\n",
                  num.c_str(),
                  allowed ? "WHITELISTED! Hanging up (0 EUR)!" : "REJECTED! Hanging up.");
#if defined(HEHKUBUS_BOARD_TCALL_A7670)
    if (!sendAtWait("AT+CHUP", "OK", 1500)) {
        sendAtWait("ATH", "OK", 1500);
    }
#else
    sendAtWait("ATH", "OK", 1500);
#endif
    if (allowed && _onCall != nullptr) {
        _onCall(num.c_str());
    }
    return true;
}

void ModemClient::checkUnreadSms() {
    String resp;
    if (!sendAtWait("AT+CMGL=\"REC UNREAD\"", "OK", 3000, &resp)) {
        return;
    }

    // Parse blocks of:
    //   +CMGL: <idx>,"REC UNREAD","<sender>",...
    //   <body>
    int pos = 0;
    while (true) {
        const int hdrIdx = resp.indexOf("+CMGL:", pos);
        if (hdrIdx < 0) {
            break;
        }
        const int hdrEnd = resp.indexOf('\n', hdrIdx);
        if (hdrEnd < 0) {
            break;
        }
        String hdr = resp.substring(hdrIdx, hdrEnd);
        hdr.trim();

        // Extract index right after "+CMGL:"
        const int comma1 = hdr.indexOf(',');
        const int msgIdx = (comma1 > 6) ? hdr.substring(6, comma1).toInt() : -1;

        // Extract sender (second quoted field in +CMGL header)
        String sender;
        int q1 = hdr.indexOf('"');
        int q2 = (q1 >= 0) ? hdr.indexOf('"', q1 + 1) : -1;
        int q3 = (q2 >= 0) ? hdr.indexOf('"', q2 + 1) : -1;
        int q4 = (q3 >= 0) ? hdr.indexOf('"', q3 + 1) : -1;
        if (q3 >= 0 && q4 > q3 + 1) {
            sender = hdr.substring(q3 + 1, q4);
        }

        // Next line is the SMS body
        int bodyEnd = resp.indexOf('\n', hdrEnd + 1);
        if (bodyEnd < 0) {
            bodyEnd = resp.length();
        }
        String body = resp.substring(hdrEnd + 1, bodyEnd);
        body.trim();

        pos = bodyEnd + 1;

        if (msgIdx >= 0) {
            char delCmd[24];
            snprintf(delCmd, sizeof(delCmd), "AT+CMGD=%d", msgIdx);
            sendAtWait(delCmd, "OK", 1000);
        }

        if (sender.length() > 0 && body.length() > 0) {
            handleIncomingSms(sender, body);
        }
    }
}

void ModemClient::handleLine(const String& rawLine) {
    String line = rawLine;
    line.trim();
    if (line.length() == 0) {
        return;
    }

    if (_expectingSmsBody) {
        _expectingSmsBody = false;
        handleIncomingSms(_pendingSmsSender, line);
        _pendingSmsSender = "";
        return;
    }

    Serial.printf("[GSM] << %s\n", line.c_str());

    char num[32] = {0};
    if (modem::parseClipNumber(line.c_str(), num, sizeof(num))) {
        const bool allowed = modem::phoneNumbersMatch(num, _allowedPhone);
        Serial.printf("[GSM] Incoming call from %s -> %s\n",
                      num,
                      allowed ? "WHITELISTED! Hanging up (0 EUR)!" : "REJECTED! Hanging up.");
#if defined(HEHKUBUS_BOARD_TCALL_A7670)
        // AT+CHUP reliably rejects incoming calls on both 4G VoLTE and 2G GSM on A7670E
        if (!sendAtWait("AT+CHUP", "OK", 1500)) {
            sendAtWait("ATH", "OK", 1500);
        }
#else
        sendAtWait("ATH", "OK", 1500);
#endif
        if (allowed && _onCall != nullptr) {
            _onCall(num);
        }
        return;
    }

    if (line.startsWith("+CMTI:")) {
        checkUnreadSms();
        return;
    }

    if (modem::parseCmtSender(line.c_str(), num, sizeof(num))) {
        _pendingSmsSender = num;
        _expectingSmsBody = true;
        return;
    }
}

void ModemClient::poll() {
    while (_serial.available() > 0) {
        const char c = static_cast<char>(_serial.read());
        if (c == '\n') {
            if (_rxLine.length() > 0) {
                handleLine(_rxLine);
                _rxLine = "";
            }
        } else if (c != '\r') {
            if (_rxLine.length() < 200) {
                _rxLine += c;
            }
        }
    }
}
