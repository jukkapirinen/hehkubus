#pragma once

#include <Arduino.h>
#include <stdint.h>

#include "modem_proto.h"

class Sim808Client {
public:
    using CallCallback = void (*)(const char* callerNumber);
    using SmsCallback = void (*)(const char* senderNumber, const modem::SmsCommand& cmd, const char* rawBody);

    Sim808Client(HardwareSerial& serial,
                 int txPin,
                 int rxPin,
                 int sleepPin,
                 const char* allowedPhone,
                 const char* apn);

    // Register callbacks for whitelisted incoming calls (0 EUR wake) and SMS commands
    void setCallCallback(CallCallback cb) { _onCall = cb; }
    void setSmsCallback(SmsCallback cb) { _onSms = cb; }
    void configure(const char* allowedPhone, const char* apn) {
        _allowedPhone = allowedPhone;
        _apn = apn;
    }

    // Initialize UART0 and configure SIM808 (+CLIP, text-mode SMS, live +CMT push, CSCLK=1)
    bool begin();

    // Non-blocking poll for incoming calls (+CLIP) and incoming SMS (+CMTI / +CMT)
    void poll();

    // Read and delete any unread SMS stored on SIM (ensures zero lost SMS during deep-sleep wake)
    void checkUnreadSms();

    // Check AT+CLCC for an already-ringing incoming call (catches calls whose RING/+CLIP
    // arrived during ESP32 deep-sleep wake boot before poll() started)
    bool checkRingingCall();

    // Control SIM808 low-power sleep via BK-808 PIN0 (SLEEP / DTR) with AT+CSCLK=1
    // (Per SIM800 AT Manual V1.09 Sec 21.10, SIM808 supports CSCLK=1, NOT CSCLK=2)
    void setSleep(bool sleep);

    // PPPoS session management (shared by NetClient and bench testInternet)
    bool openPpp(int8_t* outRssi = nullptr);
    void closePpp();

    // Interactive bench test helpers
    void printStatus();
    bool testInternet();
    bool sendSms(const char* number, const char* message);
    void sendRawAt(const char* cmd, uint32_t timeoutMs = 1500);
    String queryQuickHealth();

private:
    bool sendAtWait(const char* cmd, const char* expectedToken, uint32_t timeoutMs, String* outResp = nullptr);
    void handleLine(const String& line);
    void handleIncomingSms(const String& sender, const String& body);

    HardwareSerial& _serial;
    int _txPin;
    int _rxPin;
    int _sleepPin;
    const char* _allowedPhone;
    const char* _apn;

    CallCallback _onCall = nullptr;
    SmsCallback _onSms = nullptr;

    String _rxLine;
    bool _expectingSmsBody = false;
    String _pendingSmsSender;
};
