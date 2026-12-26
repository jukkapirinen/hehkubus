#include "config_store.h"

#include <Preferences.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>

#include "config.h"
#include "ota_proto.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.h.example"
#endif

namespace {

constexpr const char* NVS_NS = "hehkubus";

bool isValidWbusMode(const String& m) {
    return m == "telestart" || m == "diag" || m == "t91_analog_hold" || m == "t91_analog_pulse";
}

#ifndef HEHKUBUS_WBUS_MODE
#define HEHKUBUS_WBUS_MODE "diag"
#endif

inline const char* compiledWbusMode() {
    return HEHKUBUS_WBUS_MODE;
}

String maskSecret(const String& s) {
    if (s.length() == 0) return "(empty)";
    if (s.length() <= 6) return "***";
    return s.substring(0, 3) + "..." + s.substring(s.length() - 3);
}

String htmlEscape(const String& in) {
    String out;
    out.reserve(in.length() + 8);
    for (size_t i = 0; i < in.length(); ++i) {
        const char c = in[i];
        if (c == '&') out += "&amp;";
        else if (c == '"') out += "&quot;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else out += c;
    }
    return out;
}

String jsonEscape(const String& in) {
    String out;
    out.reserve(in.length() + 8);
    for (size_t i = 0; i < in.length(); ++i) {
        const char c = in[i];
        if (c == '"' || c == '\\') out += '\\';
        if (c >= 0x20) out += c;
    }
    return out;
}

bool extractJsonField(const String& json, const char* key, String& out) {
    const String pat = String("\"") + key + "\"";
    int idx = json.indexOf(pat);
    if (idx < 0) return false;
    idx = json.indexOf(':', idx + pat.length());
    if (idx < 0) return false;
    ++idx;
    while (idx < static_cast<int>(json.length()) && (json[idx] == ' ' || json[idx] == '\t' || json[idx] == '\r' || json[idx] == '\n')) {
        ++idx;
    }
    if (idx >= static_cast<int>(json.length()) || json[idx] != '"') return false;
    ++idx;
    out = "";
    while (idx < static_cast<int>(json.length())) {
        const char c = json[idx++];
        if (c == '\\' && idx < static_cast<int>(json.length())) {
            out += json[idx++];
        } else if (c == '"') {
            return true;
        } else {
            out += c;
        }
    }
    return false;
}

String buildConfigJson(const RuntimeConfig& cfg) {
    String j = "{\n";
    j += "  \"device_id\": \"" + jsonEscape(cfg.deviceId) + "\",\n";
    j += "  \"wifi_ssid\": \"" + jsonEscape(cfg.wifiSsid) + "\",\n";
    j += "  \"wifi_pass\": \"" + jsonEscape(cfg.wifiPass) + "\",\n";
    j += "  \"ha_url\": \"" + jsonEscape(cfg.haUrl) + "\",\n";
    j += "  \"ha_token\": \"" + jsonEscape(cfg.haBearerToken) + "\",\n";
    j += "  \"ha_webhook\": \"" + jsonEscape(cfg.haWebhookId) + "\",\n";
    j += "  \"phone\": \"" + jsonEscape(cfg.allowedPhone) + "\",\n";
    j += "  \"apn\": \"" + jsonEscape(cfg.gprsApn) + "\",\n";
    j += "  \"heat_min\": \"" + String(cfg.defaultHeatMin) + "\",\n";
    j += "  \"ota_channel\": \"" + jsonEscape(cfg.otaChannel) + "\",\n";
    j += "  \"ota_url\": \"" + jsonEscape(cfg.otaBaseUrl) + "\",\n";
    j += "  \"ota_token\": \"" + jsonEscape(cfg.otaToken) + "\",\n";
    j += "  \"wbus_mode\": \"" + jsonEscape(cfg.wbusMode) + "\"\n";
    j += "}\n";
    return j;
}

}  // namespace

