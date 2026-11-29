#include <unity.h>

#include <vector>

#include <ArduinoJson.h>

#include "core/configCodec.h"
#include "core/configModel.h"
#include "core/dmxTypes.h"

using core::DeviceConfig;
using core::DmxType;
using core::HardwareConfig;

// HIGH/LOW as used by Arduino - not available in the native env.
constexpr uint8_t HIGH_STATE = 1;
constexpr uint8_t LOW_STATE = 0;

void setUp(void) {}
void tearDown(void) {}

static DeviceConfig sampleDeviceConfig()
{
    DeviceConfig cfg;
    cfg.channel = 7;
    cfg.type = DmxType::Dimmer;
    cfg.threshold = 99;
    cfg.pulse = 250;
    cfg.multiplier = 3;
    cfg.pin = 14;
    cfg.level = HIGH_STATE;
    cfg.blackout = false;
    return cfg;
}

static void assertDeviceConfigEqual(const DeviceConfig &a, const DeviceConfig &b)
{
    TEST_ASSERT_EQUAL(a.channel, b.channel);
    TEST_ASSERT_EQUAL(static_cast<int>(a.type), static_cast<int>(b.type));
    TEST_ASSERT_EQUAL(a.threshold, b.threshold);
    TEST_ASSERT_EQUAL(a.pulse, b.pulse);
    TEST_ASSERT_EQUAL(a.multiplier, b.multiplier);
    TEST_ASSERT_EQUAL(a.pin, b.pin);
    TEST_ASSERT_EQUAL(a.level, b.level);
    TEST_ASSERT_EQUAL(a.blackout, b.blackout);
}

static DeviceConfig defaultDeviceConfig()
{
    DeviceConfig defaults;
    defaults.channel = 0;
    defaults.type = DmxType::Disabled;
    defaults.threshold = 127;
    defaults.pulse = 10;
    defaults.multiplier = 1;
    defaults.pin = 2;
    defaults.level = LOW_STATE;
    defaults.blackout = true;
    return defaults;
}

void test_dmxChannel_roundtrip_full_fields(void)
{
    DeviceConfig original = sampleDeviceConfig();

    JsonDocument doc;
    core::dmxChannelToJson(original, doc.to<JsonObject>());

    DeviceConfig parsed = core::dmxChannelFromJson(doc.as<JsonObject>(), defaultDeviceConfig());

    assertDeviceConfigEqual(original, parsed);
}

void test_dmxChannel_legacy_binary_type_string(void)
{
    // R5 compat: "BINARY" (and "RELAY") on the wire both map to DmxType::Relay.
    JsonDocument doc;
    doc["type"] = "BINARY";
    DeviceConfig fromBinary = core::dmxChannelFromJson(doc.as<JsonObject>(), defaultDeviceConfig());
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Relay), static_cast<int>(fromBinary.type));

    doc["type"] = "RELAY";
    DeviceConfig fromRelay = core::dmxChannelFromJson(doc.as<JsonObject>(), defaultDeviceConfig());
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Relay), static_cast<int>(fromRelay.type));

    // toJson always serializes Relay back out as "BINARY" (compat contract).
    JsonDocument out;
    core::dmxChannelToJson(fromRelay, out.to<JsonObject>());
    TEST_ASSERT_EQUAL_STRING("BINARY", out["type"].as<const char *>());
}

void test_dmxChannel_defaults_applied_when_missing(void)
{
    JsonDocument doc;
    JsonObject empty = doc.to<JsonObject>();

    DeviceConfig defaults = defaultDeviceConfig();
    DeviceConfig parsed = core::dmxChannelFromJson(empty, defaults);

    TEST_ASSERT_EQUAL(defaults.channel, parsed.channel);
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Disabled), static_cast<int>(parsed.type));
    TEST_ASSERT_EQUAL(defaults.threshold, parsed.threshold);
    TEST_ASSERT_EQUAL(defaults.pulse, parsed.pulse);
    TEST_ASSERT_EQUAL(defaults.multiplier, parsed.multiplier);
    TEST_ASSERT_EQUAL(defaults.pin, parsed.pin);
    // Missing "level" never matches "high" -> LOW, regardless of defaults.level.
    TEST_ASSERT_EQUAL(LOW_STATE, parsed.level);
    TEST_ASSERT_EQUAL(defaults.blackout, parsed.blackout);
}

