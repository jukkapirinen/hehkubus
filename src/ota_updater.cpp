#include "ota_updater.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>

#include "config.h"
#include "ota_proto.h"

namespace ota_updater {

void markBootValid() {
    const esp_partition_t* running = esp_ota_get_running_partition();
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    if (running != nullptr && esp_ota_get_state_partition(running, &state) == ESP_OK) {
        if (state == ESP_OTA_IMG_PENDING_VERIFY) {
            if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
                Serial.printf("[OTA] Confirmed new firmware v%s on partition '%s' (rollback cancelled).\n",
                              config::FW_VERSION, running->label);
            }
        }
    }
}

const char* targetBoardName() {
#if defined(HEHKUBUS_BOARD_TCALL_A7670)
    return "t-call-a7670";
#elif defined(ARDUINO_LOLIN_S2_MINI)
    return "esp32-s2-mini";
#else
    return "esp32-c3";
#endif
}

static bool ensureWifiConnected(const RuntimeConfig& cfg) {
    if (WiFi.status() == WL_CONNECTED) {
        return true;
    }
    if (cfg.wifiSsid.length() == 0) {
        Serial.println("[OTA] Cannot run OTA: wifi_ssid is empty (Wi-Fi only).");
        return false;
    }

    Serial.printf("[OTA] Connecting to Home Wi-Fi \"%s\"...\n", cfg.wifiSsid.c_str());
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    delay(100);
    WiFi.setTxPower(WIFI_POWER_11dBm);
    WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());

    const uint32_t startMs = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - startMs) < 10000UL) {
        delay(200);
    }
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[OTA] Wi-Fi connection failed (OTA skipped; never runs over 2G).");
        return false;
    }
    Serial.printf("[OTA] Wi-Fi connected! IP: %s\n", WiFi.localIP().toString().c_str());
    return true;
}

static void addOptionalGitlabAuth(HTTPClient& http, const RuntimeConfig& cfg) {
    if (cfg.otaToken.length() > 0) {
        http.addHeader("PRIVATE-TOKEN", cfg.otaToken);
    }
}