void ConfigStore::load(RuntimeConfig& out) {
    Preferences prefs;
    const bool hasNvs = prefs.begin(NVS_NS, true);
    const bool needsSeed = !hasNvs || !prefs.isKey("ha_url");

    out.deviceId = prefs.getString("dev_id", "hehkubus");
    if (out.deviceId.length() == 0) out.deviceId = "hehkubus";
    out.wifiSsid = prefs.getString("wifi_ssid", secrets::WIFI_SSID);
    out.wifiPass = prefs.getString("wifi_pass", secrets::WIFI_PASS);
    out.haUrl = prefs.getString("ha_url", secrets::HA_ENDPOINT_URL);
    out.haBearerToken = prefs.getString("ha_token", secrets::HA_BEARER_TOKEN);
    out.haWebhookId = prefs.getString("ha_hook", secrets::HA_WEBHOOK_ID);
    out.allowedPhone = prefs.getString("phone", secrets::ALLOWED_PHONE);
    out.gprsApn = prefs.getString("apn", secrets::GPRS_APN);
    out.otaBaseUrl = prefs.getString("ota_url", secrets::OTA_BASE_URL);
    out.otaChannel = prefs.getString("ota_ch", "main");
    if (!ota::isValidChannel(out.otaChannel.c_str())) {
        out.otaChannel = "main";
    }
    out.otaToken = prefs.getString("ota_tok", "");
    out.wbusMode = prefs.getString("wbus_mode", compiledWbusMode());
    if (!isValidWbusMode(out.wbusMode)) {
        out.wbusMode = "diag";
    }
    out.defaultHeatMin = prefs.getUChar("heat_min", config::DEFAULT_HEAT_MINUTES);
    if (out.defaultHeatMin < 5 || out.defaultHeatMin > 60) {
        out.defaultHeatMin = config::DEFAULT_HEAT_MINUTES;
    }
    out.wifiEnabled = prefs.getBool("wifi_en", true);

    prefs.end();

    // If NVS was empty and compiled-in secrets.h provided real settings,
    // persist them to NVS once so subsequent CI-built OTA updates keep them.
    if (needsSeed &&
        (out.wifiSsid.length() > 0 || out.haUrl.length() > 0 || out.haWebhookId.length() > 0)) {
        save(out);
        Serial.println("[CFG] Seeded empty NVS from compiled secrets.h defaults (safe for CI OTA).");
    }
}

void ConfigStore::save(const RuntimeConfig& cfg) {
    Preferences prefs;
    prefs.begin(NVS_NS, false);

    prefs.putString("dev_id", cfg.deviceId.length() ? cfg.deviceId : "hehkubus");
    prefs.putString("wifi_ssid", cfg.wifiSsid);
    prefs.putString("wifi_pass", cfg.wifiPass);
    prefs.putString("ha_url", cfg.haUrl);
    prefs.putString("ha_token", cfg.haBearerToken);
    prefs.putString("ha_hook", cfg.haWebhookId);
    prefs.putString("phone", cfg.allowedPhone);
    prefs.putString("apn", cfg.gprsApn);
    prefs.putString("ota_url", cfg.otaBaseUrl);
    prefs.putString("ota_ch", ota::isValidChannel(cfg.otaChannel.c_str()) ? cfg.otaChannel : "main");
    prefs.putString("ota_tok", cfg.otaToken);
    prefs.putString("wbus_mode", isValidWbusMode(cfg.wbusMode) ? cfg.wbusMode : "diag");
    prefs.putUChar("heat_min", cfg.defaultHeatMin);
    prefs.putBool("wifi_en", cfg.wifiEnabled);

    prefs.end();
    Serial.println("[CFG] Saved to NVS (persists across USB flash & OTA).");
}

