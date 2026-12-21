#include <Arduino.h>

#include "config.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.h.example"
#endif
#include "ha_proto.h"
#include "net_client.h"
#include "power_mgr.h"
#include "sim808_client.h"
#include "wbus_proto.h"
#include "wbus_transport.h"

namespace {

HardwareSerial SimSerial(0);
Sim808Client sim808(SimSerial,
                    config::PIN_SIM_TX,
                    config::PIN_SIM_RX,
                    config::PIN_SIM_SLEEP,
                    secrets::ALLOWED_PHONE,
                    secrets::GPRS_APN);

NetClient netClient(sim808,
                    secrets::WIFI_SSID,
                    secrets::WIFI_PASS,
                    secrets::HA_ENDPOINT_URL,
                    secrets::HA_BEARER_TOKEN,
                    secrets::HA_WEBHOOK_ID);

HardwareSerial WBusSerial(1);
WBusTransport wbusBus(WBusSerial,
                      config::PIN_WBUS_TX,
                      config::PIN_WBUS_RX,
                      config::PIN_WBUS_SLP);

// Heating state
bool heatingActive = false;
bool serialOverride = false;
uint8_t targetMinutes = config::DEFAULT_HEAT_MINUTES;
uint32_t heatStartMs = 0;
uint32_t lastKeepAliveMs = 0;
uint32_t lastHaReportMs = 0;
uint8_t consecutiveStopReads = 0;
uint32_t nextSleepSec = config::DEFAULT_SLEEP_SEC;
bool autoSleepActive = config::AUTO_DEEP_SLEEP;
uint32_t wakeListenUntilMs = 0;

// Trigger pin debounce state (active-LOW: shorted to GND = ON)
bool lastRawTrigger = false;
bool stableTrigger = false;
uint32_t lastTriggerChangeMs = 0;

// Serial input buffer
String serialLine;

void setHeatLed(bool on) {
    // ESP32-C3 onboard blue LED on GPIO 8 is active-HIGH on this board
    digitalWrite(config::PIN_STATUS_LED, on ? HIGH : LOW);
}

void printBanner() {
    Serial.println();
    Serial.println("==========================================");
    Serial.println("  HehkuBus — Phase 2 Hybrid Controller");
    Serial.println("==========================================");
    Serial.printf("Wake:      %s\n", power::wakeReasonName());
    Serial.printf("W-Bus:     TX=GPIO%d RX=GPIO%d SLP=GPIO%d\n",
                  config::PIN_WBUS_TX, config::PIN_WBUS_RX, config::PIN_WBUS_SLP);
    Serial.printf("SIM808:    TX=GPIO%d RX=GPIO%d SLEEP=GPIO%d\n",
                  config::PIN_SIM_TX, config::PIN_SIM_RX, config::PIN_SIM_SLEEP);
    Serial.printf("Trigger:   GPIO %d (short=Heat ON) | LED: GPIO %d\n",
                  config::PIN_TRIGGER, config::PIN_STATUS_LED);
    Serial.printf("Sim Mode:  %s\n", wbusBus.isSimulationMode() ? "ON (virtual heater)" : "OFF (real bus)");
    Serial.println("W-Bus:     ping | start [min] | stop | status | sim on|off");
    Serial.println("SIM808:    gsm | gsm init | gsm net | gsm sms [msg] | gsm sleep | gsm wake | gsm at <cmd>");
    Serial.println("Phase 2:   wifi | wifi on|off | ha | sleep [sec]");
    Serial.println("==========================================");
}

ha::Telemetry collectTelemetry(const char* wakeReason) {
    ha::Telemetry t;
    t.heatingActive = heatingActive;
    t.wakeReason = wakeReason;

    wbus::Frame reply;
    if (wbusBus.readSensor(wbus::SENSOR_BASIC, reply)) {
        const wbus::BasicSensors s = wbus::decodeBasicSensors(reply);
        if (s.valid) {
            t.coolantTempC = s.coolantTempC;
            t.hasCoolant = true;
            t.batteryMv = s.voltageMv;
            t.flame = s.flameDetected;
        }
    }

    if (wbusBus.readSensor(wbus::SENSOR_OP_STATE, reply)) {
        if (reply.valid && reply.command == (wbus::CMD_READ_SENSOR | 0x80) &&
            reply.payloadLen >= 2 && reply.payload[0] == wbus::SENSOR_OP_STATE) {
            t.opState = reply.payload[1];
        }
    }

    return t;
}

void logTelemetry() {
    const ha::Telemetry t = collectTelemetry("manual");
    if (t.hasCoolant) {
        Serial.printf("[TELEMETRY] Coolant: %d C | Battery: %.2f V | Flame: %s | State: 0x%02X (%s)\n",
                      static_cast<int>(t.coolantTempC),
                      t.batteryMv / 1000.0f,
                      t.flame ? "ON" : "OFF",
                      t.opState,
                      wbus::operatingStateName(t.opState));
    } else {
        Serial.printf("[TELEMETRY] No W-Bus sensor reply (State: 0x%02X)\n", t.opState);
    }
}

void beginHeating(uint8_t minutes) {
    targetMinutes = minutes;
    heatingActive = true;
    heatStartMs = millis();
    consecutiveStopReads = 0;
    setHeatLed(true);
    Serial.printf("\n[CTRL] >>> STARTING PARKING HEAT (%u min) <<<\n",
                  static_cast<unsigned>(targetMinutes));

    wbusBus.setTransceiverActive(true);
    wbusBus.sendWakeBreak();

    wbus::Frame reply;
    const bool ok = wbusBus.startParkingHeat(targetMinutes, reply);
    if (ok && reply.command == (wbus::CMD_PARKING_HEAT | 0x80)) {
        Serial.println("[CTRL] Heater ACKed Parking Heat (0xA1)!");
    } else {
        Serial.println("[CTRL] No 0xA1 ACK yet (will continue sending 0x44 keep-alive every 10s)");
    }

    lastKeepAliveMs = millis();
    lastHaReportMs = lastKeepAliveMs;
}

void endHeating(bool sendStopFrame = true) {
    heatingActive = false;
    serialOverride = false;
    consecutiveStopReads = 0;
    setHeatLed(false);

    if (sendStopFrame) {
        Serial.println("\n[CTRL] >>> STOPPING HEATER (0x10) <<<");
        wbus::Frame reply;
        const bool ok = wbusBus.stopHeater(reply);
        if (ok && reply.command == (wbus::CMD_STOP | 0x80)) {
            Serial.println("[CTRL] Heater ACKed Stop (0x90)!");
        }
    } else {
        Serial.println("\n[CTRL] >>> Heater stopped externally / fault detected — ceasing keep-alives <<<");
    }

    wbusBus.setTransceiverActive(false);
    Serial.println("[CTRL] Transceiver SLP LOW (idle)");
}

void pollHaAndAct(const char* wakeReason) {
    const ha::Telemetry t = collectTelemetry(wakeReason);
    ha::Reply reply;
    String netUsed;
    if (!netClient.pollHomeAssistant(t, reply, &netUsed)) {
        return;
    }

    Serial.printf("[HA] Command via %s: cmd=%u duration=%u sleep_sec=%u\n",
                  netUsed.c_str(),
                  static_cast<unsigned>(reply.cmd),
                  static_cast<unsigned>(reply.durationMin),
                  static_cast<unsigned>(reply.sleepSec));
    nextSleepSec = reply.sleepSec;

    if (reply.cmd == ha::Command::Start && !heatingActive) {
        serialOverride = true;
        beginHeating(reply.durationMin);
        netClient.pushTelemetry(collectTelemetry("state_change"));
    } else if (reply.cmd == ha::Command::Stop && heatingActive) {
        endHeating(true);
        netClient.pushTelemetry(collectTelemetry("state_change"));
    }
}

void onWhitelistedCall(const char* callerNumber) {
    Serial.printf("[CTRL] 0 EUR call wake from %s -> polling Home Assistant...\n", callerNumber);
    pollHaAndAct("call");
}

void onWhitelistedSms(const char* senderNumber, const modem::SmsCommand& cmd, const char* rawBody) {
    String reply;
    switch (cmd.action) {
        case modem::SmsAction::Start:
            serialOverride = true;
            beginHeating(cmd.durationMin);
            reply = "HehkuBus: Heating STARTED (" + String(cmd.durationMin) + " min)";
            sim808.sendSms(senderNumber, reply.c_str());
            netClient.pushTelemetry(collectTelemetry("sms"));
            return;

        case modem::SmsAction::Stop:
            endHeating(true);
            reply = "HehkuBus: Heating STOPPED";
            sim808.sendSms(senderNumber, reply.c_str());
            netClient.pushTelemetry(collectTelemetry("sms"));
            return;

        case modem::SmsAction::Status: {
            const ha::Telemetry t = collectTelemetry("sms");
            if (t.hasCoolant) {
                reply = "HehkuBus: HEAT=" + String(heatingActive ? "ON" : "OFF") +
                        " Coolant=" + String(t.coolantTempC) + "C" +
                        " Batt=" + String(t.batteryMv / 1000.0f, 1) + "V" +
                        " State=" + String(wbus::operatingStateName(t.opState));
            } else {
                reply = "HehkuBus: HEAT=" + String(heatingActive ? "ON" : "OFF") +
                        " WBus=offline | " + sim808.queryQuickHealth();
            }
            break;
        }

        case modem::SmsAction::Ping:
            reply = "HehkuBus OK! " + sim808.queryQuickHealth();
            break;

        case modem::SmsAction::Sync:
            pollHaAndAct("sms");
            reply = "HehkuBus HA synced! HEAT=" + String(heatingActive ? "ON" : "OFF");
            break;

        case modem::SmsAction::Help:
            reply = "HehkuBus: 1/ON [min]=Start | 0/OFF=Stop | S=Status | P=Ping | HA=Sync | ?=Help";
            break;

        default:
            Serial.printf("[CTRL] Unknown SMS command: '%s'\n", rawBody);
            reply = "Unknown cmd. Text ? for help (1/ON, 0/OFF, S, P, HA)";
            break;
    }

    if (reply.length() > 140) {
        reply = reply.substring(0, 140);
    }
    sim808.sendSms(senderNumber, reply.c_str());
}

void handleSerialCommand(String cmd) {
    cmd.trim();
    if (cmd.length() == 0) {
        return;
    }
    // Any interactive USB console command pauses auto-sleep for this session
    autoSleepActive = false;

    if (cmd == "help" || cmd == "?") {
        printBanner();
    } else if (cmd == "ping") {
        Serial.println("\n[TEST] Pinging Webasto (wake break + sensor 0x05 read)...");
        wbusBus.setTransceiverActive(true);
        wbusBus.sendWakeBreak();
        logTelemetry();
        if (!heatingActive) {
            wbusBus.setTransceiverActive(false);
        }
    } else if (cmd == "status") {
        Serial.printf("\n[STATUS] Heating: %s | Target: %u min | Trigger GPIO %d: %s | Sim: %s\n",
                      heatingActive ? "ACTIVE" : "IDLE",
                      static_cast<unsigned>(targetMinutes),
                      config::PIN_TRIGGER,
                      digitalRead(config::PIN_TRIGGER) == LOW ? "SHORTED (ON)" : "OPEN (OFF)",
                      wbusBus.isSimulationMode() ? "ON" : "OFF");
        wbusBus.setTransceiverActive(true);
        logTelemetry();
        if (!heatingActive) {
            wbusBus.setTransceiverActive(false);
        }
    } else if (cmd == "sim on") {
        wbusBus.setSimulationMode(true);
        Serial.println("\n[SIM] Virtual Webasto simulator ENABLED.");
    } else if (cmd == "sim off") {
        wbusBus.setSimulationMode(false);
        Serial.println("\n[SIM] Virtual Webasto simulator DISABLED (real W-Bus active).");
    } else if (cmd == "start" || cmd.startsWith("start ")) {
        uint8_t mins = config::DEFAULT_HEAT_MINUTES;
        if (cmd.startsWith("start ")) {
            const int parsed = cmd.substring(6).toInt();
            if (parsed >= 1 && parsed <= 60) {
                mins = static_cast<uint8_t>(parsed);
            }
        }
        serialOverride = true;
        beginHeating(mins);
    } else if (cmd == "stop") {
        endHeating(true);
    } else if (cmd == "gsm") {
        sim808.printStatus();
    } else if (cmd == "gsm init") {
        sim808.begin();
    } else if (cmd == "gsm sleep") {
        Serial.printf("[GSM] Bench test: AT+CSCLK=1 + GPIO %d HIGH -> BK-808 PIN0 SLEEP (mutes TXD wake!)\n",
                      config::PIN_SIM_SLEEP);
        sim808.sendRawAt("AT+CSCLK=1", 1000);
        gpio_hold_dis(static_cast<gpio_num_t>(config::PIN_SIM_SLEEP));
        pinMode(config::PIN_SIM_SLEEP, OUTPUT);
        digitalWrite(config::PIN_SIM_SLEEP, HIGH);
    } else if (cmd == "gsm wake") {
        Serial.printf("[GSM] Waking SIM808 (GPIO %d LOW -> BK-808 PIN0 SLEEP)...\n",
                      config::PIN_SIM_SLEEP);
        sim808.setSleep(false);
        sim808.begin();
    } else if (cmd == "gsm net") {
        sim808.testInternet();
    } else if (cmd == "gsm sms" || cmd.startsWith("gsm sms ")) {
        String msg = "HehkuBus bench SMS test OK!";
        if (cmd.startsWith("gsm sms ")) {
            msg = cmd.substring(8);
            msg.trim();
        }
        sim808.sendSms(secrets::ALLOWED_PHONE, msg.c_str());
    } else if (cmd.startsWith("gsm at ")) {
        String atCmd = cmd.substring(7);
        atCmd.trim();
        sim808.sendRawAt(atCmd.c_str(), 2000);
    } else if (cmd == "wifi") {
        netClient.testWifi();
    } else if (cmd == "wifi off") {
        netClient.setWifiEnabled(false);
        Serial.println("[NET] Home Wi-Fi DISABLED (forcing 2G PPPoS fallback)");
    } else if (cmd == "wifi on") {
        netClient.setWifiEnabled(true);
        Serial.println("[NET] Home Wi-Fi ENABLED");
    } else if (cmd == "ha") {
        pollHaAndAct("manual");
    } else if (cmd == "sleep" || cmd.startsWith("sleep ")) {
        uint32_t sec = 60;
        if (cmd.startsWith("sleep ")) {
            const long parsed = cmd.substring(6).toInt();
            if (parsed >= 60) {
                sec = static_cast<uint32_t>(parsed);
            }
        }
        if (heatingActive) {
            endHeating(true);
        }
        wbusBus.setTransceiverActive(false);
        sim808.setSleep(true);
        SimSerial.end();
        power::enterDeepSleep(sec, config::PIN_SIM_RX);
    } else {
        Serial.printf("[CMD] Unknown command: '%s' (type 'help')\n", cmd.c_str());
    }
}

void pollSerialConsole() {
    while (Serial.available() > 0) {
        const char c = static_cast<char>(Serial.read());
        if (c == '\r' || c == '\n') {
            if (serialLine.length() > 0) {
                handleSerialCommand(serialLine);
                serialLine = "";
            }
        } else if (serialLine.length() < 96) {
            serialLine += c;
        }
    }
}

void pollTriggerPin() {
    const bool rawPressed = (digitalRead(config::PIN_TRIGGER) == LOW);
    const uint32_t now = millis();

    if (rawPressed != lastRawTrigger) {
        lastRawTrigger = rawPressed;
        lastTriggerChangeMs = now;
    }

    if ((now - lastTriggerChangeMs) >= config::TRIGGER_DEBOUNCE_MS &&
        rawPressed != stableTrigger) {
        stableTrigger = rawPressed;
        Serial.printf("[TRIG] GPIO %d -> %s\n",
                      config::PIN_TRIGGER,
                      stableTrigger ? "SHORTED TO GND (HEAT ON)" : "OPEN (HEAT OFF)");

        if (stableTrigger) {
            serialOverride = false;
            if (!heatingActive) {
                beginHeating(config::DEFAULT_HEAT_MINUTES);
            }
        } else {
            if (heatingActive && !serialOverride) {
                endHeating(true);
            }
        }
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    const uint32_t usbWaitStart = millis();
    while (!Serial && (millis() - usbWaitStart) < 2000) {
        delay(10);
    }

    pinMode(config::PIN_STATUS_LED, OUTPUT);
    setHeatLed(false);
    pinMode(config::PIN_TRIGGER, INPUT_PULLUP);

    wbusBus.begin();
    sim808.setCallCallback(onWhitelistedCall);
    sim808.setSmsCallback(onWhitelistedSms);
    sim808.begin();

    printBanner();

    // Check for any SMS that arrived while ESP32 was waking from deep sleep
    sim808.checkUnreadSms();

    const char* wake = power::wakeReasonName();
    if (strcmp(wake, "timer") == 0) {
        Serial.println("[BOOT] Timer wake -> polling Home Assistant...");
        pollHaAndAct("timer");
        autoSleepActive = true;
    } else if (strcmp(wake, "gpio") == 0) {
        Serial.println("[BOOT] Call/SMS GPIO wake -> checking active call & listening 18s...");
        autoSleepActive = true;
        if (sim808.checkRingingCall()) {
            // Call already caught via AT+CLCC and HA polled; no need to wait 18s
            wakeListenUntilMs = millis();
        } else {
            wakeListenUntilMs = millis() + config::GPIO_WAKE_LISTEN_MS;
        }
    } else if (autoSleepActive) {
        Serial.println("[BOOT] Cold boot (car mode) -> polling HA, then 30s USB grace window before deep sleep...");
        pollHaAndAct("boot");
        wakeListenUntilMs = millis() + config::BOOT_GRACE_MS;
    }

    if (digitalRead(config::PIN_TRIGGER) == LOW) {
        stableTrigger = true;
        lastRawTrigger = true;
        Serial.println("[BOOT] Trigger pin is shorted to GND -> starting heat immediately!");
        beginHeating(config::DEFAULT_HEAT_MINUTES);
    } else if (!autoSleepActive) {
        Serial.println("[BOOT] Idle. Type 'help' for W-Bus, SIM808, Wi-Fi, HA & sleep commands.");
    }
}

void loop() {
    pollSerialConsole();
    pollTriggerPin();
    sim808.poll();

    if (heatingActive) {
        const uint32_t now = millis();

        // Auto-stop when requested duration elapses
        if ((now - heatStartMs) >= (static_cast<uint32_t>(targetMinutes) * 60000UL)) {
            Serial.println("[CTRL] Target heating duration reached.");
            endHeating(true);
            netClient.pushTelemetry(collectTelemetry("timer_done"));
            return;
        }

        // Periodic Home Assistant poll (POST telemetry + GET stop command) every 60s while heating
        if ((now - lastHaReportMs) >= config::HA_ACTIVE_REPORT_MS) {
            lastHaReportMs = now;
            pollHaAndAct("active");
            if (!heatingActive) {
                return;
            }
        }

        if ((now - lastKeepAliveMs) >= config::KEEPALIVE_INTERVAL_MS) {
            lastKeepAliveMs = now;
            wbus::Frame reply;

            // Check W-Bus 0x50 0x07 BEFORE sending 0x44 keep-alive so an external stop
            // (e.g. console button / cooldown / lockout) isn't overridden by keep-alive
            if ((now - heatStartMs) >= 15000UL &&
                wbusBus.readSensor(wbus::SENSOR_OP_STATE, reply) &&
                reply.valid && reply.command == (wbus::CMD_READ_SENSOR | 0x80) &&
                reply.payloadLen >= 2 && reply.payload[0] == wbus::SENSOR_OP_STATE) {
                const uint8_t st = reply.payload[1];
                if (ha::isHeaterStoppedOrFault(st)) {
                    ++consecutiveStopReads;
                    Serial.printf("[CTRL] Heater state 0x%02X (%s) [%u/2]\n",
                                  st, wbus::operatingStateName(st), consecutiveStopReads);
                    if (consecutiveStopReads >= 2) {
                        endHeating(false);
                        netClient.pushTelemetry(collectTelemetry("ext_stop"));
                        return;
                    }
                } else {
                    consecutiveStopReads = 0;
                }
            }

            wbusBus.sendKeepAlive(reply);
        }
    } else if (autoSleepActive && millis() >= wakeListenUntilMs) {
        // Automatic car deep-sleep cycle (after timer wake, GPIO wake window, or finished heating)
        wbusBus.setTransceiverActive(false);
        sim808.setSleep(true);
        SimSerial.end();
        power::enterDeepSleep(nextSleepSec, config::PIN_SIM_RX);
    }

    delay(10);
}