void test_hardware_roundtrip(void)
{
    HardwareConfig original;
    original.pwmFreq = 5000;
    original.ledPin = 13;
    original.buttonPin = 4;
    original.longPressDelay = 3000;
    original.wifiPowerSave = true;
    original.authEnabled = true;
    original.authUser = "admin";
    original.authPass = "s3cr3t";

    JsonDocument doc;
    core::hardwareToJson(original, doc.to<JsonObject>(), /*includeSecrets=*/true);

    HardwareConfig defaults{};
    HardwareConfig parsed = core::hardwareFromJson(doc.as<JsonObject>(), defaults);

    TEST_ASSERT_EQUAL(original.pwmFreq, parsed.pwmFreq);
    TEST_ASSERT_EQUAL(original.ledPin, parsed.ledPin);
    TEST_ASSERT_EQUAL(original.buttonPin, parsed.buttonPin);
    TEST_ASSERT_EQUAL(original.longPressDelay, parsed.longPressDelay);
    TEST_ASSERT_EQUAL(original.wifiPowerSave, parsed.wifiPowerSave);
    TEST_ASSERT_EQUAL(original.authEnabled, parsed.authEnabled);
    TEST_ASSERT_EQUAL_STRING(original.authUser.c_str(), parsed.authUser.c_str());
    TEST_ASSERT_EQUAL_STRING(original.authPass.c_str(), parsed.authPass.c_str());
}

void test_hardware_auth_defaults_to_off(void)
{
    // R5 compat: an "hw" object that predates authEnabled/authUser/authPass
    // (no such keys at all) must parse with auth disabled.
    JsonDocument doc;
    doc["freq"] = 2000;
    doc["ledPin"] = 2;
    doc["buttonPin"] = 0;
    doc["longPressDelay"] = 5000;

    HardwareConfig parsed = core::hardwareFromJson(doc.as<JsonObject>(), HardwareConfig{});

    TEST_ASSERT_FALSE(parsed.authEnabled);
    TEST_ASSERT_EQUAL_STRING("", parsed.authUser.c_str());
    TEST_ASSERT_EQUAL_STRING("", parsed.authPass.c_str());
    // An "hw" object that predates wifiPowerSave must default to false
    // (radio always on / power save disabled).
    TEST_ASSERT_FALSE(parsed.wifiPowerSave);
}

void test_hardware_partial_update_keeps_defaults(void)
{
    JsonDocument doc;
    doc["freq"] = 2000;
    // ledPin/buttonPin/longPressDelay intentionally absent.

    HardwareConfig defaults;
    defaults.pwmFreq = 1000;
    defaults.ledPin = 2;
    defaults.buttonPin = 0;
    defaults.longPressDelay = 5000;

    HardwareConfig parsed = core::hardwareFromJson(doc.as<JsonObject>(), defaults);

    TEST_ASSERT_EQUAL(2000, parsed.pwmFreq);
    TEST_ASSERT_EQUAL(defaults.ledPin, parsed.ledPin);
    TEST_ASSERT_EQUAL(defaults.buttonPin, parsed.buttonPin);
    TEST_ASSERT_EQUAL(defaults.longPressDelay, parsed.longPressDelay);
}

