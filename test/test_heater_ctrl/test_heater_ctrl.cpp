#include <string.h>
#include <unity.h>

#include "heater_ctrl.h"

namespace {

enum class Event : uint8_t {
    WbusStart,
    WbusStop,
    WbusKeepAlive,
    WbusReadOpState,
    HaPoll,
    HaPush,
    SmsSent,
};

struct FakeWbus : public ctrl::IWbus {
    bool transceiverActive = false;
    int startCalls = 0;
    uint8_t lastStartMinutes = 0;
    int stopCalls = 0;
    int keepAliveCalls = 0;
    int opStateCalls = 0;

    int16_t coolantC = 18;
    uint16_t battMv = 12600;
    bool flame = false;
    uint8_t opState = 0x04;  // Off

    Event log[64] = {};
    int logLen = 0;
    void record(Event e) {
        if (logLen < 64) log[logLen++] = e;
    }

    void setTransceiverActive(bool active) override { transceiverActive = active; }
    void sendWakeBreak() override {}

    bool startParkingHeat(uint8_t minutes) override {
        ++startCalls;
        lastStartMinutes = minutes;
        flame = true;
        opState = 0x06;  // Combustion (full load)
        record(Event::WbusStart);
        return true;
    }

    bool stopHeater() override {
        ++stopCalls;
        flame = false;
        opState = 0x13;  // Cooldown
        record(Event::WbusStop);
        return true;
    }

    bool sendKeepAlive() override {
        ++keepAliveCalls;
        record(Event::WbusKeepAlive);
        return true;
    }

    bool readBasicSensors(int16_t* outCoolantC, uint16_t* outBattMv, bool* outFlame) override {
        if (outCoolantC) *outCoolantC = coolantC;
        if (outBattMv) *outBattMv = battMv;
        if (outFlame) *outFlame = flame;
        return true;
    }

    bool readOpState(uint8_t* outOpState) override {
        ++opStateCalls;
        if (outOpState) *outOpState = opState;
        record(Event::WbusReadOpState);
        return true;
    }
};

struct FakeHa : public ctrl::IHaClient {
    ha::Reply nextReply;
    int pollCalls = 0;
    int pushCalls = 0;
    int otaCalls = 0;
    char lastOtaChannel[16] = {0};
    bool lastPushedHeating = false;
    char lastPushWake[24] = {0};

    bool pollHomeAssistant(const ha::Telemetry& t, ha::Reply& outReply) override {
        (void)t;
        ++pollCalls;
        outReply = nextReply;
        return true;
    }

    bool pushTelemetry(const ha::Telemetry& t) override {
        ++pushCalls;
        lastPushedHeating = t.heatingActive;
        strncpy(lastPushWake, t.wakeReason ? t.wakeReason : "", sizeof(lastPushWake) - 1);
        return true;
    }

    void onOtaRequested(const char* channel) override {
        ++otaCalls;
        strncpy(lastOtaChannel, channel ? channel : "", sizeof(lastOtaChannel) - 1);
    }
};

struct FakeSms : public ctrl::ISmsReply {
    int sentCount = 0;
    char lastMsg[160] = {0};

    bool sendSms(const char* phone, const char* msg) override {
        (void)phone;
        ++sentCount;
        strncpy(lastMsg, msg, sizeof(lastMsg) - 1);
        return true;
    }

