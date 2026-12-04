#include <unity.h>

#include <string>

#include <ArduinoJson.h>

#include "core/dmxPreset.h"
#include "core/presetFallback.h"

using core::DmxPreset;
using core::PresetFallback;

void setUp(void) {}
void tearDown(void) {}

static bool parse(DmxPreset &p, const char *json, std::string &err)
{
    JsonDocument doc;
    deserializeJson(doc, json);
    return p.fromJson(doc.as<JsonVariantConst>(), err);
}

// --- DmxPreset -----------------------------------------------------------

void test_parse_valid_map(void)
{
    DmxPreset p;
    std::string err;
    TEST_ASSERT_TRUE(parse(p, R"({"1": 33, "2": 11, "512": 255, "100": 0})", err));
    TEST_ASSERT_EQUAL_UINT32(4, p.size());
    TEST_ASSERT_EQUAL_UINT8(33, p.value(1));
    TEST_ASSERT_EQUAL_UINT8(11, p.value(2));
    TEST_ASSERT_EQUAL_UINT8(255, p.value(512));
    TEST_ASSERT_TRUE(p.has(100)); // listed, even though 0
    TEST_ASSERT_FALSE(p.has(3));
    TEST_ASSERT_EQUAL_UINT8(0, p.value(3));
}

void test_parse_empty_object_is_empty_preset(void)
{
    DmxPreset p;
    std::string err;
    TEST_ASSERT_TRUE(parse(p, R"({"5": 9})", err));
    TEST_ASSERT_TRUE(parse(p, "{}", err));
    TEST_ASSERT_TRUE(p.empty());
}

void test_parse_rejects_bad_channels(void)
{
    const char *bad[] = {R"({"0": 1})", R"({"513": 1})", R"({"abc": 1})", R"({"1.5": 1})", R"({"-1": 1})",
                         R"({"": 1})", R"({"01": 1})", R"({" 1": 1})", R"({"1000": 1})"};
    for (const char *j : bad)
    {
        DmxPreset p;
        std::string err;
        TEST_ASSERT_FALSE_MESSAGE(parse(p, j, err), j);
        TEST_ASSERT_FALSE(err.empty());
    }
}

void test_parse_rejects_bad_values(void)
{
    const char *bad[] = {R"({"1": 256})", R"({"1": -1})", R"({"1": "x"})",
                         R"({"1": 1.5})", R"({"1": null})", R"({"1": true})"};
    for (const char *j : bad)
    {
        DmxPreset p;
        std::string err;
        TEST_ASSERT_FALSE_MESSAGE(parse(p, j, err), j);
    }
}

void test_parse_rejects_non_object(void)
{
    DmxPreset p;
    std::string err;
    TEST_ASSERT_FALSE(parse(p, "[1,2]", err));
    TEST_ASSERT_FALSE(parse(p, "42", err));
}

void test_invalid_parse_leaves_preset_unchanged(void)
{
    DmxPreset p;
    std::string err;
    TEST_ASSERT_TRUE(parse(p, R"({"7": 70})", err));
    TEST_ASSERT_FALSE(parse(p, R"({"8": 80, "9": 999})", err));
    TEST_ASSERT_EQUAL_UINT32(1, p.size());
    TEST_ASSERT_EQUAL_UINT8(70, p.value(7));
    TEST_ASSERT_FALSE(p.has(8));
}

void test_round_trip_json(void)
{
    DmxPreset p;
    std::string err;
    TEST_ASSERT_TRUE(parse(p, R"({"20": 5, "3": 200})", err));
    JsonDocument out;
    p.toJson(out.to<JsonObject>());
    std::string s;
    serializeJson(out, s);
    TEST_ASSERT_EQUAL_STRING(R"({"3":200,"20":5})", s.c_str()); // ascending
}

void test_fill_full_frame_unlisted_zero(void)
{
    DmxPreset p;
    std::string err;
    TEST_ASSERT_TRUE(parse(p, R"({"1": 33, "512": 7})", err));
    uint8_t frame[512];
    for (uint8_t &b : frame)
        b = 0xAA;
    p.fill(frame);
    TEST_ASSERT_EQUAL_UINT8(33, frame[0]);
    TEST_ASSERT_EQUAL_UINT8(0, frame[1]);
    TEST_ASSERT_EQUAL_UINT8(0, frame[300]);
    TEST_ASSERT_EQUAL_UINT8(7, frame[511]);
}

