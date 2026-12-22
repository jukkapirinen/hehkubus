#include <unity.h>

#include "ota_proto.h"

void test_parse_valid_manifest_with_sha256() {
    const char* json =
        "{\"version\":\"main-a1b2c3d\","
        "\"url\":\"https://gitlab.example/api/v4/projects/1/packages/generic/hehkubus/ota/hehkubus-main-esp32-c3.bin\","
        "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789ABCDEF\"}";

    ota::Manifest m;
    TEST_ASSERT_TRUE(ota::parseManifestJson(json, m));
    TEST_ASSERT_TRUE(m.valid);
    TEST_ASSERT_EQUAL_STRING("main-a1b2c3d", m.version);
    TEST_ASSERT_EQUAL_STRING(
        "https://gitlab.example/api/v4/projects/1/packages/generic/hehkubus/ota/hehkubus-main-esp32-c3.bin",
        m.url);
    TEST_ASSERT_EQUAL_STRING(
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
        m.sha256);
}

void test_parse_manifest_rejects_missing_fields() {
    ota::Manifest m;
    TEST_ASSERT_FALSE(ota::parseManifestJson("{\"version\":\"1.0\"}", m));
    TEST_ASSERT_FALSE(ota::parseManifestJson("{\"url\":\"https://example.com/fw.bin\"}", m));
    TEST_ASSERT_FALSE(ota::parseManifestJson("{}", m));
}

void test_version_comparison_and_channels() {
    TEST_ASSERT_TRUE(ota::isUpdateAvailable("0.4.0", "0.4.1"));
    TEST_ASSERT_TRUE(ota::isUpdateAvailable("main-1111111", "test-2222222"));
    TEST_ASSERT_FALSE(ota::isUpdateAvailable("0.4.0", "0.4.0"));
    TEST_ASSERT_FALSE(ota::isUpdateAvailable("0.4.0", ""));

    TEST_ASSERT_TRUE(ota::isValidChannel("main"));
    TEST_ASSERT_TRUE(ota::isValidChannel("test"));
    TEST_ASSERT_FALSE(ota::isValidChannel("prod"));
    TEST_ASSERT_FALSE(ota::isValidChannel(""));
}

void test_build_manifest_url() {
    char url[256] = {0};
    ota::buildManifestUrl("https://gitlab.example/pkg/ota/", "test", "esp32-s2-mini", url, sizeof(url));
    TEST_ASSERT_EQUAL_STRING("https://gitlab.example/pkg/ota/manifest-test-esp32-s2-mini.json", url);

    ota::buildManifestUrl("https://gitlab.example/pkg/ota", "invalid", "esp32-c3", url, sizeof(url));
    TEST_ASSERT_EQUAL_STRING("https://gitlab.example/pkg/ota/manifest-main-esp32-c3.json", url);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_parse_valid_manifest_with_sha256);
    RUN_TEST(test_parse_manifest_rejects_missing_fields);
    RUN_TEST(test_version_comparison_and_channels);
    RUN_TEST(test_build_manifest_url);
    return UNITY_END();
}