    void queryQuickHealth(char* outBuf, size_t outCap) override {
        strncpy(outBuf, "Batt=4.1V CSQ=20", outCap - 1);
        outBuf[outCap - 1] = '\0';
    }
};

struct FakeLed : public ctrl::IStatusLed {
    bool on = false;
    void setHeatLed(bool v) override { on = v; }
};

// Scenario 1 (Regression for Car Bug #1):
// Start heating via HA for 30 min -> toggle Webasto Heat OFF in HA ->
// on the next active 60s HA poll, controller must STOP heater and report idle!
void test_ha_start_then_ha_toggle_off_stops_heater() {
    FakeWbus wbus;
    FakeHa haClient;
    FakeSms sms;
    FakeLed led;
    ctrl::HeaterController c(wbus, haClient, sms, led);

    haClient.nextReply.valid = true;
    haClient.nextReply.cmd = ha::Command::Start;
    haClient.nextReply.durationMin = 30;
    haClient.nextReply.sleepSec = 600;

    c.pollHaAndAct("timer", 1000);
    TEST_ASSERT_TRUE(c.isHeating());
    TEST_ASSERT_TRUE(led.on);
    TEST_ASSERT_EQUAL_INT(1, wbus.startCalls);
    TEST_ASSERT_EQUAL_UINT8(30, wbus.lastStartMinutes);
    TEST_ASSERT_TRUE(haClient.lastPushedHeating);

    // User toggles "Webasto Heat" OFF in Home Assistant -> HA sensor now returns Stop
    haClient.nextReply.cmd = ha::Command::Stop;

    // Advance simulated time in 10s steps up to 60s
    c.tick(11000);
    TEST_ASSERT_TRUE(c.isHeating());
    c.tick(31000);
    TEST_ASSERT_TRUE(c.isHeating());

    // At 60s active poll interval, controller polls HA and immediately stops heater
    c.tick(61000);
    TEST_ASSERT_FALSE(c.isHeating());
    TEST_ASSERT_FALSE(led.on);
    TEST_ASSERT_FALSE(wbus.transceiverActive);
    TEST_ASSERT_EQUAL_INT(1, wbus.stopCalls);
    TEST_ASSERT_FALSE(haClient.lastPushedHeating);
    TEST_ASSERT_EQUAL_STRING("state_change", haClient.lastPushWake);
}

// Scenario 2 (Regression for Car Bug #2):
// While heating, external stop / cooldown (0x13) must be checked BEFORE sending
// 0x44 keep-alive, and on 2nd consecutive stop read keep-alives must cease!
void test_external_stop_detected_before_keepalive() {
    FakeWbus wbus;
    FakeHa haClient;
    FakeSms sms;
    FakeLed led;
    ctrl::HeaterController c(wbus, haClient, sms, led);

    c.beginHeating(30, 0);
    wbus.logLen = 0;

    // Normal burn at 10s (within 15s grace -> keep-alive sent)
    c.tick(10000);
    TEST_ASSERT_TRUE(c.isHeating());
    TEST_ASSERT_EQUAL_INT(1, wbus.keepAliveCalls);

    // External button/ECU enters cooldown (0x13) at 20s
    wbus.opState = 0x13;
    wbus.logLen = 0;
    c.tick(20000);
    // Must read opState BEFORE keepAlive on this tick!
    TEST_ASSERT_GREATER_OR_EQUAL(2, wbus.logLen);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(Event::WbusReadOpState), static_cast<uint8_t>(wbus.log[0]));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(Event::WbusKeepAlive), static_cast<uint8_t>(wbus.log[1]));
    TEST_ASSERT_TRUE(c.isHeating());  // 1/2 reads

    // 2nd consecutive cooldown read at 30s -> ceases keep-alives WITHOUT sending 0x44 or 0x10!
    const int kaBefore = wbus.keepAliveCalls;
    c.tick(30000);
    TEST_ASSERT_FALSE(c.isHeating());
    TEST_ASSERT_FALSE(led.on);
    TEST_ASSERT_FALSE(wbus.transceiverActive);
    TEST_ASSERT_EQUAL_INT(kaBefore, wbus.keepAliveCalls);  // No 0x44 sent after external stop!
    TEST_ASSERT_EQUAL_INT(0, wbus.stopCalls);
    TEST_ASSERT_EQUAL_STRING("ext_stop", haClient.lastPushWake);
}