// --- PresetFallback --------------------------------------------------------

void test_fallback_active_from_boot_until_first_frame(void)
{
    PresetFallback f(5000);
    TEST_ASSERT_TRUE(f.update(0, true, false, 0)); // boot: send once
    TEST_ASSERT_TRUE(f.active());
    TEST_ASSERT_TRUE(f.applyToAllDevices());
    TEST_ASSERT_FALSE(f.update(1000, true, false, 0)); // still active, no resend
    TEST_ASSERT_FALSE(f.update(60000, true, false, 0));
    TEST_ASSERT_FALSE(f.update(60001, true, true, 60001)); // first frame -> live
    TEST_ASSERT_FALSE(f.active());
}

void test_fallback_never_without_preset(void)
{
    PresetFallback f(5000);
    TEST_ASSERT_FALSE(f.update(0, false, false, 0));
    TEST_ASSERT_FALSE(f.update(10000, false, true, 1000));
    TEST_ASSERT_FALSE(f.active());
}

void test_fallback_after_silence_timeout(void)
{
    PresetFallback f(5000);
    f.update(0, true, false, 0);
    TEST_ASSERT_FALSE(f.update(100, true, true, 100));  // live
    TEST_ASSERT_FALSE(f.update(5099, true, true, 100)); // 4999 ms of silence
    TEST_ASSERT_TRUE(f.update(5100, true, true, 100));  // 5000 ms -> preset
    TEST_ASSERT_TRUE(f.active());
    TEST_ASSERT_FALSE(f.applyToAllDevices());            // only blackout devices now
    TEST_ASSERT_FALSE(f.update(9000, true, true, 100));  // no resend
    TEST_ASSERT_FALSE(f.update(9001, true, true, 9001)); // Art-Net back
    TEST_ASSERT_FALSE(f.active());
    TEST_ASSERT_TRUE(f.update(14001, true, true, 9001)); // silent again
}

void test_fallback_resends_when_preset_changes_while_active(void)
{
    PresetFallback f(5000);
    f.update(0, true, false, 0);
    f.presetChanged();
    TEST_ASSERT_TRUE(f.update(10, true, false, 0));
    TEST_ASSERT_FALSE(f.update(20, true, false, 0));
}

void test_fallback_change_while_live_does_not_send(void)
{
    PresetFallback f(5000);
    f.update(0, true, true, 0);
    f.presetChanged();
    TEST_ASSERT_FALSE(f.update(10, true, true, 5));  // live Art-Net wins
    TEST_ASSERT_TRUE(f.update(6000, true, true, 5)); // then silence
}

void test_fallback_preset_cleared_while_active(void)
{
    PresetFallback f(5000);
    f.update(0, true, false, 0);
    f.presetChanged();
    TEST_ASSERT_FALSE(f.update(10, false, false, 0));
    TEST_ASSERT_FALSE(f.active());
}

void test_fallback_survives_millis_wrap(void)
{
    PresetFallback f(5000);
    const uint32_t last = 0xFFFFF000u; // 4096 ms before wrap
    f.update(last, true, true, last);
    TEST_ASSERT_FALSE(f.update(last + 4000u, true, true, last)); // wraps, 4 s
    TEST_ASSERT_TRUE(f.update(last + 5000u, true, true, last));
}

int main(int argc, char **argv)
{
    UNITY_BEGIN();
    RUN_TEST(test_parse_valid_map);
    RUN_TEST(test_parse_empty_object_is_empty_preset);
    RUN_TEST(test_parse_rejects_bad_channels);
    RUN_TEST(test_parse_rejects_bad_values);
    RUN_TEST(test_parse_rejects_non_object);
    RUN_TEST(test_invalid_parse_leaves_preset_unchanged);
    RUN_TEST(test_round_trip_json);
    RUN_TEST(test_fill_full_frame_unlisted_zero);
    RUN_TEST(test_fallback_active_from_boot_until_first_frame);
    RUN_TEST(test_fallback_never_without_preset);
    RUN_TEST(test_fallback_after_silence_timeout);
    RUN_TEST(test_fallback_resends_when_preset_changes_while_active);
    RUN_TEST(test_fallback_change_while_live_does_not_send);
    RUN_TEST(test_fallback_preset_cleared_while_active);
    RUN_TEST(test_fallback_survives_millis_wrap);
    return UNITY_END();
}
