#include "net_client.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <PPP.h>
#include <WiFi.h>

#include "config.h"
#include "sim808_client.h"

NetClient::NetClient(Sim808Client& sim808,
                     const char* wifiSsid,
                     const char* wifiPass,
                     const char* haUrl,
                     const char* haBearerToken,
                     const char* haWebhookId)
    : _sim808(sim808),
      _wifiSsid(wifiSsid),
      _wifiPass(wifiPass),
      _haUrl(haUrl),
      _haBearerToken(haBearerToken),
      _haWebhookId(haWebhookId) {}

bool NetClient::connectWifi(int8_t* outRssi) {
    if (!_wifiEnabled) {
        Serial.println("[NET] Wi-Fi disabled (bench 2G-only mode) -> using SIM808 2G PPPoS");
        return false;
    }
    if (_wifiSsid == nullptr || _wifiSsid[0] == '\0') {
        return false;
    }

    Serial.printf("[NET] Trying Home Wi-Fi \"%s\" (timeout %ums)...\n",
                  _wifiSsid,
                  static_cast<unsigned>(config::WIFI_TIMEOUT_MS));
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    delay(100);
    WiFi.setTxPower(WIFI_POWER_11dBm);
    WiFi.begin(_wifiSsid, _wifiPass != nullptr ? _wifiPass : "");

    const uint32_t startMs = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - startMs) < config::WIFI_TIMEOUT_MS) {
        delay(100);
    }

    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[NET] Home Wi-Fi not reachable within timeout.");
        disconnectWifi();
        return false;
    }

    const int8_t rssi = static_cast<int8_t>(WiFi.RSSI());
    if (outRssi != nullptr) {
        *outRssi = rssi;
    }
    Serial.printf("[NET] Wi-Fi connected! IP: %s | RSSI: %d dBm\n",
                  WiFi.localIP().toString().c_str(),
                  static_cast<int>(rssi));
    return true;
}

void NetClient::disconnectWifi() {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
}

bool NetClient::testWifi() {
    if (_wifiSsid == nullptr || _wifiSsid[0] == '\0') {
        Serial.println("[NET] WIFI_SSID is empty in include/secrets.h");
        return false;
    }
    int8_t rssi = 0;
    const bool ok = connectWifi(&rssi);
    disconnectWifi();
    return ok;
}

bool NetClient::postTelemetryHttps(const ha::Telemetry& telemetry, ha::Reply* outReply) {
    // Strip any trailing slash from base URL
    String baseUrl(_haUrl);
    while (baseUrl.endsWith("/")) {
        baseUrl.remove(baseUrl.length() - 1);
    }

    const bool isHaRestBase = (baseUrl.indexOf("/api/") < 0);
    const bool useWebhook = isHaRestBase && _haWebhookId != nullptr && _haWebhookId[0] != '\0';

    String postUrl;
    char payload[320];
    if (useWebhook) {
        postUrl = baseUrl + "/api/webhook/" + _haWebhookId;
        ha::buildTelemetryJson(telemetry, payload, sizeof(payload));
    } else if (isHaRestBase) {
        postUrl = baseUrl + "/api/states/sensor.hehkubus";
        ha::buildHaStateJson(telemetry, payload, sizeof(payload));
    } else {
        postUrl = baseUrl;
        ha::buildTelemetryJson(telemetry, payload, sizeof(payload));
    }

    Serial.printf("[HA] POST %s\n[HA] Body: %s\n", postUrl.c_str(), payload);

    NetworkClientSecure client;
    // TODO: pin your Home Assistant / Let's Encrypt Root CA cert via client.setCACert(...)
    client.setInsecure();
    client.setTimeout(35000);

    HTTPClient http;
    http.setReuse(true);
    http.setTimeout(35000);

    int postCode = -1;
    for (int attempt = 1; attempt <= 2; ++attempt) {
        if (!http.begin(client, postUrl)) {
            Serial.println("[HA] http.begin(POST) failed");
            return false;
        }
        http.addHeader("Content-Type", "application/json");
        if (!useWebhook && _haBearerToken != nullptr && _haBearerToken[0] != '\0') {
            http.addHeader("Authorization", String("Bearer ") + _haBearerToken);
        }
        postCode = http.POST(reinterpret_cast<uint8_t*>(payload), strlen(payload));
        Serial.printf("[HA] POST status (try %d): %d\n", attempt, postCode);
        if (postCode > 0 || attempt == 2) {
            break;
        }
        Serial.printf("[HA] Transient transport error (%s), retrying in 2s...\n",
                      http.errorToString(postCode).c_str());
        http.end();
        delay(2000);
    }
    const bool postOk = (postCode >= 200 && postCode < 300);
    if (!postOk) {
        Serial.printf("[HA] POST error: %s\n", http.errorToString(postCode).c_str());
        if (!isHaRestBase || outReply == nullptr) {
            http.end();
            return false;
        }
        Serial.println("[HA] Continuing to GET command...");
    }

    // Telemetry-only push (no command GET needed)
    if (outReply == nullptr) {
        http.end();
        return postOk;
    }

    String replyBody;
    if (!isHaRestBase) {
        replyBody = http.getString();
        http.end();
    } else {
        http.end();
        // Call 2: GET desired command from Home Assistant template sensor (supports multiple devices!)
        const char* dev = (_deviceId != nullptr && _deviceId[0] != '\0') ? _deviceId : "hehkubus";
        String cmdUrl = baseUrl + "/api/states/sensor." + dev + "_command";
        Serial.printf("[HA] GET %s\n", cmdUrl.c_str());
        if (!http.begin(client, cmdUrl)) {
            Serial.println("[HA] http.begin(GET) failed");
            return false;
        }
        if (_haBearerToken != nullptr && _haBearerToken[0] != '\0') {
            http.addHeader("Authorization", String("Bearer ") + _haBearerToken);
        }
        const int getCode = http.GET();
        Serial.printf("[HA] GET status: %d\n", getCode);
        if (getCode < 200 || getCode >= 300) {
            Serial.printf("[HA] GET error: %s\n", http.errorToString(getCode).c_str());
            http.end();
            return false;
        }
        replyBody = http.getString();
        http.end();
    }

    replyBody.trim();
    Serial.printf("[HA] Reply: %s\n", replyBody.c_str());
    *outReply = ha::parseReplyJson(replyBody.c_str(),
                                   config::DEFAULT_HEAT_MINUTES,
                                   config::DEFAULT_SLEEP_SEC);
    if (!outReply->valid) {
        Serial.println("[HA] Warning: HTTP 2xx but JSON lacked valid 'cmd' field");
    }
    return outReply->valid;
}

