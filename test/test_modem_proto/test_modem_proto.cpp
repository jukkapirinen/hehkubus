#include <unity.h>

#include "modem_proto.h"

void test_phone_match_with_and_without_country_code() {
    TEST_ASSERT_TRUE(modem::phoneNumbersMatch("+358501234567", "0501234567"));
    TEST_ASSERT_TRUE(modem::phoneNumbersMatch("+358 50 123 4567", "00358501234567"));
    TEST_ASSERT_TRUE(modem::phoneNumbersMatch("050-123-4567", "358501234567"));
    TEST_ASSERT_TRUE(modem::phoneNumbersMatch("+358501234567", "+358501234567"));
}

void test_phone_rejects_different_or_short_numbers() {
    TEST_ASSERT_FALSE(modem::phoneNumbersMatch("+358501234567", "+358501234568"));
    TEST_ASSERT_FALSE(modem::phoneNumbersMatch("+358501234567", "0401234567"));
    TEST_ASSERT_FALSE(modem::phoneNumbersMatch("12345", "12345"));
    TEST_ASSERT_FALSE(modem::phoneNumbersMatch("", "+358501234567"));
}

void test_phone_match_multiple_allowed_numbers() {
    const char* list = "+358501234567, +358401234567;0500000000";
    TEST_ASSERT_TRUE(modem::phoneNumbersMatch("0501234567", list));
    TEST_ASSERT_TRUE(modem::phoneNumbersMatch("+358401234567", list));
    TEST_ASSERT_TRUE(modem::phoneNumbersMatch("+358500000000", list));
    TEST_ASSERT_FALSE(modem::phoneNumbersMatch("+358509999999", list));
}

void test_parse_clip_number() {
    char num[32] = {0};
    TEST_ASSERT_TRUE(modem::parseClipNumber("+CLIP: \"+358501234567\",145,\"\",0,\"\",0", num, sizeof(num)));
    TEST_ASSERT_EQUAL_STRING("+358501234567", num);
    TEST_ASSERT_FALSE(modem::parseClipNumber("RING", num, sizeof(num)));
}

void test_parse_cmt_sender() {
    char num[32] = {0};
    TEST_ASSERT_TRUE(modem::parseCmtSender("+CMT: \"0501234567\",\"\",\"26/12/19,19:10:00+08\"", num, sizeof(num)));
    TEST_ASSERT_EQUAL_STRING("0501234567", num);
    TEST_ASSERT_FALSE(modem::parseCmtSender("OK", num, sizeof(num)));
}

void test_parse_sms_commands() {
    auto c1 = modem::parseSmsCommand("START");
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(modem::SmsAction::Start), static_cast<uint8_t>(c1.action));
    TEST_ASSERT_EQUAL_UINT8(30, c1.durationMin);

    auto c2 = modem::parseSmsCommand("  1 45 ");
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(modem::SmsAction::Start), static_cast<uint8_t>(c2.action));
    TEST_ASSERT_EQUAL_UINT8(45, c2.durationMin);

    auto c2b = modem::parseSmsCommand("On 20");
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(modem::SmsAction::Start), static_cast<uint8_t>(c2b.action));
    TEST_ASSERT_EQUAL_UINT8(20, c2b.durationMin);

    auto c2c = modem::parseSmsCommand("h 15");
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(modem::SmsAction::Start), static_cast<uint8_t>(c2c.action));
    TEST_ASSERT_EQUAL_UINT8(15, c2c.durationMin);

    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(modem::SmsAction::Stop),
                            static_cast<uint8_t>(modem::parseSmsCommand("stop").action));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(modem::SmsAction::Stop),
                            static_cast<uint8_t>(modem::parseSmsCommand("0").action));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(modem::SmsAction::Stop),
                            static_cast<uint8_t>(modem::parseSmsCommand("Off").action));

    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(modem::SmsAction::Help),
                            static_cast<uint8_t>(modem::parseSmsCommand("?").action));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(modem::SmsAction::Help),
                            static_cast<uint8_t>(modem::parseSmsCommand("help").action));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(modem::SmsAction::Status),
                            static_cast<uint8_t>(modem::parseSmsCommand("s").action));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(modem::SmsAction::Ping),
                            static_cast<uint8_t>(modem::parseSmsCommand("p").action));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(modem::SmsAction::Sync),
                            static_cast<uint8_t>(modem::parseSmsCommand("HA").action));

    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(modem::SmsAction::Unknown),
                            static_cast<uint8_t>(modem::parseSmsCommand("hello").action));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_phone_match_with_and_without_country_code);
    RUN_TEST(test_phone_rejects_different_or_short_numbers);
    RUN_TEST(test_phone_match_multiple_allowed_numbers);
    RUN_TEST(test_parse_clip_number);
    RUN_TEST(test_parse_cmt_sender);
    RUN_TEST(test_parse_sms_commands);
    return UNITY_END();
}