// Scenario 3: SMS "S" (Status) while heating must reply with telemetry and NOT stop heating
void test_sms_status_does_not_stop_active_heating() {
    FakeWbus wbus;
    FakeHa haClient;
    FakeSms sms;
    FakeLed led;
    ctrl::HeaterController c(wbus, haClient, sms, led);

    c.beginHeating(30, 0);
    wbus.coolantC = 42;
    wbus.battMv = 12400;
    wbus.opState = 0x02;

    const auto cmd = modem::parseSmsCommand("S");
    c.onWhitelistedSms("+358501234567", cmd, 5000);

    TEST_ASSERT_TRUE(c.isHeating());
    TEST_ASSERT_EQUAL_INT(0, wbus.stopCalls);
    TEST_ASSERT_EQUAL_INT(1, sms.sentCount);
    TEST_ASSERT_NOT_NULL(strstr(sms.lastMsg, "HEAT=ON"));
    TEST_ASSERT_NOT_NULL(strstr(sms.lastMsg, "Coolant=42C"));
}

// Scenario 4: SMS "0" (Stop) stops active heating, replies, and pushes idle to HA
void test_sms_stop_stops_heating_and_syncs_ha() {
    FakeWbus wbus;
    FakeHa haClient;
    FakeSms sms;
    FakeLed led;
    ctrl::HeaterController c(wbus, haClient, sms, led);

    c.beginHeating(30, 0);
    const auto cmd = modem::parseSmsCommand("0");
    c.onWhitelistedSms("+358501234567", cmd, 5000);

    TEST_ASSERT_FALSE(c.isHeating());
    TEST_ASSERT_EQUAL_INT(1, wbus.stopCalls);
    TEST_ASSERT_EQUAL_INT(1, sms.sentCount);
    TEST_ASSERT_NOT_NULL(strstr(sms.lastMsg, "STOPPED"));
    TEST_ASSERT_FALSE(haClient.lastPushedHeating);
}

// Scenario 5: 0 EUR incoming call while heating immediately polls HA and stops if toggled OFF
void test_call_while_heating_immediately_stops_when_ha_off() {
    FakeWbus wbus;
    FakeHa haClient;
    FakeSms sms;
    FakeLed led;
    ctrl::HeaterController c(wbus, haClient, sms, led);

    c.beginHeating(30, 0);
    haClient.nextReply.valid = true;
    haClient.nextReply.cmd = ha::Command::Stop;

    c.onWhitelistedCall(5000);
    TEST_ASSERT_FALSE(c.isHeating());
    TEST_ASSERT_EQUAL_INT(1, wbus.stopCalls);
    TEST_ASSERT_FALSE(haClient.lastPushedHeating);
}

// Scenario 6: Target heating duration elapses -> auto-stops heater and pushes timer_done
void test_duration_elapsed_auto_stops_heater() {
    FakeWbus wbus;
    FakeHa haClient;
    FakeSms sms;
    FakeLed led;
    ctrl::HeaterController c(wbus, haClient, sms, led);

    c.beginHeating(10, 0);
    c.tick(9UL * 60000UL);
    TEST_ASSERT_TRUE(c.isHeating());

    c.tick(10UL * 60000UL);
    TEST_ASSERT_FALSE(c.isHeating());
    TEST_ASSERT_EQUAL_INT(1, wbus.stopCalls);
    TEST_ASSERT_FALSE(haClient.lastPushedHeating);
    TEST_ASSERT_EQUAL_STRING("timer_done", haClient.lastPushWake);
}

// Scenario 7: HA requests OTA on 'test' channel when idle -> triggers OTA hook (never while heating)
void test_ha_ota_request_runs_only_when_idle() {
    FakeWbus wbus;
    FakeHa haClient;
    FakeSms sms;
    FakeLed led;
    ctrl::HeaterController c(wbus, haClient, sms, led);

    haClient.nextReply.valid = true;
    haClient.nextReply.cmd = ha::Command::Ota;
    strncpy(haClient.nextReply.otaChannel, "test", sizeof(haClient.nextReply.otaChannel) - 1);

    c.pollHaAndAct("timer", 1000);
    TEST_ASSERT_EQUAL_INT(1, haClient.otaCalls);
    TEST_ASSERT_EQUAL_STRING("test", haClient.lastOtaChannel);

    // While heating, OTA must NOT interrupt active heating!
    c.beginHeating(30, 2000);
    c.pollHaAndAct("active", 62000);
    TEST_ASSERT_EQUAL_INT(1, haClient.otaCalls);
    TEST_ASSERT_TRUE(c.isHeating());
}

