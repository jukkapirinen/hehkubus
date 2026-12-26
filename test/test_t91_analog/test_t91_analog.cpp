#include <unity.h>

#include "t91_analog.h"

void test_hold_mode_start_stop_and_failsafe_default() {
    t91::AnalogTriggerLogic logic(t91::TriggerMode::Hold, 500);
    // Fail-safe OFF by default
    TEST_ASSERT_FALSE(logic.outputHigh());
    TEST_ASSERT_FALSE(logic.isSessionActive());
    TEST_ASSERT_EQUAL_HEX8(0x04, logic.syntheticOpState(false));

    logic.startHeating(1000, false);
    TEST_ASSERT_TRUE(logic.outputHigh());
    TEST_ASSERT_TRUE(logic.isSessionActive());
    // Even before Pin 3 goes active (or when Pin 3 isn't wired), synthetic state stays running
    TEST_ASSERT_EQUAL_HEX8(0x06, logic.syntheticOpState(false));

    // Pin 3 goes active (+12V) -> tracked as seen
    logic.tick(5000, true);
    TEST_ASSERT_TRUE(logic.sawStatusActive());
    TEST_ASSERT_EQUAL_HEX8(0x06, logic.syntheticOpState(true));

    // External stop from factory T91 fob -> Pin 3 drops to 0V -> reports 0x04 (Off)
    logic.tick(15000, false);
    TEST_ASSERT_EQUAL_HEX8(0x04, logic.syntheticOpState(false));

    // Stop command releases MOSFET output immediately
    logic.stopHeating(16000, false);
    TEST_ASSERT_FALSE(logic.outputHigh());
    TEST_ASSERT_FALSE(logic.isSessionActive());
}

void test_pulse_mode_auto_clears_and_respects_pin3_status() {
    t91::AnalogTriggerLogic logic(t91::TriggerMode::Pulse, 500);
    TEST_ASSERT_FALSE(logic.outputHigh());

    // Start emits a 500ms pulse
    logic.startHeating(1000, false);
    TEST_ASSERT_TRUE(logic.outputHigh());

    logic.tick(1499, false);
    TEST_ASSERT_TRUE(logic.outputHigh());

    logic.tick(1500, false);
    TEST_ASSERT_FALSE(logic.outputHigh());
    TEST_ASSERT_TRUE(logic.isSessionActive());

    // Pin 3 confirms heater running
    logic.tick(3000, true);
    TEST_ASSERT_TRUE(logic.sawStatusActive());

    // Stop while Pin 3 is active emits a 500ms stop toggle pulse
    logic.stopHeating(10000, true);
    TEST_ASSERT_TRUE(logic.outputHigh());
    TEST_ASSERT_FALSE(logic.isSessionActive());

    logic.tick(10500, false);
    TEST_ASSERT_FALSE(logic.outputHigh());

    // Calling stop again when Pin 3 is already OFF does NOT pulse (avoids accidentally re-starting!)
    logic.stopHeating(12000, false);
    TEST_ASSERT_FALSE(logic.outputHigh());
}

void test_pulse_mode_skips_start_pulse_when_already_running() {
    t91::AnalogTriggerLogic logic(t91::TriggerMode::Pulse, 500);
    // Pin 3 is already +12V (started externally by fob/timer) -> must NOT pulse!
    logic.startHeating(2000, true);
    TEST_ASSERT_FALSE(logic.outputHigh());
    TEST_ASSERT_TRUE(logic.isSessionActive());
    TEST_ASSERT_TRUE(logic.sawStatusActive());
    TEST_ASSERT_EQUAL_HEX8(0x06, logic.syntheticOpState(true));
}

void test_pin4_only_wiring_without_pin3_feedback() {
    // Hold mode without Pin 3 wired: syntheticOpState stays 0x06 for full session
    t91::AnalogTriggerLogic hold(t91::TriggerMode::Hold, 500);
    hold.startHeating(1000, false);
    TEST_ASSERT_TRUE(hold.outputHigh());
    hold.tick(60000, false);
    TEST_ASSERT_EQUAL_HEX8(0x06, hold.syntheticOpState(false));
    hold.stopHeating(61000, false);
    TEST_ASSERT_FALSE(hold.outputHigh());
    TEST_ASSERT_EQUAL_HEX8(0x04, hold.syntheticOpState(false));

    // Pulse mode without Pin 3 wired: start pulses once, stop pulses once, repeat stop does not pulse
    t91::AnalogTriggerLogic pulse(t91::TriggerMode::Pulse, 500);
    pulse.startHeating(1000, false);
    TEST_ASSERT_TRUE(pulse.outputHigh());
    pulse.tick(1500, false);
    TEST_ASSERT_FALSE(pulse.outputHigh());
    TEST_ASSERT_EQUAL_HEX8(0x06, pulse.syntheticOpState(false));

    pulse.stopHeating(20000, false);
    TEST_ASSERT_TRUE(pulse.outputHigh());
    pulse.tick(20500, false);
    TEST_ASSERT_FALSE(pulse.outputHigh());
    TEST_ASSERT_EQUAL_HEX8(0x04, pulse.syntheticOpState(false));

    pulse.stopHeating(25000, false);
    TEST_ASSERT_FALSE(pulse.outputHigh());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_hold_mode_start_stop_and_failsafe_default);
    RUN_TEST(test_pulse_mode_auto_clears_and_respects_pin3_status);
    RUN_TEST(test_pulse_mode_skips_start_pulse_when_already_running);
    RUN_TEST(test_pin4_only_wiring_without_pin3_feedback);
    return UNITY_END();
}
