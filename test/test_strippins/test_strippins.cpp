#include <unity.h>

#include <vector>

#include "core/configModel.h"
#include "core/strip/stripPins.h"

using core::DeviceConfig;
using core::DmxType;
using core::HardwareConfig;
using core::strip::StripChip;

void setUp(void) {}
void tearDown(void) {}

static DeviceConfig dev(DmxType type, uint8_t pin)
{
    DeviceConfig d;
    d.type = type;
    d.pin = pin;
    return d;
}

static HardwareConfig hwWith(uint8_t led, uint8_t button)
{
    HardwareConfig hw;
    hw.ledPin = led;
    hw.buttonPin = button;
    return hw;
}

void test_esp8266_allowed_pins(void)
{
    using core::strip::isAllowedStripPin;
    TEST_ASSERT_TRUE(isAllowedStripPin(1, StripChip::Esp8266));
    TEST_ASSERT_TRUE(isAllowedStripPin(2, StripChip::Esp8266));
    TEST_ASSERT_TRUE(isAllowedStripPin(3, StripChip::Esp8266));
    TEST_ASSERT_FALSE(isAllowedStripPin(4, StripChip::Esp8266));
    TEST_ASSERT_FALSE(isAllowedStripPin(5, StripChip::Esp8266));
    TEST_ASSERT_FALSE(isAllowedStripPin(0, StripChip::Esp8266));
}

void test_esp32_any_valid_gpio_and_limits(void)
{
    using namespace core::strip;
    TEST_ASSERT_TRUE(isAllowedStripPin(18, StripChip::Esp32));
    TEST_ASSERT_FALSE(isAllowedStripPin(49, StripChip::Esp32));
    TEST_ASSERT_EQUAL(1, maxStrips(StripChip::Esp8266));
    TEST_ASSERT_EQUAL(8, maxStrips(StripChip::Esp32));
    TEST_ASSERT_EQUAL(4, maxStrips(StripChip::Esp32S2));
    TEST_ASSERT_EQUAL(4, maxStrips(StripChip::Esp32S3));
    size_t n = 99;
    const uint8_t *p = allowedStripPins(StripChip::Esp8266, n);
    TEST_ASSERT_EQUAL(3, n);
    TEST_ASSERT_EQUAL(3, p[0]);
    TEST_ASSERT_EQUAL(2, p[1]);
    TEST_ASSERT_EQUAL(1, p[2]);
    TEST_ASSERT_NULL(allowedStripPins(StripChip::Esp32, n));
    TEST_ASSERT_EQUAL(0, n);
}

void test_esp32_output_capable_pins(void)
{
    using core::strip::isAllowedStripPin;
    for (uint8_t p : {4, 5, 16, 17, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33})
        TEST_ASSERT_TRUE(isAllowedStripPin(p, StripChip::Esp32));
    for (uint8_t p : {6, 7, 8, 9, 10, 11, 20, 24, 34, 35, 36, 39, 40, 48})
        TEST_ASSERT_FALSE(isAllowedStripPin(p, StripChip::Esp32));
    // S2
    for (uint8_t p : {1, 18, 21, 33, 45})
        TEST_ASSERT_TRUE(isAllowedStripPin(p, StripChip::Esp32S2));
    for (uint8_t p : {22, 25, 26, 30, 32, 46})
        TEST_ASSERT_FALSE(isAllowedStripPin(p, StripChip::Esp32S2));
    // S3
    for (uint8_t p : {1, 21, 38, 47, 48})
        TEST_ASSERT_TRUE(isAllowedStripPin(p, StripChip::Esp32S3));
    for (uint8_t p : {22, 26, 32, 33, 37})
        TEST_ASSERT_FALSE(isAllowedStripPin(p, StripChip::Esp32S3));
}

void test_validate_strips_second_esp8266_strip_rejected(void)
{
    std::vector<DeviceConfig> d = {dev(DmxType::Strip, 3), dev(DmxType::Strip, 2)};
    size_t rejected = core::strip::validateStrips(d, hwWith(16, 0), StripChip::Esp8266);
    TEST_ASSERT_EQUAL(1, rejected);
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Strip), static_cast<int>(d[0].type));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Disabled), static_cast<int>(d[1].type));
}

void test_validate_strips_pin_equals_led_pin_rejected(void)
{
    std::vector<DeviceConfig> d = {dev(DmxType::Strip, 2)};
    TEST_ASSERT_EQUAL(1, core::strip::validateStrips(d, hwWith(2, 0), StripChip::Esp8266));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Disabled), static_cast<int>(d[0].type));
}