// Scenario 8: Heater is already running externally (car timer / fob / dash) when HA sends Start ->
// must skip duplicate start command/pulse, adopt & monitor without keep-alives, and sync idle when done!
void test_ha_start_when_already_running_adopts_without_duplicate_start() {
    FakeWbus wbus;
    FakeHa haClient;
    FakeSms sms;
    FakeLed led;
    ctrl::HeaterController c(wbus, haClient, sms, led);

    // Simulate heater already running (e.g. T91 Pin 3 = +12V -> synthetic 0x06, or W-Bus burning)
    wbus.opState = 0x06;
    wbus.flame = false;  // Works even without W-Bus flame byte (T91 analog)

    haClient.nextReply.valid = true;
    haClient.nextReply.cmd = ha::Command::Start;
    haClient.nextReply.durationMin = 30;
    haClient.nextReply.sleepSec = 600;

    c.pollHaAndAct("timer", 1000);
    TEST_ASSERT_TRUE(c.isHeating());
    TEST_ASSERT_TRUE(c.isExternalSession());
    TEST_ASSERT_TRUE(led.on);
    TEST_ASSERT_EQUAL_INT(0, wbus.startCalls);   // Did NOT send duplicate start / toggle pulse!
    TEST_ASSERT_TRUE(haClient.lastPushedHeating);

    // Tick while still running -> must NOT send W-Bus keep-alives
    c.tick(11000);
    TEST_ASSERT_TRUE(c.isHeating());
    TEST_ASSERT_EQUAL_INT(0, wbus.keepAliveCalls);

    // Car timer/fob finishes -> Pin 3 drops / opState becomes 0x04 (Off)
    wbus.opState = 0x04;
    c.tick(21000);
    TEST_ASSERT_TRUE(c.isHeating());  // 1/2 reads
    c.tick(31000);
    TEST_ASSERT_FALSE(c.isHeating());  // 2/2 reads -> cleanly synced idle to HA!
    TEST_ASSERT_FALSE(c.isExternalSession());
    TEST_ASSERT_EQUAL_INT(0, wbus.stopCalls);
    TEST_ASSERT_FALSE(haClient.lastPushedHeating);
    TEST_ASSERT_EQUAL_STRING("ext_stop", haClient.lastPushWake);
}

// Scenario 9: Adopted external session + user taps Heat OFF in HA -> explicitly stops heater & syncs idle
void test_adopted_session_can_be_stopped_from_ha() {
    FakeWbus wbus;
    FakeHa haClient;
    FakeSms sms;
    FakeLed led;
    ctrl::HeaterController c(wbus, haClient, sms, led);

    wbus.opState = 0x06;
    haClient.nextReply.valid = true;
    haClient.nextReply.cmd = ha::Command::Start;
    haClient.nextReply.durationMin = 30;
    c.pollHaAndAct("timer", 1000);
    TEST_ASSERT_TRUE(c.isExternalSession());
    TEST_ASSERT_EQUAL_INT(0, wbus.startCalls);

    haClient.nextReply.cmd = ha::Command::Stop;
    c.tick(61000);
    TEST_ASSERT_FALSE(c.isHeating());
    TEST_ASSERT_FALSE(c.isExternalSession());
    TEST_ASSERT_EQUAL_INT(1, wbus.stopCalls);
    TEST_ASSERT_FALSE(haClient.lastPushedHeating);
    TEST_ASSERT_EQUAL_STRING("state_change", haClient.lastPushWake);
}