bool ConfigStore::setKey(RuntimeConfig& cfg, const String& key, const String& value) {
    if (key == "device_id" || key == "dev_id") {
        cfg.deviceId = value;
    } else if (key == "wifi_ssid") {
        cfg.wifiSsid = value;
    } else if (key == "wifi_pass") {
        cfg.wifiPass = value;
    } else if (key == "ha_url") {
        cfg.haUrl = value;
    } else if (key == "ha_token") {
        cfg.haBearerToken = value;
    } else if (key == "ha_webhook" || key == "ha_hook") {
        cfg.haWebhookId = value;
    } else if (key == "phone") {
        cfg.allowedPhone = value;
    } else if (key == "apn") {
        cfg.gprsApn = value;
    } else if (key == "ota_url") {
        cfg.otaBaseUrl = value;
    } else if (key == "ota_channel" || key == "ota_ch") {
        if (!ota::isValidChannel(value.c_str())) {
            Serial.println("[CFG] Invalid ota_channel (must be 'main' or 'test')");
            return false;
        }
        cfg.otaChannel = value;
    } else if (key == "ota_token") {
        cfg.otaToken = value;
    } else if (key == "wbus_mode") {
        if (!isValidWbusMode(value)) {
            Serial.println("[CFG] Invalid wbus_mode (must be 'diag', 'telestart', 't91_analog_hold', or 't91_analog_pulse')");
            return false;
        }
        cfg.wbusMode = value;
    } else if (key == "heat_min") {
        const int v = value.toInt();
        if (v < 5 || v > 60) {
            Serial.println("[CFG] heat_min must be 5..60");
            return false;
        }
        cfg.defaultHeatMin = static_cast<uint8_t>(v);
    } else if (key == "wifi_en") {
        cfg.wifiEnabled = (value == "1" || value == "true" || value == "on");
    } else {
        return false;
    }

    save(cfg);
    return true;
}

void ConfigStore::reset(RuntimeConfig& out) {
    Preferences prefs;
    prefs.begin(NVS_NS, false);
    prefs.clear();
    prefs.end();
    Serial.println("[CFG] Cleared NVS -> reloaded compiled defaults.");
    load(out);
}

void ConfigStore::printMasked(const RuntimeConfig& cfg) const {
    Serial.println("\n--- Persistent NVS Config (HehkuBus) ---");
    Serial.printf("  fw_version  : %s\n", config::FW_VERSION);
    Serial.printf("  device_id   : %s (sensor.%s_command)\n", cfg.deviceId.c_str(), cfg.deviceId.c_str());
    Serial.printf("  wifi_ssid   : %s\n", cfg.wifiSsid.length() ? cfg.wifiSsid.c_str() : "(empty)");
    Serial.printf("  wifi_pass   : %s\n", maskSecret(cfg.wifiPass).c_str());
    Serial.printf("  wifi_en     : %s\n", cfg.wifiEnabled ? "on" : "off");
    Serial.printf("  ha_url      : %s\n", cfg.haUrl.length() ? cfg.haUrl.c_str() : "(empty)");
    Serial.printf("  ha_token    : %s\n", maskSecret(cfg.haBearerToken).c_str());
    Serial.printf("  ha_webhook  : %s\n", maskSecret(cfg.haWebhookId).c_str());
    Serial.printf("  phone       : %s\n", cfg.allowedPhone.length() ? cfg.allowedPhone.c_str() : "(empty)");
    Serial.printf("  apn         : %s\n", cfg.gprsApn.c_str());
    Serial.printf("  heat_min    : %u\n", static_cast<unsigned>(cfg.defaultHeatMin));
    Serial.printf("  ota_channel : %s\n", cfg.otaChannel.c_str());
    Serial.printf("  ota_url     : %s\n", cfg.otaBaseUrl.length() ? cfg.otaBaseUrl.c_str() : "(empty)");
    Serial.printf("  ota_token   : %s\n", maskSecret(cfg.otaToken).c_str());
    Serial.printf("  wbus_mode   : %s\n", cfg.wbusMode.c_str());
    Serial.println("  Edit: set <key> <value> | cfg reset | portal");
    Serial.println("----------------------------------------");
}