bool checkAndApplyOverWifi(const RuntimeConfig& cfg,
                           const char* channelOverride,
                           bool force) {
    if (cfg.otaBaseUrl.length() == 0) {
        Serial.println("[OTA] ota_url is empty. Set via `set ota_url <url>` or `portal`.");
        return false;
    }

    const char* channel = (channelOverride != nullptr && ota::isValidChannel(channelOverride))
                              ? channelOverride
                              : cfg.otaChannel.c_str();
    if (!ensureWifiConnected(cfg)) {
        return false;
    }

    char manifestUrl[256] = {0};
    ota::buildManifestUrl(cfg.otaBaseUrl.c_str(), channel, targetBoardName(), manifestUrl, sizeof(manifestUrl));
    Serial.printf("[OTA] Checking %s (current v%s)...\n", manifestUrl, config::FW_VERSION);

    ota::Manifest m;
    {
        NetworkClientSecure client;
        client.setInsecure();
        client.setTimeout(20000);

        HTTPClient http;
        http.setTimeout(20000);
        http.setReuse(false);
        http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
        if (!http.begin(client, manifestUrl)) {
            Serial.println("[OTA] http.begin() failed for manifest.");
            return false;
        }
        addOptionalGitlabAuth(http, cfg);

        const int code = http.GET();
        if (code != 200) {
            Serial.printf("[OTA] Manifest HTTP %d (%s)\n", code, http.errorToString(code).c_str());
            http.end();
            return false;
        }
        const String body = http.getString();
        http.end();

        if (!ota::parseManifestJson(body.c_str(), m)) {
            Serial.println("[OTA] Invalid manifest JSON.");
            return false;
        }
    }
    // First TLS context is now freed before opening the firmware download TLS session!
    delay(100);

    Serial.printf("[OTA] Latest on '%s': v%s (free heap=%u) | URL: %s\n",
                  channel, m.version, static_cast<unsigned>(ESP.getFreeHeap()), m.url);
    if (!force && !ota::isUpdateAvailable(config::FW_VERSION, m.version)) {
        Serial.println("[OTA] Already running latest version.");
        return false;
    }

    // Stream firmware.bin directly into inactive OTA partition while computing SHA-256
    NetworkClientSecure dlClient;
    dlClient.setInsecure();
    dlClient.setTimeout(30000);

    HTTPClient dl;
    dl.setTimeout(30000);
    dl.setReuse(false);
    dl.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
    if (!dl.begin(dlClient, m.url)) {
        Serial.println("[OTA] http.begin() failed for firmware binary.");
        return false;
    }
    addOptionalGitlabAuth(dl, cfg);

    const int dlCode = dl.GET();
    if (dlCode != 200) {
        Serial.printf("[OTA] Firmware download HTTP %d (%s)\n", dlCode, dl.errorToString(dlCode).c_str());
        dl.end();
        return false;
    }

    const int contentLen = dl.getSize();
    Serial.printf("[OTA] Downloading firmware (%d bytes)...\n", contentLen);
    if (!Update.begin(contentLen > 0 ? static_cast<size_t>(contentLen) : UPDATE_SIZE_UNKNOWN)) {
        Serial.printf("[OTA] Update.begin failed: %s\n", Update.errorString());
        dl.end();
        return false;
    }

    mbedtls_sha256_context shaCtx;
    mbedtls_sha256_init(&shaCtx);
    mbedtls_sha256_starts(&shaCtx, 0);

    WiFiClient* stream = dl.getStreamPtr();
    uint8_t buf[1024];
    size_t writtenTotal = 0;
    const uint32_t dlStart = millis();

    while (dl.connected() && (contentLen <= 0 || writtenTotal < static_cast<size_t>(contentLen))) {
        const size_t avail = stream->available();
        if (avail > 0) {
            const int rd = stream->readBytes(buf, avail > sizeof(buf) ? sizeof(buf) : avail);
            if (rd > 0) {
                mbedtls_sha256_update(&shaCtx, buf, static_cast<size_t>(rd));
                if (Update.write(buf, static_cast<size_t>(rd)) != static_cast<size_t>(rd)) {
                    Serial.printf("[OTA] Update.write failed: %s\n", Update.errorString());
                    Update.abort();
                    mbedtls_sha256_free(&shaCtx);
                    dl.end();
                    return false;
                }
                writtenTotal += static_cast<size_t>(rd);
            }
        } else {
            if ((millis() - dlStart) > 90000UL) {
                Serial.println("[OTA] Download timed out!");
                Update.abort();
                mbedtls_sha256_free(&shaCtx);
                dl.end();
                return false;
            }
            delay(5);
        }
    }
    dl.end();

    uint8_t digest[32] = {0};
    mbedtls_sha256_finish(&shaCtx, digest);
    mbedtls_sha256_free(&shaCtx);

    char actualSha[65] = {0};
    for (int i = 0; i < 32; ++i) {
        snprintf(&actualSha[i * 2], 3, "%02x", digest[i]);
    }

    if (m.sha256[0] != '\0' && strcmp(actualSha, m.sha256) != 0) {
        Serial.printf("[OTA] SHA-256 MISMATCH! expected=%s actual=%s -> aborting!\n",
                      m.sha256, actualSha);
        Update.abort();
        return false;
    }

    if (!Update.end(true)) {
        Serial.printf("[OTA] Update.end failed: %s\n", Update.errorString());
        return false;
    }

    Serial.printf("[OTA] Flashed v%s (%u bytes, SHA-256 OK)! Rebooting into new OTA slot...\n",
                  m.version, static_cast<unsigned>(writtenTotal));
    delay(600);
    ESP.restart();
    return true;
}

}  // namespace ota_updater
