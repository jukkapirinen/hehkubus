#include <unity.h>

#include "wbus_proto.h"

void test_start_parking_heat_frame() {
    uint8_t buf[wbus::MAX_FRAME_LEN] = {0};
    const size_t len = wbus::buildStartParkingHeat(30, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_UINT(5, len);
    TEST_ASSERT_EQUAL_HEX8(0xF4, buf[0]);
    TEST_ASSERT_EQUAL_HEX8(0x03, buf[1]);
    TEST_ASSERT_EQUAL_HEX8(0x21, buf[2]);
    TEST_ASSERT_EQUAL_HEX8(0x1E, buf[3]);
    TEST_ASSERT_EQUAL_HEX8(0xC8, buf[4]);
}

void test_keepalive_frame() {
    uint8_t buf[wbus::MAX_FRAME_LEN] = {0};
    const size_t len = wbus::buildKeepAlive(wbus::CMD_PARKING_HEAT, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_UINT(6, len);
    TEST_ASSERT_EQUAL_HEX8(0xF4, buf[0]);
    TEST_ASSERT_EQUAL_HEX8(0x04, buf[1]);
    TEST_ASSERT_EQUAL_HEX8(0x44, buf[2]);
    TEST_ASSERT_EQUAL_HEX8(0x21, buf[3]);
    TEST_ASSERT_EQUAL_HEX8(0x00, buf[4]);
    TEST_ASSERT_EQUAL_HEX8(0x95, buf[5]);
}

void test_stop_frame() {
    uint8_t buf[wbus::MAX_FRAME_LEN] = {0};
    const size_t len = wbus::buildStop(buf, sizeof(buf));
    TEST_ASSERT_EQUAL_UINT(4, len);
    TEST_ASSERT_EQUAL_HEX8(0xF4, buf[0]);
    TEST_ASSERT_EQUAL_HEX8(0x02, buf[1]);
    TEST_ASSERT_EQUAL_HEX8(0x10, buf[2]);
    TEST_ASSERT_EQUAL_HEX8(0xE6, buf[3]);
}

void test_strip_echo_and_parse_reply() {
    const uint8_t tx[] = {0xF4, 0x02, 0x10, 0xE6};
    // Echo + heater ACK for Stop: 0x4F 0x02 0x90 (0x4F ^ 0x02 ^ 0x90 = 0xDD)
    const uint8_t rx[] = {0xF4, 0x02, 0x10, 0xE6, 0x4F, 0x02, 0x90, 0xDD};

    bool echoMatched = false;
    const size_t offset = wbus::stripTxEcho(tx, sizeof(tx), rx, sizeof(rx), &echoMatched);
    TEST_ASSERT_TRUE(echoMatched);
    TEST_ASSERT_EQUAL_UINT(4, offset);

    const wbus::Frame f = wbus::parseFrame(&rx[offset], sizeof(rx) - offset);
    TEST_ASSERT_TRUE(f.valid);
    TEST_ASSERT_EQUAL_HEX8(0x4F, f.header);
    TEST_ASSERT_EQUAL_HEX8(0x90, f.command);
    TEST_ASSERT_EQUAL_UINT(0, f.payloadLen);
}

void test_decode_basic_sensors() {
    // 0x4F [len=9] [cmd=0xD0] [idx=0x05] [temp=75 => 25C] [V=0x30D4 => 12500mV] [flame=1] [pwr=0x01F4 => 500] [cs]
    uint8_t raw[11] = {0x4F, 0x09, 0xD0, 0x05, 75, 0x30, 0xD4, 0x01, 0x01, 0xF4, 0x00};
    raw[10] = wbus::computeChecksum(raw, 10);

    const wbus::Frame f = wbus::parseFrame(raw, sizeof(raw));
    TEST_ASSERT_TRUE(f.valid);

    const wbus::BasicSensors s = wbus::decodeBasicSensors(f);
    TEST_ASSERT_TRUE(s.valid);
    TEST_ASSERT_EQUAL_INT16(25, s.coolantTempC);
    TEST_ASSERT_EQUAL_UINT16(12500, s.voltageMv);
    TEST_ASSERT_EQUAL_UINT8(1, s.flameDetected);
    TEST_ASSERT_EQUAL_UINT16(500, s.heatingPowerW);
}

void test_parse_rejects_bad_checksum() {
    const uint8_t bad[] = {0x4F, 0x02, 0x90, 0x00};
    const wbus::Frame f = wbus::parseFrame(bad, sizeof(bad));
    TEST_ASSERT_FALSE(f.valid);
}

void test_mock_heater_lifecycle() {
    wbus::MockHeater mock;
    uint8_t req[wbus::MAX_FRAME_LEN] = {0};
    uint8_t rep[wbus::MAX_FRAME_LEN] = {0};

    // Start Parking Heat (30 min) -> expect 0xA1 ACK
    size_t reqLen = wbus::buildStartParkingHeat(30, req, sizeof(req));
    size_t repLen = mock.handleRequest(req, reqLen, rep, sizeof(rep));
    wbus::Frame f = wbus::parseFrame(rep, repLen);
    TEST_ASSERT_TRUE(f.valid);
    TEST_ASSERT_EQUAL_HEX8(0xA1, f.command);
    TEST_ASSERT_EQUAL_UINT(1, f.payloadLen);
    TEST_ASSERT_EQUAL_UINT8(30, f.payload[0]);

    // Keep-Alive -> expect 0xC4 ACK and advances burner state
    reqLen = wbus::buildKeepAlive(wbus::CMD_PARKING_HEAT, req, sizeof(req));
    repLen = mock.handleRequest(req, reqLen, rep, sizeof(rep));
    f = wbus::parseFrame(rep, repLen);
    TEST_ASSERT_TRUE(f.valid);
    TEST_ASSERT_EQUAL_HEX8(0xC4, f.command);

    // Basic sensors -> expect flame ON and rising coolant temp
    reqLen = wbus::buildReadSensor(wbus::SENSOR_BASIC, req, sizeof(req));
    repLen = mock.handleRequest(req, reqLen, rep, sizeof(rep));
    f = wbus::parseFrame(rep, repLen);
    const wbus::BasicSensors s = wbus::decodeBasicSensors(f);
    TEST_ASSERT_TRUE(s.valid);
    TEST_ASSERT_EQUAL_UINT8(1, s.flameDetected);
    TEST_ASSERT_EQUAL_UINT16(12600, s.voltageMv);
    TEST_ASSERT_GREATER_THAN_INT16(18, s.coolantTempC);

    // Stop -> expect 0x90 ACK
    reqLen = wbus::buildStop(req, sizeof(req));
    repLen = mock.handleRequest(req, reqLen, rep, sizeof(rep));
    f = wbus::parseFrame(rep, repLen);
    TEST_ASSERT_TRUE(f.valid);
    TEST_ASSERT_EQUAL_HEX8(0x90, f.command);
}

void test_decode_error_summary_multiple() {
    // ACK 0xD6, subcmd 0x01, count=2, pairs: (0x12, 0x01), (0x84, 0x03)
    const uint8_t payload[] = {0x01, 0x02, 0x12, 0x01, 0x84, 0x03};
    uint8_t raw[wbus::MAX_FRAME_LEN] = {0};
    const size_t n = wbus::buildFrame(wbus::ADDR_FROM_HEATER, 0xD6, payload, sizeof(payload), raw, sizeof(raw));
    const wbus::Frame f = wbus::parseFrame(raw, n);
    TEST_ASSERT_TRUE(f.valid);

    const wbus::ErrorSummary e = wbus::decodeErrorSummary(f);
    TEST_ASSERT_TRUE(e.valid);
    TEST_ASSERT_EQUAL_UINT8(2, e.count);
    TEST_ASSERT_EQUAL_HEX8(0x12, e.latestCode);
    TEST_ASSERT_EQUAL_UINT8(2, e.codesLen);
    TEST_ASSERT_EQUAL_HEX8(0x12, e.codes[0]);
    TEST_ASSERT_EQUAL_HEX8(0x84, e.codes[1]);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_start_parking_heat_frame);
    RUN_TEST(test_keepalive_frame);
    RUN_TEST(test_stop_frame);
    RUN_TEST(test_strip_echo_and_parse_reply);
    RUN_TEST(test_decode_basic_sensors);
    RUN_TEST(test_parse_rejects_bad_checksum);
    RUN_TEST(test_mock_heater_lifecycle);
    RUN_TEST(test_decode_error_summary_multiple);
    return UNITY_END();
}
