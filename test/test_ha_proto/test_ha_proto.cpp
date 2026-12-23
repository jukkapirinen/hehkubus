#include <unity.h>

#include <string.h>

#include "ha_proto.h"

void test_build_telemetry_json_with_coolant() {
    ha::Telemetry t;
    t.batteryMv = 12450;
    t.coolantTempC = 42;
    t.hasCoolant = true;
    t.flame = true;
    t.heatingActive = true;
    t.opState = 0x03;
    t.rssi = -65;
    t.netType = "wifi";
    t.wakeReason = "timer";
    t.fwVersion = "test-1234567";

    char buf[256];
    const size_t len = ha::buildTelemetryJson(t, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(20, len);
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"battery_v\":12.45"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"coolant_c\":42"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"flame\":true"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"heating\":true"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"net\":\"wifi\""));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"fw\":\"test-1234567\""));
}

void test_build_telemetry_json_null_coolant() {
    ha::Telemetry t;
    t.batteryMv = 12100;
    t.hasCoolant = false;
    t.netType = "gprs";

    char buf[256];
    ha::buildTelemetryJson(t, buf, sizeof(buf));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"coolant_c\":null"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"net\":\"gprs\""));
}

void test_parse_reply_start_and_clamp() {
    const ha::Reply r = ha::parseReplyJson("{\"cmd\": \"start\", \"duration\": 90, \"sleep_sec\": 99999}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ha::Command::Start), static_cast<uint8_t>(r.cmd));
    TEST_ASSERT_EQUAL_UINT8(60, r.durationMin);
    TEST_ASSERT_EQUAL_UINT32(7200, r.sleepSec);
}

void test_parse_reply_none_short_sleep() {
    const ha::Reply r = ha::parseReplyJson("{\"cmd\":\"none\",\"sleep_sec\":1800}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ha::Command::None), static_cast<uint8_t>(r.cmd));
    TEST_ASSERT_EQUAL_UINT32(1800, r.sleepSec);
}

void test_parse_reply_invalid() {
    TEST_ASSERT_FALSE(ha::parseReplyJson("not json").valid);
    TEST_ASSERT_FALSE(ha::parseReplyJson("{\"cmd\":\"explode\"}").valid);
}

void test_heater_stopped_or_fault() {
    TEST_ASSERT_TRUE(ha::isHeaterStoppedOrFault(0x01));
    TEST_ASSERT_TRUE(ha::isHeaterStoppedOrFault(0x04));
    TEST_ASSERT_TRUE(ha::isHeaterStoppedOrFault(0x13));
    TEST_ASSERT_TRUE(ha::isHeaterStoppedOrFault(0x14));
    TEST_ASSERT_FALSE(ha::isHeaterStoppedOrFault(0x02));
    TEST_ASSERT_FALSE(ha::isHeaterStoppedOrFault(0x03));
}

void test_parse_ha_rest_state_reply() {
    const char* haJson =
        "{\"entity_id\":\"sensor.hehkubus_command\",\"state\":\"start\","
        "\"attributes\":{\"cmd\":\"start\",\"duration\":25,\"sleep_sec\":1200}}";
    const ha::Reply r = ha::parseReplyJson(haJson);
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ha::Command::Start), static_cast<uint8_t>(r.cmd));
    TEST_ASSERT_EQUAL_UINT8(25, r.durationMin);
    TEST_ASSERT_EQUAL_UINT32(1200, r.sleepSec);
}

void test_build_ha_state_json() {
    ha::Telemetry t;
    t.batteryMv = 12600;
    t.heatingActive = true;
    t.netType = "gprs";
    char buf[320];
    ha::buildHaStateJson(t, buf, sizeof(buf));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"state\":\"heating\""));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"attributes\":{"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"battery_v\":12.60"));
}

void test_build_telemetry_json_with_multiple_errors() {
    ha::Telemetry t;
    t.batteryMv = 12400;
    t.hasErrors = true;
    t.errCount = 2;
    t.errCode = 0x12;
    t.errCodes[0] = 0x12;
    t.errCodes[1] = 0x84;
    t.errCodesLen = 2;
    t.netType = "wifi";

    char buf[320];
    ha::buildTelemetryJson(t, buf, sizeof(buf));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"err_code\":18"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"err_count\":2"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"err_codes\":[18,132]"));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_build_telemetry_json_with_coolant);
    RUN_TEST(test_build_telemetry_json_null_coolant);
    RUN_TEST(test_build_telemetry_json_with_multiple_errors);
    RUN_TEST(test_parse_reply_start_and_clamp);
    RUN_TEST(test_parse_reply_none_short_sleep);
    RUN_TEST(test_parse_reply_invalid);
    RUN_TEST(test_heater_stopped_or_fault);
    RUN_TEST(test_parse_ha_rest_state_reply);
    RUN_TEST(test_build_ha_state_json);
    return UNITY_END();
}
