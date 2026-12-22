#pragma once

#include <Arduino.h>
#include <stdint.h>

struct RuntimeConfig {
    String deviceId;     // Unique slug per car (default "hehkubus" -> sensor.<deviceId>_command)
    String wifiSsid;
    String wifiPass;
    String haUrl;
    String haBearerToken;
    String haWebhookId;
    String allowedPhone;
    String gprsApn;
    String otaBaseUrl;
    String otaChannel;   // "main" or "test"
    String otaToken;     // Optional read-only Deploy/Access Token (blank for public)
    String wbusMode;     // "diag" (0xF4, default, VW 0030012) or "telestart" (0x24, VW 0031012)
    uint8_t defaultHeatMin = 30;
    bool wifiEnabled = true;
};

class ConfigStore {
public:
    // Load config from NVS; any unset key falls back to compiled secrets.h defaults.
    void load(RuntimeConfig& out);

    // Save entire config struct to NVS (survives USB flashes & OTA updates).
    void save(const RuntimeConfig& cfg);

    // Update a single key by name (from serial `set <key> <value>`). Returns true if known key.
    bool setKey(RuntimeConfig& cfg, const String& key, const String& value);

    // Clear all NVS overrides and reload compiled defaults.
    void reset(RuntimeConfig& out);

    // Print current config to Serial with secrets masked.
    void printMasked(const RuntimeConfig& cfg) const;

    // Blocking on-demand Wi-Fi AP web configuration portal ("HehkuBus-Setup", 192.168.4.1).
    // Runs until saved (reboots) or timeoutMs elapses.
    void runSetupPortal(RuntimeConfig& cfg, uint32_t timeoutMs = 300000);
};