// A full-Config-shaped JSON doc (dmx[] + hw), pushed through the codec
// functions for every entry, save -> load -> deep-equal.
void test_full_config_shaped_doc_roundtrip(void)
{
    std::vector<DeviceConfig> dmxOriginal = {
        sampleDeviceConfig(),
        defaultDeviceConfig(),
    };
    HardwareConfig hwOriginal;
    hwOriginal.pwmFreq = 1500;
    hwOriginal.ledPin = 16;
    hwOriginal.buttonPin = 1;
    hwOriginal.longPressDelay = 4000;

    // Serialize, as configToJson would.
    JsonDocument doc;
    JsonArray dmxArr = doc["dmx"].to<JsonArray>();
    for (const auto &ch : dmxOriginal)
        core::dmxChannelToJson(ch, dmxArr.add<JsonObject>());
    core::hardwareToJson(hwOriginal, doc["hw"].to<JsonObject>(), /*includeSecrets=*/true);

    // Round-trip through a serialized string, as save()/load() would.
    std::string serialized;
    serializeJson(doc, serialized);
    JsonDocument loaded;
    DeserializationError err = deserializeJson(loaded, serialized);
    TEST_ASSERT_FALSE(err);

    // Deserialize, as configFromJson would.
    std::vector<DeviceConfig> dmxParsed;
    DeviceConfig defaults = defaultDeviceConfig();
    for (JsonObject ch : loaded["dmx"].as<JsonArray>())
        dmxParsed.push_back(core::dmxChannelFromJson(ch, defaults));
    HardwareConfig hwParsed = core::hardwareFromJson(loaded["hw"], HardwareConfig{});

    TEST_ASSERT_EQUAL(dmxOriginal.size(), dmxParsed.size());
    for (size_t i = 0; i < dmxOriginal.size(); i++)
        assertDeviceConfigEqual(dmxOriginal[i], dmxParsed[i]);

    TEST_ASSERT_EQUAL(hwOriginal.pwmFreq, hwParsed.pwmFreq);
    TEST_ASSERT_EQUAL(hwOriginal.ledPin, hwParsed.ledPin);
    TEST_ASSERT_EQUAL(hwOriginal.buttonPin, hwParsed.buttonPin);
    TEST_ASSERT_EQUAL(hwOriginal.longPressDelay, hwParsed.longPressDelay);
}

static void test_hardware_tojson_redacts_authpass_without_secrets()
{
    HardwareConfig hw{};
    hw.pwmFreq = 600;
    hw.authEnabled = true;
    hw.authUser = "admin";
    hw.authPass = "hunter2";

    JsonDocument redacted;
    core::hardwareToJson(hw, redacted.to<JsonObject>(), /*includeSecrets=*/false);
    TEST_ASSERT_EQUAL_STRING("", redacted["authPass"] | "MISSING");
    TEST_ASSERT_EQUAL_STRING("admin", redacted["authUser"] | "");

    JsonDocument full;
    core::hardwareToJson(hw, full.to<JsonObject>(), /*includeSecrets=*/true);
    TEST_ASSERT_EQUAL_STRING("hunter2", full["authPass"] | "");
}

static void test_hardware_fromjson_empty_authpass_means_unchanged()
{
    HardwareConfig defaults{};
    defaults.authPass = "keepme";

    JsonDocument doc;
    deserializeJson(doc, "{\"authPass\":\"\"}");
    HardwareConfig hw = core::hardwareFromJson(doc.as<JsonVariantConst>(), defaults);
    TEST_ASSERT_EQUAL_STRING("keepme", hw.authPass.c_str());

    JsonDocument doc2;
    deserializeJson(doc2, "{\"authPass\":\"newpass\"}");
    HardwareConfig hw2 = core::hardwareFromJson(doc2.as<JsonVariantConst>(), defaults);
    TEST_ASSERT_EQUAL_STRING("newpass", hw2.authPass.c_str());
}

static void test_isValidGpio()
{
    // ESP8266: GPIO 0-5 and 12-16 are usable; 6-11 are the flash pins.
    TEST_ASSERT_TRUE(core::isValidGpio(0, false));
    TEST_ASSERT_TRUE(core::isValidGpio(5, false));
    TEST_ASSERT_FALSE(core::isValidGpio(6, false));
    TEST_ASSERT_FALSE(core::isValidGpio(11, false));
    TEST_ASSERT_TRUE(core::isValidGpio(12, false));
    TEST_ASSERT_TRUE(core::isValidGpio(16, false));
    TEST_ASSERT_FALSE(core::isValidGpio(17, false));
    // ESP32 family: 0-48 exists across classic/S2/S3.
    TEST_ASSERT_TRUE(core::isValidGpio(0, true));
    TEST_ASSERT_TRUE(core::isValidGpio(48, true));
    TEST_ASSERT_FALSE(core::isValidGpio(49, true));
}

