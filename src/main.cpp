#include <Arduino.h>
#include <driver/gpio.h>

#include "config.h"
#include "config_store.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.h.example"
#endif
#include "ha_proto.h"
#include "heater_ctrl.h"
#include "net_client.h"
#include "ota_updater.h"
#include "power_mgr.h"
#include "modem_client.h"
#include "t91_analog.h"
#include "wbus_proto.h"
#include "wbus_transport.h"

namespace {

ConfigStore configStore;
RuntimeConfig runtimeCfg;

HardwareSerial SimSerial(config::SIM_UART_NUM);
ModemClient sim808(SimSerial,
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

HardwareSerial WBusSerial(config::WBUS_UART_NUM);
WBusTransport wbusBus(WBusSerial,
                      config::PIN_WBUS_TX,
                      config::PIN_WBUS_RX,
                      config::PIN_WBUS_SLP);

bool t91AnalogEnabled = false;
t91::AnalogTriggerLogic t91Logic(t91::TriggerMode::Hold, 500);

bool isT91AnalogMode(const String& mode) {
    return mode == "t91_analog_hold" || mode == "t91_analog_pulse";
}

bool readT91StatusActive() {
    // LTV-817-C #2 pulls PIN_T91_STATUS LOW when T91 Pin 3 outputs +12V (heater running)
    return digitalRead(config::PIN_T91_STATUS) == LOW;
}

void writeT91Output(bool high) {
    const gpio_num_t gpio = static_cast<gpio_num_t>(config::PIN_T91_OUT);
    gpio_hold_dis(gpio);
    pinMode(config::PIN_T91_OUT, OUTPUT);
    digitalWrite(config::PIN_T91_OUT, high ? HIGH : LOW);
}

void holdT91OutputLowForSleep() {
    // Only hold PIN_T91_OUT LOW if it is dedicated (not shared with W-Bus TX) OR T91 analog mode is active
    if (config::PIN_T91_OUT != config::PIN_WBUS_TX || t91AnalogEnabled) {
        writeT91Output(false);
        gpio_hold_en(static_cast<gpio_num_t>(config::PIN_T91_OUT));
    }
}

void applyHeaterControlMode(const String& mode) {
    t91AnalogEnabled = isT91AnalogMode(mode);
    if (t91AnalogEnabled) {
        t91Logic.setMode(mode == "t91_analog_pulse" ? t91::TriggerMode::Pulse : t91::TriggerMode::Hold);
        writeT91Output(false);
        pinMode(config::PIN_T91_STATUS, INPUT_PULLUP);
        // Keep a populated LINTTL3 transceiver asleep (~0 mA) on universal boards
        wbusBus.setTransceiverActive(false);
    } else {
        // Keep dedicated T91 MOSFET output strictly LOW when running in W-Bus mode
        if (config::PIN_T91_OUT != config::PIN_WBUS_TX) {
            writeT91Output(false);
        }
        wbusBus.setTelestartMode(mode == "telestart");
    }
}

void runPendingT91PulseIfAny() {
    // Guarantee exact 500 ms pulse width in Pulse mode so a blocking HTTPS/4G push
    // never stretches the pulse to several seconds and deep sleep never truncates it.
    if (t91AnalogEnabled && t91Logic.mode() == t91::TriggerMode::Pulse && t91Logic.outputHigh()) {
        writeT91Output(true);
        delay(500);
        t91Logic.tick(millis(), readT91StatusActive());
        writeT91Output(t91Logic.outputHigh());
    }
}

// Thin hardware adapters bridging HeaterController -> ESP32 peripherals
class EspWbusAdapter : public ctrl::IWbus {
public:
    void setTransceiverActive(bool active) override {
        if (t91AnalogEnabled) {
            if (!active) {
                t91Logic.tick(millis(), readT91StatusActive());
                writeT91Output(t91Logic.outputHigh());
            }
            return;
        }
        wbusBus.setTransceiverActive(active);
    }

    void sendWakeBreak() override {
        if (t91AnalogEnabled) {
            return;
        }
        wbusBus.sendWakeBreak();
    }

    bool startParkingHeat(uint8_t minutes) override {
        if (t91AnalogEnabled) {
            const bool running = readT91StatusActive();
            Serial.printf("\n[CTRL] >>> STARTING T91 ANALOG HEAT (%s, %u min, pin3=%s) <<<\n",
                          t91Logic.mode() == t91::TriggerMode::Pulse ? "pulse" : "hold",
                          static_cast<unsigned>(minutes),
                          running ? "ON" : "OFF");
            t91Logic.startHeating(millis(), running);
            writeT91Output(t91Logic.outputHigh());
            runPendingT91PulseIfAny();
            return true;
        }
        Serial.printf("\n[CTRL] >>> STARTING PARKING HEAT (%u min) <<<\n", static_cast<unsigned>(minutes));
        wbus::Frame reply;
        const bool ok = wbusBus.startParkingHeat(minutes, reply);
        if (ok && (reply.command == (wbus::CMD_PARKING_HEAT | 0x80) ||
                   reply.command == (wbus::CMD_TELESTART_ON | 0x80))) {
            Serial.printf("[CTRL] Heater ACKed Start (0x%02X)!\n", reply.command);
        } else {
            Serial.println("[CTRL] No 0xA1 ACK yet (will continue sending 0x44 keep-alive every 10s)");
        }
        return ok;
    }

    bool stopHeater() override {
        if (t91AnalogEnabled) {
            const bool running = readT91StatusActive();
            Serial.printf("\n[CTRL] >>> STOPPING T91 ANALOG HEAT (%s, pin3=%s) <<<\n",
                          t91Logic.mode() == t91::TriggerMode::Pulse ? "pulse" : "hold",
                          running ? "ON" : "OFF");
            t91Logic.stopHeating(millis(), running);
            writeT91Output(t91Logic.outputHigh());
            runPendingT91PulseIfAny();
            return true;
        }
        Serial.println("\n[CTRL] >>> STOPPING HEATER (0x10) <<<");
        wbus::Frame reply;
        const bool ok = wbusBus.stopHeater(reply);
        if (ok && reply.command == (wbus::CMD_STOP | 0x80)) {
            Serial.println("[CTRL] Heater ACKed Stop (0x90)!");
        }
        return ok;
    }

    bool sendKeepAlive() override {
        if (t91AnalogEnabled) {
            t91Logic.tick(millis(), readT91StatusActive());
            writeT91Output(t91Logic.outputHigh());
            return true;
        }
        wbus::Frame reply;
        return wbusBus.sendKeepAlive(reply);
    }

    bool readBasicSensors(int16_t* outCoolantC, uint16_t* outBattMv, bool* outFlame) override {
        if (t91AnalogEnabled) {
            return false;  // No W-Bus coolant/voltage telemetry on T91 analog pins
        }
        wbus::Frame reply;
        if (!wbusBus.readSensor(wbus::SENSOR_BASIC, reply)) {
            // Webasto ECU may be asleep on an idle check-in: send wake break and retry once
            wbusBus.sendWakeBreak();
            delay(50);
            if (!wbusBus.readSensor(wbus::SENSOR_BASIC, reply)) {
                return false;
            }
        }
        const wbus::BasicSensors s = wbus::decodeBasicSensors(reply);
        if (!s.valid) {
            return false;
        }
        if (outCoolantC) *outCoolantC = s.coolantTempC;
        if (outBattMv) *outBattMv = s.voltageMv;
        if (outFlame) *outFlame = (s.flameDetected != 0);
        return true;
    }

    bool readOpState(uint8_t* outOpState) override {
        if (t91AnalogEnabled) {
            const bool running = readT91StatusActive();
            t91Logic.tick(millis(), running);
            if (outOpState) {
                *outOpState = t91Logic.syntheticOpState(running);
            }
            return true;
        }
        wbus::Frame reply;
        if (!wbusBus.readSensor(wbus::SENSOR_OP_STATE, reply)) {
            return false;
        }
        if (reply.valid && reply.command == (wbus::CMD_READ_SENSOR | 0x80) &&
            reply.payloadLen >= 2 && reply.payload[0] == wbus::SENSOR_OP_STATE) {
            if (outOpState) *outOpState = reply.payload[1];
            return true;
        }
        return false;
    }

    bool readErrors(uint8_t* outCount,
                    uint8_t* outLatestCode,
                    uint8_t* outCodes = nullptr,
                    uint8_t maxCodes = 0,
                    uint8_t* outCodesLen = nullptr) override {
        if (t91AnalogEnabled) {
            return false;
        }
        wbus::Frame reply;
        if (!wbusBus.readErrors(reply)) {
            return false;
        }
        const wbus::ErrorSummary e = wbus::decodeErrorSummary(reply);
        if (!e.valid) {
            return false;
        }
        if (outCount) *outCount = e.count;
        if (outLatestCode) *outLatestCode = e.latestCode;
        if (outCodes && maxCodes > 0) {
            const uint8_t n = (e.codesLen <= maxCodes) ? e.codesLen : maxCodes;
            for (uint8_t i = 0; i < n; ++i) {
                outCodes[i] = e.codes[i];
            }
            if (outCodesLen) *outCodesLen = n;
        } else if (outCodesLen) {
            *outCodesLen = 0;
        }
        return true;
    }
};

class EspHaAdapter : public ctrl::IHaClient {
public:
    bool pollHomeAssistant(const ha::Telemetry& t, ha::Reply& outReply) override {
        String netUsed;
        if (!netClient.pollHomeAssistant(t, outReply, &netUsed)) {
            return false;
        }
        Serial.printf("[HA] Command via %s: cmd=%u duration=%u sleep_sec=%u\n",
                      netUsed.c_str(),
                      static_cast<unsigned>(outReply.cmd),
                      static_cast<unsigned>(outReply.durationMin),
                      static_cast<unsigned>(outReply.sleepSec));
        return true;
    }

    bool pushTelemetry(const ha::Telemetry& t) override { return netClient.pushTelemetry(t); }

    void onOtaRequested(const char* channel) override {
        Serial.printf("[OTA] Home Assistant requested OTA (channel=%s)\n",
                      channel ? channel : runtimeCfg.otaChannel.c_str());
        ota_updater::checkAndApplyOverWifi(runtimeCfg, channel, false);
    }
};

class EspSmsAdapter : public ctrl::ISmsReply {
public:
    bool sendSms(const char* phone, const char* msg) override { return sim808.sendSms(phone, msg); }
    void queryQuickHealth(char* outBuf, size_t outCap) override {
        const String h = sim808.queryQuickHealth();
        strncpy(outBuf, h.c_str(), outCap - 1);
        outBuf[outCap - 1] = '\0';
    }
};

class EspLedAdapter : public ctrl::IStatusLed {
public:
    void setHeatLed(bool on) override {
        // ESP32-C3 onboard blue LED on GPIO 8 is active-HIGH on this board
        digitalWrite(config::PIN_STATUS_LED, on ? HIGH : LOW);
    }
};

EspWbusAdapter wbusAdapter;
EspHaAdapter haAdapter;
EspSmsAdapter smsAdapter;
EspLedAdapter ledAdapter;

ctrl::Config makeCtrlConfig() {
    ctrl::Config c;
    c.keepAliveIntervalMs = config::KEEPALIVE_INTERVAL_MS;
    c.haActivePollMs = config::HA_ACTIVE_REPORT_MS;
    c.extStopGraceMs = 15000;
    c.defaultHeatMin = config::DEFAULT_HEAT_MINUTES;
    c.defaultSleepSec = config::DEFAULT_SLEEP_SEC;
    c.fwVersion = config::FW_VERSION;
    return c;
}

ctrl::HeaterController controller(wbusAdapter, haAdapter, smsAdapter, ledAdapter, makeCtrlConfig());

bool serialOverride = false;
bool autoSleepActive = config::AUTO_DEEP_SLEEP;
uint32_t wakeListenUntilMs = 0;

// Trigger pin debounce state (active-LOW: shorted to GND = ON)
bool lastRawTrigger = false;
bool stableTrigger = false;
uint32_t lastTriggerChangeMs = 0;

// Serial input buffer
String serialLine;

void printBanner() {
    Serial.println();
    Serial.println("==========================================");
    Serial.printf("  HehkuBus v%s (%s)\n", config::FW_VERSION, ota_updater::targetBoardName());
    Serial.println("==========================================");
    Serial.printf("Wake:      %s | OTA: %s\n", power::wakeReasonName(), runtimeCfg.otaChannel.c_str());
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
    Serial.println("Phase 4:   cfg | set <key> <val> | cfg reset | portal | ota [main|test|force]");
    Serial.println("==========================================");
}

void logTelemetry() {
    const ha::Telemetry t = controller.collectTelemetry("manual");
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

void onWhitelistedCall(const char* callerNumber) {
    Serial.printf("[CTRL] 0 EUR call wake from %s -> polling Home Assistant...\n", callerNumber);
    serialOverride = true;
    controller.onWhitelistedCall(millis());
}

void onWhitelistedSms(const char* senderNumber, const modem::SmsCommand& cmd, const char* rawBody) {
    (void)rawBody;
    if (cmd.action == modem::SmsAction::Start || cmd.action == modem::SmsAction::Sync) {
        serialOverride = true;
    } else if (cmd.action == modem::SmsAction::Stop) {
        serialOverride = false;
    }
    controller.onWhitelistedSms(senderNumber, cmd, millis());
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
        if (!controller.isHeating()) {
            wbusBus.setTransceiverActive(false);
        }
    } else if (cmd == "status") {
        Serial.printf("\n[STATUS] Heating: %s | Target: %u min | Trigger GPIO %d: %s | Sim: %s\n",
                      controller.isHeating() ? "ACTIVE" : "IDLE",
                      static_cast<unsigned>(controller.targetMinutes()),
                      config::PIN_TRIGGER,
                      digitalRead(config::PIN_TRIGGER) == LOW ? "SHORTED (ON)" : "OPEN (OFF)",
                      wbusBus.isSimulationMode() ? "ON" : "OFF");
        wbusBus.setTransceiverActive(true);
        logTelemetry();
        if (!controller.isHeating()) {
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
        controller.beginHeating(mins, millis());
    } else if (cmd == "stop") {
        serialOverride = false;
        controller.endHeating(true);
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
        serialOverride = true;
        controller.pollHaAndAct("manual", millis());
    } else if (cmd == "cfg") {
        configStore.printMasked(runtimeCfg);
    } else if (cmd == "cfg reset") {
        configStore.reset(runtimeCfg);
        sim808.configure(runtimeCfg.allowedPhone.c_str(), runtimeCfg.gprsApn.c_str());
        netClient.configure(runtimeCfg.wifiSsid.c_str(), runtimeCfg.wifiPass.c_str(),
                            runtimeCfg.haUrl.c_str(), runtimeCfg.haBearerToken.c_str(),
                            runtimeCfg.haWebhookId.c_str(), runtimeCfg.deviceId.c_str());
        netClient.setWifiEnabled(runtimeCfg.wifiEnabled);
    } else if (cmd.startsWith("set ")) {
        const String rest = cmd.substring(4);
        const int sp = rest.indexOf(' ');
        if (sp <= 0) {
            Serial.println("[CFG] Usage: set <key> <value> (type 'cfg' to see keys)");
        } else {
            String k = rest.substring(0, sp);
            String v = rest.substring(sp + 1);
            k.trim();
            v.trim();
            if (configStore.setKey(runtimeCfg, k, v)) {
                sim808.configure(runtimeCfg.allowedPhone.c_str(), runtimeCfg.gprsApn.c_str());
                netClient.configure(runtimeCfg.wifiSsid.c_str(), runtimeCfg.wifiPass.c_str(),
                                    runtimeCfg.haUrl.c_str(), runtimeCfg.haBearerToken.c_str(),
                                    runtimeCfg.haWebhookId.c_str(), runtimeCfg.deviceId.c_str());
                netClient.setWifiEnabled(runtimeCfg.wifiEnabled);
                applyHeaterControlMode(runtimeCfg.wbusMode);
            } else {
                Serial.printf("[CFG] Unknown key '%s' (type 'cfg' to see keys)\n", k.c_str());
            }
        }
    } else if (cmd == "portal") {
        configStore.runSetupPortal(runtimeCfg);
    } else if (cmd == "ota" || cmd.startsWith("ota ")) {
        if (cmd == "ota force") {
            ota_updater::checkAndApplyOverWifi(runtimeCfg, nullptr, true);
        } else if (cmd == "ota main") {
            ota_updater::checkAndApplyOverWifi(runtimeCfg, "main", false);
        } else if (cmd == "ota test") {
            ota_updater::checkAndApplyOverWifi(runtimeCfg, "test", false);
        } else {
            ota_updater::checkAndApplyOverWifi(runtimeCfg, nullptr, false);
        }
    } else if (cmd == "sleep" || cmd.startsWith("sleep ")) {
        uint32_t sec = 60;
        if (cmd.startsWith("sleep ")) {
            const long parsed = cmd.substring(6).toInt();
            if (parsed >= 60) {
                sec = static_cast<uint32_t>(parsed);
            }
        }
        if (controller.isHeating()) {
            controller.endHeating(true);
        }
        wbusBus.setTransceiverActive(false);
        holdT91OutputLowForSleep();
        sim808.setSleep(true);
        SimSerial.end();
        power::enterDeepSleep(sec, config::PIN_SIM_WAKE);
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
            // Momentary cabin button press on GPIO 4 -> GND toggles heating ON/OFF
            // (stops any active HA/SMS/manual session, or starts for runtimeCfg.defaultHeatMin).
            serialOverride = false;
            if (controller.isHeating()) {
                controller.endHeating(true);
            } else {
                controller.beginHeating(runtimeCfg.defaultHeatMin, now);
            }
            haAdapter.pushTelemetry(controller.collectTelemetry("manual"));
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

    // Fail-safe: force dedicated T91 MOSFET output LOW immediately on boot
    if (config::PIN_T91_OUT != config::PIN_WBUS_TX) {
        writeT91Output(false);
    }

    pinMode(config::PIN_STATUS_LED, OUTPUT);
    ledAdapter.setHeatLed(false);
    pinMode(config::PIN_TRIGGER, INPUT_PULLUP);
    if (config::PIN_SETUP_BTN != config::PIN_TRIGGER) {
        pinMode(config::PIN_SETUP_BTN, INPUT_PULLUP);
    }

    // Confirm OTA slot healthy (cancels auto-rollback) & load persistent NVS settings
    ota_updater::markBootValid();
    configStore.load(runtimeCfg);
    sim808.configure(runtimeCfg.allowedPhone.c_str(), runtimeCfg.gprsApn.c_str());
    netClient.configure(runtimeCfg.wifiSsid.c_str(), runtimeCfg.wifiPass.c_str(),
                        runtimeCfg.haUrl.c_str(), runtimeCfg.haBearerToken.c_str(),
                        runtimeCfg.haWebhookId.c_str(), runtimeCfg.deviceId.c_str());
    netClient.setWifiEnabled(runtimeCfg.wifiEnabled);
    wbusBus.setTelestartMode(runtimeCfg.wbusMode == "telestart");

    // Deliberate physical entry to Setup AP portal:
    // Hold GPIO 4 -> GND at power-on, OR tap RST and hold onboard BOOT (GPIO 9 on C3 / GPIO 0 on S2) for 3s.
    auto isSetupBtnHeld = []() -> bool {
        return digitalRead(config::PIN_TRIGGER) == LOW ||
               digitalRead(config::PIN_SETUP_BTN) == LOW;
    };
    if (isSetupBtnHeld()) {
        const uint32_t holdStart = millis();
        while (isSetupBtnHeld() && (millis() - holdStart) < 3000UL) {
            delay(20);
        }
        if (isSetupBtnHeld()) {
            Serial.println("[BOOT] Setup button held 3s -> launching HehkuBus-Setup AP portal!");
            ledAdapter.setHeatLed(true);
            configStore.runSetupPortal(runtimeCfg, 300000UL);
            ledAdapter.setHeatLed(false);
        }
    }

    if (!t91AnalogEnabled) {
        wbusBus.begin();
    }
    sim808.setCallCallback(onWhitelistedCall);
    sim808.setSmsCallback(onWhitelistedSms);
    sim808.begin();

    printBanner();

    // Check for any SMS that arrived while ESP32 was waking from deep sleep
    sim808.checkUnreadSms();

    const char* wake = power::wakeReasonName();
    if (strcmp(wake, "timer") == 0) {
        Serial.println("[BOOT] Timer wake -> polling Home Assistant...");
        serialOverride = true;
        controller.pollHaAndAct("timer", millis());
        autoSleepActive = true;
    } else if (strcmp(wake, "gpio") == 0) {
        Serial.println("[BOOT] Call/SMS GPIO wake -> checking active call & listening 18s...");
        autoSleepActive = true;
        if (sim808.checkRingingCall()) {
            wakeListenUntilMs = millis();
        } else {
            wakeListenUntilMs = millis() + config::GPIO_WAKE_LISTEN_MS;
        }
    } else if (autoSleepActive) {
        Serial.println("[BOOT] Cold boot (car mode) -> polling HA, then 30s USB grace window before deep sleep...");
        serialOverride = true;
        controller.pollHaAndAct("boot", millis());
        wakeListenUntilMs = millis() + config::BOOT_GRACE_MS;
    }

    if (digitalRead(config::PIN_TRIGGER) == LOW) {
        stableTrigger = true;
        lastRawTrigger = true;
        Serial.println("[BOOT] Trigger pin is shorted to GND -> starting heat immediately!");
        controller.beginHeating(config::DEFAULT_HEAT_MINUTES, millis());
    } else if (!autoSleepActive) {
        Serial.println("[BOOT] Idle. Type 'help' for W-Bus, SIM808, Wi-Fi, HA & sleep commands.");
    }
}

void loop() {
    pollSerialConsole();
    pollTriggerPin();
    sim808.poll();

    if (t91AnalogEnabled) {
        t91Logic.tick(millis(), readT91StatusActive());
        writeT91Output(t91Logic.outputHigh());
    }

    if (controller.isHeating()) {
        controller.tick(millis());
    } else if (autoSleepActive && millis() >= wakeListenUntilMs) {
        wbusBus.setTransceiverActive(false);
        holdT91OutputLowForSleep();
        sim808.setSleep(true);
        SimSerial.end();
        power::enterDeepSleep(controller.nextSleepSec(), config::PIN_SIM_WAKE);
    }

    delay(10);
}