// Scenario 10: Adopted external session reaches monitoring duration ceiling -> stops monitoring
// WITHOUT sending stopHeater() so the car's own timer is not cut off prematurely.
void test_adopted_session_timeout_does_not_force_stop() {
    FakeWbus wbus;
    FakeHa haClient;
    FakeSms sms;
    FakeLed led;
    ctrl::HeaterController c(wbus, haClient, sms, led);

    wbus.opState = 0x06;
    haClient.nextReply.valid = true;
    haClient.nextReply.cmd = ha::Command::Start;
    haClient.nextReply.durationMin = 10;
    c.pollHaAndAct("timer", 0);
    TEST_ASSERT_TRUE(c.isExternalSession());

    c.tick(10UL * 60000UL);
    TEST_ASSERT_FALSE(c.isHeating());
    TEST_ASSERT_FALSE(c.isExternalSession());
    TEST_ASSERT_EQUAL_INT(0, wbus.stopCalls);
    TEST_ASSERT_FALSE(haClient.lastPushedHeating);
    TEST_ASSERT_EQUAL_STRING("timer_done", haClient.lastPushWake);
}

// Scenario 11: SMS Start while already running -> skips duplicate start, adopts, replies "Already running"
void test_sms_start_when_already_running_adopts() {
    FakeWbus wbus;
    FakeHa haClient;
    FakeSms sms;
    FakeLed led;
    ctrl::HeaterController c(wbus, haClient, sms, led);

    wbus.opState = 0x06;
    const auto cmd = modem::parseSmsCommand("1");
    c.onWhitelistedSms("+358501234567", cmd, 5000);

    TEST_ASSERT_TRUE(c.isHeating());
    TEST_ASSERT_TRUE(c.isExternalSession());
    TEST_ASSERT_EQUAL_INT(0, wbus.startCalls);
    TEST_ASSERT_EQUAL_INT(1, sms.sentCount);
    TEST_ASSERT_NOT_NULL(strstr(sms.lastMsg, "Already running"));
    TEST_ASSERT_TRUE(haClient.lastPushedHeating);
}

// Scenario 12 (Option B): Passive idle check-in (HA cmd == None) while heater is already running ->
// stays quiet (does NOT flip HA Heat switch ON or adopt session).
void test_passive_idle_checkin_does_not_adopt_external_heating() {
    FakeWbus wbus;
    FakeHa haClient;
    FakeSms sms;
    FakeLed led;
    ctrl::HeaterController c(wbus, haClient, sms, led);

    wbus.opState = 0x06;
    wbus.flame = true;
    haClient.nextReply.valid = true;
    haClient.nextReply.cmd = ha::Command::None;
    haClient.nextReply.sleepSec = 3600;

    c.pollHaAndAct("timer", 1000);
    TEST_ASSERT_FALSE(c.isHeating());
    TEST_ASSERT_FALSE(c.isExternalSession());
    TEST_ASSERT_EQUAL_INT(0, wbus.startCalls);
    TEST_ASSERT_EQUAL_INT(0, wbus.stopCalls);
    TEST_ASSERT_EQUAL_INT(0, haClient.pushCalls);
}

}  // namespace

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_ha_start_then_ha_toggle_off_stops_heater);
    RUN_TEST(test_external_stop_detected_before_keepalive);
    RUN_TEST(test_sms_status_does_not_stop_active_heating);
    RUN_TEST(test_sms_stop_stops_heating_and_syncs_ha);
    RUN_TEST(test_call_while_heating_immediately_stops_when_ha_off);
    RUN_TEST(test_duration_elapsed_auto_stops_heater);
    RUN_TEST(test_ha_ota_request_runs_only_when_idle);
    RUN_TEST(test_ha_start_when_already_running_adopts_without_duplicate_start);
    RUN_TEST(test_adopted_session_can_be_stopped_from_ha);
    RUN_TEST(test_adopted_session_timeout_does_not_force_stop);
    RUN_TEST(test_sms_start_when_already_running_adopts);
    RUN_TEST(test_passive_idle_checkin_does_not_adopt_external_heating);
    return UNITY_END();
}