void test_strip_fields_round_trip(void)
{
    JsonDocument in;
    deserializeJson(in, R"({"channel":1,"type":"STRIP","pin":3,"level":"LOW","multiplier":1,"pulse":10,"threshold":127,"blackout":true,"length":120,"colorOrder":"BGR","effects":{"fire":{"sparking":60}}})");
    DeviceConfig defaults;
    DeviceConfig cfg = core::dmxChannelFromJson(in.as<JsonVariantConst>(), defaults);
    TEST_ASSERT_EQUAL(static_cast<int>(DmxType::Strip), static_cast<int>(cfg.type));
    TEST_ASSERT_EQUAL(120, cfg.length);
    TEST_ASSERT_EQUAL(static_cast<int>(core::strip::ColorOrder::BGR), static_cast<int>(cfg.colorOrder));
    TEST_ASSERT_EQUAL(1, cfg.effects.size());
    TEST_ASSERT_EQUAL_STRING("fire", cfg.effects[0].effect.c_str());
    TEST_ASSERT_EQUAL_STRING("sparking", cfg.effects[0].key.c_str());
    TEST_ASSERT_EQUAL(60, cfg.effects[0].value);

    JsonDocument out;
    core::dmxChannelToJson(cfg, out.to<JsonObject>());
    std::string a, b;
    serializeJson(in, a);
    serializeJson(out, b);
    TEST_ASSERT_EQUAL_STRING(a.c_str(), b.c_str());
}

void test_strip_defaults_when_missing(void)
{
    JsonDocument in;
    deserializeJson(in, R"({"channel":1,"type":"STRIP"})");
    DeviceConfig defaults;
    DeviceConfig cfg = core::dmxChannelFromJson(in.as<JsonVariantConst>(), defaults);
    TEST_ASSERT_EQUAL(60, cfg.length);
    TEST_ASSERT_EQUAL(static_cast<int>(core::strip::ColorOrder::GRB), static_cast<int>(cfg.colorOrder));
    TEST_ASSERT_TRUE(cfg.effects.empty());
    JsonDocument out;
    core::dmxChannelToJson(cfg, out.to<JsonObject>());
    TEST_ASSERT_TRUE(out["effects"].isNull());
    TEST_ASSERT_EQUAL(60, out["length"].as<int>());
    TEST_ASSERT_EQUAL_STRING("GRB", out["colorOrder"].as<const char *>());
}

void test_strip_length_clamped(void)
{
    DeviceConfig defaults;
    JsonDocument a, b;
    deserializeJson(a, R"({"type":"STRIP","length":0})");
    deserializeJson(b, R"({"type":"STRIP","length":5000})");
    TEST_ASSERT_EQUAL(1, core::dmxChannelFromJson(a.as<JsonVariantConst>(), defaults).length);
    TEST_ASSERT_EQUAL(300, core::dmxChannelFromJson(b.as<JsonVariantConst>(), defaults).length);
}

void test_strip_effects_non_int_skipped(void)
{
    DeviceConfig defaults;
    JsonDocument a;
    deserializeJson(a, R"({"type":"STRIP","effects":{"fire":{"sparking":"hot"},"spark":"x"}})");
    TEST_ASSERT_TRUE(core::dmxChannelFromJson(a.as<JsonVariantConst>(), defaults).effects.empty());
}