void ConfigStore::runSetupPortal(RuntimeConfig& cfg, uint32_t timeoutMs) {
    Serial.println("\n[PORTAL] Starting Wi-Fi AP 'HehkuBus-Setup' (open http://192.168.4.1) ...");
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_AP);
    WiFi.softAP("HehkuBus-Setup");
    delay(200);
    Serial.printf("[PORTAL] AP IP: %s (timeout %lu s)\n",
                  WiFi.softAPIP().toString().c_str(),
                  static_cast<unsigned long>(timeoutMs / 1000UL));

    WebServer server(80);
    bool saved = false;

    server.on("/", HTTP_GET, [&]() {
        String html;
        html.reserve(2400);
        html += "<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>";
        html += "<title>HehkuBus Setup</title><style>";
        html += "body{font-family:sans-serif;max-width:460px;margin:16px auto;padding:0 12px;background:#111;color:#eee}";
        html += "label{display:block;margin-top:10px;font-size:14px;color:#aaa}";
        html += "input,select{width:100%;padding:8px;margin-top:4px;box-sizing:border-box;background:#222;color:#fff;border:1px solid #444;border-radius:6px}";
        html += ".pw{display:flex;gap:6px;align-items:center}.pw input{flex:1}.eye{width:auto;margin-top:4px;padding:8px 10px;background:#333;font-size:14px}";
        html += "button{margin-top:18px;width:100%;padding:12px;background:#ff7a18;color:#fff;border:0;border-radius:8px;font-size:16px;font-weight:bold}";
        html += "</style></head><body><h2>HehkuBus Setup (v";
        html += config::FW_VERSION;
        html += ")</h2><form method='POST' action='/save'>";

        auto addField = [&](const char* label, const char* name, const String& val, const char* type = "text") {
            html += "<label>";
            html += label;
            if (strcmp(type, "password") == 0) {
                html += "<div class='pw'><input id='f_";
                html += name;
                html += "' type='password' name='";
                html += name;
                html += "' value='";
                html += htmlEscape(val);
                html += "'><button type='button' class='eye' onclick=\"var e=document.getElementById('f_";
                html += name;
                html += "');e.type=e.type==='password'?'text':'password'\">Show</button></div></label>";
            } else {
                html += "<input type='";
                html += type;
                html += "' name='";
                html += name;
                html += "' value='";
                html += htmlEscape(val);
                html += "'></label>";
            }
        };

        addField("Device ID (multi-car slug, e.g. hehkubus / caddy)", "dev_id", cfg.deviceId);
        addField("Wi-Fi SSID", "wifi_ssid", cfg.wifiSsid);
        addField("Wi-Fi Password (leave unchanged to keep)", "wifi_pass", "", "password");
        addField("Home Assistant URL", "ha_url", cfg.haUrl);
        addField("HA Bearer Token (leave blank to keep)", "ha_token", "", "password");
        addField("HA Webhook ID (leave blank to keep)", "ha_hook", "", "password");
        addField("Allowed Phone(s) (comma-separated, e.g. +35850...,+35840...)", "phone", cfg.allowedPhone);
        addField("GPRS APN", "apn", cfg.gprsApn);
        addField("Default Heat Duration (5-60 min)", "heat_min", String(cfg.defaultHeatMin), "number");

        html += "<label title='W-Bus modes: diag (0xF4, stock coding 0030012) or telestart (0x24, coding 0031012). Analog T91/T100HTM modes: t91_analog_hold (+12V continuous) or t91_analog_pulse (+12V 500ms toggle) via Pin 4 MOSFET.'>Heater Control Mode<select name='wbus_mode'>";
        html += String("<option value='diag'") + (cfg.wbusMode == "diag" ? " selected" : "") + ">diag (0xF4) - W-Bus default, stock VW coding 0030012</option>";
        html += String("<option value='telestart'") + (cfg.wbusMode == "telestart" ? " selected" : "") + ">telestart (0x24) - W-Bus VW coding 0031012 (Dash LED + Stop)</option>";
        html += String("<option value='t91_analog_hold'") + (cfg.wbusMode == "t91_analog_hold" ? " selected" : "") + ">t91_analog_hold - Telestart T91/T100HTM (+12V hold on Pin 4)</option>";
        html += String("<option value='t91_analog_pulse'") + (cfg.wbusMode == "t91_analog_pulse" ? " selected" : "") + ">t91_analog_pulse - Telestart T91/T100HTM (+12V 500ms pulse on Pin 4)</option>";
        html += "</select></label>";
        html += "<div style='font-size:12px;color:#888;margin-top:4px;line-height:1.4'>";
        html += "<b>diag (0xF4):</b> Default W-Bus mode; works with stock coding <code>0030012</code> (dash LED stays off).<br>";
        html += "<b>telestart (0x24):</b> W-Bus with dash LED &amp; Stop button. Requires VCDS Module 18 coding <code>0031012</code> ";
        html += "(harmless Priority-6 fault <code>02245 - RF Remote Control No Signal</code> will be stored - safe to ignore).<br>";
        html += "<b>t91_analog_hold / t91_analog_pulse:</b> For LIN-bus heaters with factory Telestart T91/T100HTM receiver (e.g. MQB). ";
        html += "Drives isolated +12V MOSFET to T91 Pin 4 and reads optional Pin 3 status optocoupler.</div>";

        html += "<label>OTA Channel<select name='ota_ch'>";
        html += String("<option value='main'") + (cfg.otaChannel == "main" ? " selected" : "") + ">main (stable)</option>";
        html += String("<option value='test'") + (cfg.otaChannel == "test" ? " selected" : "") + ">test (beta)</option>";
        html += "</select></label>";

        addField("OTA Manifest Base URL (GitHub Releases)", "ota_url", cfg.otaBaseUrl);
        addField("OTA Token (private repo only; blank to keep)", "ota_tok", "", "password");

        html += "<button type='submit'>Save & Reboot</button></form>";
        html += "<hr style='border-color:#333;margin:20px 0'>";
        html += "<h3>Backup / Clone Config (JSON)</h3>";
        html += "<a href='/export' style='display:block;text-align:center;padding:10px;background:#2b6cb0;color:#fff;text-decoration:none;border-radius:8px;font-weight:bold'>Export hehkubus-config.json</a>";
        html += "<form method='POST' action='/import' style='margin-top:12px'>";
        html += "<label>Paste JSON to Import<textarea name='json' rows='6' style='width:100%;padding:8px;margin-top:4px;box-sizing:border-box;background:#222;color:#fff;border:1px solid #444;border-radius:6px' placeholder='{\"device_id\":\"hehkubus\",...}'></textarea></label>";
        html += "<button type='submit' style='background:#2f855a'>Import JSON & Reboot</button></form>";
        html += "<hr style='border-color:#333;margin:20px 0'>";
        html += "<h3>Local Firmware Update (.bin)</h3>";
        html += "<form method='POST' action='/update' enctype='multipart/form-data'>";
        html += "<input type='file' name='firmware' accept='.bin' required>";
        html += "<button type='submit' style='background:#805ad5'>Upload & Flash Firmware</button></form></body></html>";
        server.send(200, "text/html; charset=utf-8", html);
    });

    server.on(
        "/update",
        HTTP_POST,
        [&]() {
            const bool ok = !Update.hasError();
            server.send(ok ? 200 : 500,
                        "text/html",
                        ok ? "<h2>Firmware Flashed! Rebooting HehkuBus...</h2>"
                           : String("<h2>Flash Failed: ") + Update.errorString() + "</h2><a href='/'>Back</a>");
            if (ok) {
                saved = true;
            }
        },
        [&]() {
            HTTPUpload& upload = server.upload();
            if (upload.status == UPLOAD_FILE_START) {
                Serial.printf("[PORTAL] Local OTA upload start: %s\n", upload.filename.c_str());
                if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
                    Serial.printf("[PORTAL] Update.begin error: %s\n", Update.errorString());
                }
            } else if (upload.status == UPLOAD_FILE_WRITE) {
                if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
                    Serial.printf("[PORTAL] Update.write error: %s\n", Update.errorString());
                }
            } else if (upload.status == UPLOAD_FILE_END) {
                if (Update.end(true)) {
                    Serial.printf("[PORTAL] Local OTA success (%u bytes)!\n",
                                  static_cast<unsigned>(upload.totalSize));
                } else {
                    Serial.printf("[PORTAL] Update.end error: %s\n", Update.errorString());
                }
            }
        });

    server.on("/export", HTTP_GET, [&]() {
        server.sendHeader("Content-Disposition", "attachment; filename=\"hehkubus-config.json\"");
        server.send(200, "application/json", buildConfigJson(cfg));
    });

    server.on("/import", HTTP_POST, [&]() {
        const String body = server.hasArg("json") ? server.arg("json") : server.arg("plain");
        if (body.length() < 2) {
            server.send(400, "text/html", "<h3>Empty JSON payload</h3><a href='/'>Back</a>");
            return;
        }
        String v;
        if (extractJsonField(body, "device_id", v) && v.length() > 0) cfg.deviceId = v;
        if (extractJsonField(body, "wifi_ssid", v)) cfg.wifiSsid = v;
        if (extractJsonField(body, "wifi_pass", v) && v.length() > 0) cfg.wifiPass = v;
        if (extractJsonField(body, "ha_url", v)) cfg.haUrl = v;
        if (extractJsonField(body, "ha_token", v) && v.length() > 0) cfg.haBearerToken = v;
        if (extractJsonField(body, "ha_webhook", v) && v.length() > 0) cfg.haWebhookId = v;
        if (extractJsonField(body, "phone", v)) cfg.allowedPhone = v;
        if (extractJsonField(body, "apn", v) && v.length() > 0) cfg.gprsApn = v;
        if (extractJsonField(body, "heat_min", v)) {
            const int m = v.toInt();
            if (m >= 5 && m <= 60) cfg.defaultHeatMin = static_cast<uint8_t>(m);
        }
        if (extractJsonField(body, "ota_channel", v) && ota::isValidChannel(v.c_str())) cfg.otaChannel = v;
        if (extractJsonField(body, "ota_url", v)) cfg.otaBaseUrl = v;
        if (extractJsonField(body, "ota_token", v) && v.length() > 0) cfg.otaToken = v;
        if (extractJsonField(body, "wbus_mode", v) && isValidWbusMode(v)) cfg.wbusMode = v;

        save(cfg);
        server.send(200, "text/html", "<h2>Config Imported! Rebooting HehkuBus...</h2>");
        saved = true;
    });

    server.on("/save", HTTP_POST, [&]() {
        if (server.hasArg("dev_id") && server.arg("dev_id").length() > 0) cfg.deviceId = server.arg("dev_id");
        if (server.hasArg("wifi_ssid")) cfg.wifiSsid = server.arg("wifi_ssid");
        if (server.hasArg("wifi_pass") && server.arg("wifi_pass").length() > 0) cfg.wifiPass = server.arg("wifi_pass");
        if (server.hasArg("ha_url")) cfg.haUrl = server.arg("ha_url");
        if (server.hasArg("ha_token") && server.arg("ha_token").length() > 0) cfg.haBearerToken = server.arg("ha_token");
        if (server.hasArg("ha_hook") && server.arg("ha_hook").length() > 0) cfg.haWebhookId = server.arg("ha_hook");
        if (server.hasArg("phone")) cfg.allowedPhone = server.arg("phone");
        if (server.hasArg("apn")) cfg.gprsApn = server.arg("apn");
        if (server.hasArg("heat_min")) {
            const int v = server.arg("heat_min").toInt();
            if (v >= 5 && v <= 60) cfg.defaultHeatMin = static_cast<uint8_t>(v);
        }
        if (server.hasArg("ota_ch") && ota::isValidChannel(server.arg("ota_ch").c_str())) {
            cfg.otaChannel = server.arg("ota_ch");
        }
        if (server.hasArg("ota_url")) cfg.otaBaseUrl = server.arg("ota_url");
        if (server.hasArg("ota_tok") && server.arg("ota_tok").length() > 0) cfg.otaToken = server.arg("ota_tok");
        if (server.hasArg("wbus_mode") && isValidWbusMode(server.arg("wbus_mode"))) {
            cfg.wbusMode = server.arg("wbus_mode");
        }

        save(cfg);
        server.send(200, "text/html", "<h2>Saved! Rebooting HehkuBus...</h2>");
        saved = true;
    });

    server.begin();
    const uint32_t startMs = millis();
    while (!saved && (millis() - startMs) < timeoutMs) {
        server.handleClient();
        delay(5);
    }

    server.stop();
    WiFi.softAPdisconnect(true);
    if (saved) {
        delay(600);
        ESP.restart();
    } else {
        Serial.println("[PORTAL] Timed out without saving.");
    }
}
