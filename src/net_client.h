#pragma once

#include <Arduino.h>

#include "ha_proto.h"

class Sim808Client;

class NetClient {
public:
    NetClient(Sim808Client& sim808,
              const char* wifiSsid,
              const char* wifiPass,
              const char* haUrl,
              const char* haBearerToken,
              const char* haWebhookId = "");

    // Bench toggle: disable Home Wi-Fi to force 2G PPPoS fallback without editing secrets.h
    void setWifiEnabled(bool enabled) { _wifiEnabled = enabled; }
    bool isWifiEnabled() const { return _wifiEnabled; }
    void configure(const char* wifiSsid,
                   const char* wifiPass,
                   const char* haUrl,
                   const char* haBearerToken,
                   const char* haWebhookId,
                   const char* deviceId = "hehkubus") {
        _wifiSsid = wifiSsid;
        _wifiPass = wifiPass;
        _haUrl = haUrl;
        _haBearerToken = haBearerToken;
        _haWebhookId = haWebhookId;
        _deviceId = (deviceId != nullptr && deviceId[0] != '\0') ? deviceId : "hehkubus";
    }

    // Quick bench test: try connecting to Home Wi-Fi (5s timeout), print IP & RSSI, then disconnect.
    bool testWifi();

    // Hybrid check-in with Home Assistant:
    //   1. Tries Home Wi-Fi first (5s timeout, 0 EUR).
    //   2. Falls back to SIM808 2G PPPoS (native ESP32 TLS 1.2/1.3).
    // Posts telemetry JSON and parses {"cmd","duration","sleep_sec"} into outReply.
    bool pollHomeAssistant(const ha::Telemetry& baseTelemetry,
                           ha::Reply& outReply,
                           String* outNetUsed = nullptr);

    // Push telemetry only (webhook POST) without executing an HA command
    // (used after SMS START/STOP and periodic active-heating telemetry updates).
    bool pushTelemetry(const ha::Telemetry& baseTelemetry);

private:
    bool connectWifi(int8_t* outRssi = nullptr);
    void disconnectWifi();
    bool postTelemetryHttps(const ha::Telemetry& telemetry, ha::Reply* outReply);

    Sim808Client& _sim808;
    const char* _wifiSsid;
    const char* _wifiPass;
    const char* _haUrl;
    const char* _haBearerToken;
    const char* _haWebhookId;
    const char* _deviceId = "hehkubus";
    bool _wifiEnabled = true;
};