void test_effects_several_params_per_effect_round_trip(void)
{
    // Regression: serializing used to replace the effect's object for each
    // param, so only the last param of an effect survived a save.
    core::DeviceConfig defaults;
    JsonDocument in;
    deserializeJson(in, R"({"type":"DMX_EFFECT","channel":1,"effects":{"embers":{"redChannel":15,"greenChannel":16,"blueChannel":17,"dimmerChannel":14},"blink":{"channel":20}}})");
    core::DeviceConfig cfg = core::dmxChannelFromJson(in.as<JsonVariantConst>(), defaults);
    TEST_ASSERT_EQUAL(5, cfg.effects.size());

    JsonDocument out;
    core::dmxChannelToJson(cfg, out.to<JsonObject>());
    TEST_ASSERT_EQUAL(15, out["effects"]["embers"]["redChannel"].as<int>());
    TEST_ASSERT_EQUAL(16, out["effects"]["embers"]["greenChannel"].as<int>());
    TEST_ASSERT_EQUAL(17, out["effects"]["embers"]["blueChannel"].as<int>());
    TEST_ASSERT_EQUAL(14, out["effects"]["embers"]["dimmerChannel"].as<int>());
    TEST_ASSERT_EQUAL(20, out["effects"]["blink"]["channel"].as<int>());

    core::DeviceConfig back = core::dmxChannelFromJson(out.as<JsonVariantConst>(), defaults);
    TEST_ASSERT_EQUAL(5, back.effects.size());
}

void test_full_esp8266_config_fits_buffer(void)
{
    JsonDocument doc;
    JsonObject hwObj = doc["hw"].to<JsonObject>();
    HardwareConfig hw;
    hw.pwmFreq = 1000;
    hw.ledPin = 16;
    hw.buttonPin = 0;
    hw.longPressDelay = 5000;
    hw.authEnabled = true;
    hw.authUser = std::string(31, 'u');
    hw.authPass = std::string(31, 'p');
    core::hardwareToJson(hw, hwObj, true);
    doc["configVersion"] = 1;
    doc["_needReboot"] = false;
    doc["host"] = std::string(31, 'h');
    doc["universe"] = 0;
    JsonArray arr = doc["dmx"].to<JsonArray>();
    DeviceConfig strip;
    strip.channel = 1;
    strip.type = DmxType::Strip;
    strip.pin = 3;
    strip.length = 300;
    strip.colorOrder = core::strip::ColorOrder::BGR;
    const char *fire[] = {"sparking", "flames", "minWidth", "maxWidth", "minHeat", "maxHeat"};
    const char *spark[] = {"sparking", "count", "fadeFrames", "minBrightness", "maxBrightness"};
    const char *wonder[] = {"chases", "chaseSpeed", "sparks", "sparking"};
    for (const char *k : fire)
        strip.effects.push_back({"fire", k, 255});
    for (const char *k : spark)
        strip.effects.push_back({"spark", k, 255});
    for (const char *k : wonder)
        strip.effects.push_back({"wonder", k, 255});
    core::dmxChannelToJson(strip, arr.add<JsonObject>());
    for (int i = 0; i < 3; i++)
    {
        DeviceConfig d = sampleDeviceConfig();
        d.channel = 10 + i * 2;
        core::dmxChannelToJson(d, arr.add<JsonObject>());
    }
    size_t n = measureJson(doc);
    printf("measured config JSON size: %zu\n", n);
    TEST_ASSERT_LESS_THAN(2048, n);
}

int main(int argc, char **argv)
{
    UNITY_BEGIN();
    RUN_TEST(test_dmxChannel_roundtrip_full_fields);
    RUN_TEST(test_dmxChannel_legacy_binary_type_string);
    RUN_TEST(test_dmxChannel_defaults_applied_when_missing);
    RUN_TEST(test_hardware_roundtrip);
    RUN_TEST(test_hardware_auth_defaults_to_off);
    RUN_TEST(test_hardware_partial_update_keeps_defaults);
    RUN_TEST(test_full_config_shaped_doc_roundtrip);
    RUN_TEST(test_hardware_tojson_redacts_authpass_without_secrets);
    RUN_TEST(test_hardware_fromjson_empty_authpass_means_unchanged);
    RUN_TEST(test_isValidGpio);
    RUN_TEST(test_strip_fields_round_trip);
    RUN_TEST(test_strip_defaults_when_missing);
    RUN_TEST(test_strip_length_clamped);
    RUN_TEST(test_strip_effects_non_int_skipped);
    RUN_TEST(test_effects_several_params_per_effect_round_trip);
    RUN_TEST(test_full_esp8266_config_fits_buffer);
    return UNITY_END();
}