void test_validate_strips_pin_equals_button_pin_rejected(void)
{
    std::vector<DeviceConfig> d = {dev(DmxType::Strip, 18)};
    TEST_ASSERT_EQUAL(1, core::strip::validateStrips(d, hwWith(2, 18), StripChip::Esp32));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Disabled), static_cast<int>(d[0].type));
}

void test_validate_strips_pin_clashes_with_other_device_rejected(void)
{
    std::vector<DeviceConfig> d = {dev(DmxType::Strip, 3), dev(DmxType::Relay, 3)};
    TEST_ASSERT_EQUAL(1, core::strip::validateStrips(d, hwWith(16, 0), StripChip::Esp8266));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Disabled), static_cast<int>(d[0].type));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Relay), static_cast<int>(d[1].type));
}

void test_validate_strips_gpio2_with_repeater_rejected_on_esp8266(void)
{
    std::vector<DeviceConfig> d = {dev(DmxType::Strip, 2), dev(DmxType::Repeater, 0)};
    TEST_ASSERT_EQUAL(1, core::strip::validateStrips(d, hwWith(16, 0), StripChip::Esp8266));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Disabled), static_cast<int>(d[0].type));

    std::vector<DeviceConfig> e = {dev(DmxType::Strip, 2), dev(DmxType::Repeater, 0)};
    TEST_ASSERT_EQUAL(0, core::strip::validateStrips(e, hwWith(16, 0), StripChip::Esp32));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Strip), static_cast<int>(e[0].type));
}

void test_validate_strips_gpio2_with_dmx_effect_rejected_on_esp8266(void)
{
    // DMX_EFFECT drives the same ESPDMX UART1 (TX = GPIO2) as the repeater.
    std::vector<DeviceConfig> d = {dev(DmxType::Strip, 2), dev(DmxType::DmxEffect, 0)};
    TEST_ASSERT_EQUAL(1, core::strip::validateStrips(d, hwWith(16, 0), StripChip::Esp8266));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Disabled), static_cast<int>(d[0].type));

    // Its pin field is unused, so it never clashes with a strip's pin.
    std::vector<DeviceConfig> e = {dev(DmxType::Strip, 3), dev(DmxType::DmxEffect, 3)};
    TEST_ASSERT_EQUAL(0, core::strip::validateStrips(e, hwWith(16, 0), StripChip::Esp8266));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Strip), static_cast<int>(e[0].type));
}

void test_validate_strips_s3_fifth_strip_rejected(void)
{
    std::vector<DeviceConfig> d;
    for (uint8_t i = 0; i < 5; i++)
        d.push_back(dev(DmxType::Strip, static_cast<uint8_t>(10 + i)));
    TEST_ASSERT_EQUAL(1, core::strip::validateStrips(d, hwWith(2, 0), StripChip::Esp32S3));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Strip), static_cast<int>(d[3].type));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Disabled), static_cast<int>(d[4].type));
}

void test_validate_strips_non_strip_untouched(void)
{
    std::vector<DeviceConfig> d = {dev(DmxType::Relay, 2), dev(DmxType::Dimmer, 2), dev(DmxType::Repeater, 0)};
    TEST_ASSERT_EQUAL(0, core::strip::validateStrips(d, hwWith(2, 2), StripChip::Esp8266));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Relay), static_cast<int>(d[0].type));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Dimmer), static_cast<int>(d[1].type));
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Repeater), static_cast<int>(d[2].type));
}

int main(int argc, char **argv)
{
    UNITY_BEGIN();
    RUN_TEST(test_esp8266_allowed_pins);
    RUN_TEST(test_esp32_any_valid_gpio_and_limits);
    RUN_TEST(test_esp32_output_capable_pins);
    RUN_TEST(test_validate_strips_second_esp8266_strip_rejected);
    RUN_TEST(test_validate_strips_pin_equals_led_pin_rejected);
    RUN_TEST(test_validate_strips_pin_equals_button_pin_rejected);
    RUN_TEST(test_validate_strips_pin_clashes_with_other_device_rejected);
    RUN_TEST(test_validate_strips_gpio2_with_repeater_rejected_on_esp8266);
    RUN_TEST(test_validate_strips_gpio2_with_dmx_effect_rejected_on_esp8266);
    RUN_TEST(test_validate_strips_s3_fifth_strip_rejected);
    RUN_TEST(test_validate_strips_non_strip_untouched);
    return UNITY_END();
}
