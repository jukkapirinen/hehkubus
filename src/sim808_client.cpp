#include "sim808_client.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <PPP.h>
#include <driver/gpio.h>

#include "config.h"

Sim808Client::Sim808Client(HardwareSerial& serial,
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

void Sim808Client::setSleep(bool sleep) {
    if (_sleepPin < 0) {
        return;
    }
    const gpio_num_t gpio = static_cast<gpio_num_t>(_sleepPin);
    gpio_hold_dis(gpio);
    pinMode(_sleepPin, OUTPUT);
    // Keep DTR LOW (AT+CSCLK=0, ~16 mA GSM idle paging on BK-808 v2):
    // Bench-verified that AT+CSCLK=1 only saves ~1 mA while muting UART TXD RING/+CMTI
    // (BK-808 v2 has no RI pin on CN1, so TXD on GPIO 5 must stay active to wake ESP32-C3).
    (void)sleep;
    digitalWrite(_sleepPin, LOW);
    gpio_hold_en(gpio);
}

bool Sim808Client::begin() {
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

    if (!ok) {
        // Modem may still be in PPP data mode; try standard +++ escape + ATH
        delay(1100);
        _serial.print("+++");
        delay(1100);
        sendAtWait("ATH", "OK", 1000);
        ok = sendAtWait("AT", "OK", 600);
    }

    if (!ok) {
        Serial.println("[GSM] No response to AT on boot (connect BK-808 v2 & type 'gsm' to retry)");
        return false;
    }

    sendAtWait("ATE0", "OK", 600);               // Disable echo for clean parsing
    sendAtWait("AT+CLIP=1", "OK", 600);          // Enable Caller ID on incoming calls
    sendAtWait("AT+CMGF=1", "OK", 600);          // SMS text mode
    sendAtWait("AT+CNMI=2,1,0,0,0", "OK", 600);  // Store SMS to SIM + push +CMTI (survives ESP32 deep-sleep wake!)
    sendAtWait("AT+CSCLK=0", "OK", 600);         // Keep awake while active (CSCLK=1 enabled on sleep)
    Serial.println("[GSM] SIM808 ready (Caller ID + deep-sleep-safe SMS enabled)");
    return true;
}

bool Sim808Client::sendAtWait(const char* cmd,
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

void Sim808Client::sendRawAt(const char* cmd, uint32_t timeoutMs) {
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

String Sim808Client::queryQuickHealth() {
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

void Sim808Client::printStatus() {
    Serial.println("\n[GSM] --- SIM808 Status ---");
    sendRawAt("AT", 600);
    sendRawAt("AT+CBC", 800);
    sendRawAt("AT+CSQ", 800);
    sendRawAt("AT+CREG?", 800);
    sendRawAt("AT+COPS?", 1000);
    sendRawAt("AT+CGATT?", 800);
    Serial.println("[GSM] ---------------------");
}

bool Sim808Client::sendSms(const char* number, const char* message) {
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

bool Sim808Client::openPpp(int8_t* outRssi) {
    setSleep(false);
    sendAtWait("AT+CIPSHUT", "SHUT OK", 2000);
    _serial.end();
    delay(100);

    PPP.setApn(_apn);
    PPP.setPin(nullptr);
    PPP.setResetPin(-1, false, 0);
    PPP.setPins(_txPin, _rxPin, -1, -1, ESP_MODEM_FLOW_CONTROL_NONE);

    Serial.printf("[GSM] Starting PPPoS (APN: %s)...\n", _apn);
    if (!PPP.begin(PPP_MODEM_SIM800, 0, config::SIM_BAUD)) {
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

void Sim808Client::closePpp() {
    Serial.println("[GSM] Closing PPP and returning to AT mode (Call/SMS ready)...");
    PPP.mode(ESP_MODEM_MODE_COMMAND);
    PPP.end();
    delay(500);
    begin();
}

bool Sim808Client::testInternet() {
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

void Sim808Client::handleIncomingSms(const String& sender, const String& body) {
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

bool Sim808Client::checkRingingCall() {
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
    sendAtWait("ATH", "OK", 1500);
    if (allowed && _onCall != nullptr) {
        _onCall(num.c_str());
    }
    return true;
}

void Sim808Client::checkUnreadSms() {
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

void Sim808Client::handleLine(const String& rawLine) {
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
        sendAtWait("ATH", "OK", 1500);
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

void Sim808Client::poll() {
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