bool NetClient::pushTelemetry(const ha::Telemetry& baseTelemetry) {
    if (_haUrl == nullptr || _haUrl[0] == '\0') {
        return false;
    }

    int8_t wifiRssi = 0;
    if (connectWifi(&wifiRssi)) {
        ha::Telemetry t = baseTelemetry;
        t.netType = "wifi";
        t.rssi = wifiRssi;
        const bool ok = postTelemetryHttps(t, nullptr);
        disconnectWifi();
        if (ok) {
            return true;
        }
    }

    int8_t cellRssi = 0;
    if (!_sim808.openPpp(&cellRssi)) {
        return false;
    }
    ha::Telemetry t = baseTelemetry;
    t.netType = "gprs";
    t.rssi = cellRssi;
    const bool ok = postTelemetryHttps(t, nullptr);
    _sim808.closePpp();
    return ok;
}

bool NetClient::pollHomeAssistant(const ha::Telemetry& baseTelemetry,
                                  ha::Reply& outReply,
                                  String* outNetUsed) {
    if (_haUrl == nullptr || _haUrl[0] == '\0') {
        Serial.println("[HA] HA_ENDPOINT_URL is empty in include/secrets.h — skipping HA poll");
        return false;
    }

    // 1. Try Home Wi-Fi first (5s timeout, 0 EUR)
    int8_t wifiRssi = 0;
    if (connectWifi(&wifiRssi)) {
        ha::Telemetry t = baseTelemetry;
        t.netType = "wifi";
        t.rssi = wifiRssi;
        const bool ok = postTelemetryHttps(t, &outReply);
        disconnectWifi();
        if (ok) {
            if (outNetUsed != nullptr) *outNetUsed = "wifi";
            return true;
        }
        Serial.println("[NET] Wi-Fi HTTPS failed; falling back to SIM808 2G PPPoS...");
    }

    // 2. Fallback to SIM808 2G PPPoS (native ESP32 TLS 1.2/1.3)
    int8_t cellRssi = 0;
    if (!_sim808.openPpp(&cellRssi)) {
        Serial.println("[NET] 2G PPPoS fallback failed to connect");
        return false;
    }

    ha::Telemetry t = baseTelemetry;
    t.netType = "gprs";
    t.rssi = cellRssi;
    const bool ok = postTelemetryHttps(t, &outReply);
    _sim808.closePpp();

    if (ok && outNetUsed != nullptr) {
        *outNetUsed = "gprs";
    }
    return ok;
}
