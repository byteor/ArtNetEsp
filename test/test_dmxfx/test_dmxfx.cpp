#include <unity.h>

#include <cstring>
#include <map>
#include <vector>

#include "core/dmxfx/dmxFxController.h"
#include "core/dmxfx/dmxFxRules.h"

using namespace core;
using namespace core::dmxfx;

void setUp(void) {}
void tearDown(void) {}

// Records every write; `last` holds the latest value per channel.
struct RecOut : DmxOut
{
    std::map<uint16_t, uint8_t> last;
    int writes = 0;
    void set(uint16_t ch, uint8_t v) override
    {
        last[ch] = v;
        writes++;
    }
    int at(uint16_t ch) const
    {
        auto it = last.find(ch);
        return it == last.end() ? -1 : it->second;
    }
    void reset()
    {
        last.clear();
        writes = 0;
    }
};

// --- registry: DMX values are a permanent wire contract ---------------------

void test_registry_golden_values(void)
{
    const EffectInfo *blink = findEffectByDmxValue(1);
    TEST_ASSERT_NOT_NULL(blink);
    TEST_ASSERT_EQUAL_STRING("blink", blink->id);
    TEST_ASSERT_EQUAL_PTR(blink, findEffectById("blink"));
    TEST_ASSERT_NULL(findEffectByDmxValue(0));
    TEST_ASSERT_NULL(findEffectById("nope"));
    TEST_ASSERT_NULL(findEffectById(nullptr));
}

void test_registry_values_ascending_unique_ids(void)
{
    for (size_t i = 0; i < effectCount(); i++)
    {
        TEST_ASSERT_TRUE(effects()[i].dmxValue > 0);
        if (i > 0)
            TEST_ASSERT_TRUE(effects()[i].dmxValue > effects()[i - 1].dmxValue);
        for (size_t j = i + 1; j < effectCount(); j++)
            TEST_ASSERT_TRUE(std::strcmp(effects()[i].id, effects()[j].id) != 0);
        TEST_ASSERT_TRUE(effects()[i].paramCount <= strip::MAX_EFFECT_PARAMS);
    }
}

// --- blink --------------------------------------------------------------

void test_blink_default_params(void)
{
    const EffectInfo *b = findEffectById("blink");
    int32_t p[strip::MAX_EFFECT_PARAMS];
    strip::resolveParams(*b, {}, p);
    TEST_ASSERT_EQUAL_INT32(14, p[0]);   // channel
    TEST_ASSERT_EQUAL_INT32(1000, p[1]); // periodMs
    TEST_ASSERT_EQUAL_INT32(255, p[2]);  // level
}

void test_blink_timing_defaults(void)
{
    const EffectInfo *b = findEffectById("blink");
    int32_t p[strip::MAX_EFFECT_PARAMS];
    strip::resolveParams(*b, {}, p);
    auto fx = b->create(p);
    RecOut out;
    fx->render(0, out);
    TEST_ASSERT_EQUAL_INT(255, out.at(14));
    fx->render(499, out);
    TEST_ASSERT_EQUAL_INT(255, out.at(14));
    fx->render(500, out);
    TEST_ASSERT_EQUAL_INT(0, out.at(14));
    fx->render(999, out);
    TEST_ASSERT_EQUAL_INT(0, out.at(14));
    fx->render(1000, out);
    TEST_ASSERT_EQUAL_INT(255, out.at(14));
    // writes only its own channel
    TEST_ASSERT_EQUAL_UINT32(1, out.last.size());
}

void test_blink_param_overrides_and_clamp(void)
{
    const EffectInfo *b = findEffectById("blink");
    std::vector<strip::StripParam> stored = {
        {"blink", "channel", 20}, {"blink", "periodMs", 200}, {"blink", "level", 9999}};
    int32_t p[strip::MAX_EFFECT_PARAMS];
    strip::resolveParams(*b, stored, p);
    TEST_ASSERT_EQUAL_INT32(255, p[2]); // clamped to max
    auto fx = b->create(p);
    RecOut out;
    fx->render(99, out);
    TEST_ASSERT_EQUAL_INT(255, out.at(20));
    fx->render(100, out);
    TEST_ASSERT_EQUAL_INT(0, out.at(20));
    TEST_ASSERT_EQUAL_INT(-1, out.at(14));
}

// --- controller ---------------------------------------------------------

void test_controller_initially_off_writes_nothing(void)
{
    DmxFxController c({});
    RecOut out;
    c.render(1000, out);
    TEST_ASSERT_FALSE(c.isOn());
    TEST_ASSERT_EQUAL_UINT8(0, c.value());
    TEST_ASSERT_EQUAL_INT(0, out.writes);
}

void test_controller_value_selects_and_times_from_start(void)
{
    DmxFxController c({});
    RecOut out;
    c.setValue(1);
    TEST_ASSERT_TRUE(c.isOn());
    TEST_ASSERT_EQUAL_STRING("blink", c.active()->id);
    c.render(5000, out); // first render = effect time 0 -> on
    TEST_ASSERT_EQUAL_INT(255, out.at(14));
    c.render(5500, out);
    TEST_ASSERT_EQUAL_INT(0, out.at(14));
}

void test_controller_off_releases_touched_channels_once(void)
{
    DmxFxController c({});
    RecOut out;
    c.setValue(1);
    c.render(0, out); // ch14 = 255
    c.setValue(0);
    TEST_ASSERT_FALSE(c.isOn());
    out.reset();
    c.render(10, out);
    TEST_ASSERT_EQUAL_INT(0, out.at(14)); // released to 0
    TEST_ASSERT_EQUAL_INT(1, out.writes);
    out.reset();
    c.render(20, out); // nothing left to release
    TEST_ASSERT_EQUAL_INT(0, out.writes);
}

void test_controller_unassigned_value_is_off(void)
{
    DmxFxController c({});
    RecOut out;
    c.setValue(1);
    c.render(0, out);
    c.setValue(200);
    TEST_ASSERT_FALSE(c.isOn());
    TEST_ASSERT_EQUAL_UINT8(200, c.value());
    out.reset();
    c.render(10, out);
    TEST_ASSERT_EQUAL_INT(0, out.at(14));
}

void test_controller_same_value_does_not_restart(void)
{
    DmxFxController c({});
    RecOut out;
    c.setValue(1);
    c.render(0, out);
    const Effect *first = c.effect();
    c.setValue(1);
    TEST_ASSERT_EQUAL_PTR(first, c.effect());
    c.render(600, out); // still timed from 0 -> off phase
    TEST_ASSERT_EQUAL_INT(0, out.at(14));
}

void test_controller_reselect_restarts_timing(void)
{
    DmxFxController c({});
    RecOut out;
    c.setValue(1);
    c.render(0, out);
    c.setValue(0);
    c.render(100, out);
    c.setValue(1);
    c.render(600, out); // restarted at 600 -> on phase
    TEST_ASSERT_EQUAL_INT(255, out.at(14));
}

void test_controller_release_uses_old_channels_after_param_change(void)
{
    // A device-level config change rebuilds the controller, but within one
    // controller the release must cover whatever the effect actually wrote.
    DmxFxController c({{"blink", "channel", 30}});
    RecOut out;
    c.setValue(1);
    c.render(0, out);
    TEST_ASSERT_EQUAL_INT(255, out.at(30));
    c.setValue(0);
    out.reset();
    c.render(1, out);
    TEST_ASSERT_EQUAL_INT(0, out.at(30));
    TEST_ASSERT_EQUAL_INT(-1, out.at(14));
}

void test_controller_flip_off_and_resume(void)
{
    DmxFxController c({});
    RecOut out;
    c.flip(); // no history -> lowest effect
    TEST_ASSERT_TRUE(c.isOn());
    TEST_ASSERT_EQUAL_UINT8(1, c.value());
    c.render(0, out);
    c.flip();
    TEST_ASSERT_FALSE(c.isOn());
    out.reset();
    c.render(10, out);
    TEST_ASSERT_EQUAL_INT(0, out.at(14));
    c.setValue(0);
    c.flip(); // resumes last DMX-selected effect
    TEST_ASSERT_EQUAL_UINT8(1, c.value());
    TEST_ASSERT_TRUE(c.isOn());
}

// --- rules ----------------------------------------------------------------

static DeviceConfig dev(DmxType t, uint16_t ch = 1)
{
    DeviceConfig d;
    d.type = t;
    d.channel = ch;
    return d;
}

void test_rules_repeater_disables_all_dmx_effects(void)
{
    std::vector<DeviceConfig> dmx = {dev(DmxType::DmxEffect, 1), dev(DmxType::Repeater),
                                     dev(DmxType::DmxEffect, 2), dev(DmxType::Relay)};
    TEST_ASSERT_EQUAL_UINT32(2, validateDmxEffects(dmx));
    TEST_ASSERT_TRUE(dmx[0].type == DmxType::Disabled);
    TEST_ASSERT_TRUE(dmx[1].type == DmxType::Repeater);
    TEST_ASSERT_TRUE(dmx[2].type == DmxType::Disabled);
    TEST_ASSERT_TRUE(dmx[3].type == DmxType::Relay);
}

void test_rules_multiple_dmx_effects_allowed_without_repeater(void)
{
    std::vector<DeviceConfig> dmx = {dev(DmxType::DmxEffect, 1), dev(DmxType::DmxEffect, 2),
                                     dev(DmxType::Disabled)};
    TEST_ASSERT_EQUAL_UINT32(0, validateDmxEffects(dmx));
    TEST_ASSERT_TRUE(dmx[0].type == DmxType::DmxEffect);
    TEST_ASSERT_TRUE(dmx[1].type == DmxType::DmxEffect);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_registry_golden_values);
    RUN_TEST(test_registry_values_ascending_unique_ids);
    RUN_TEST(test_blink_default_params);
    RUN_TEST(test_blink_timing_defaults);
    RUN_TEST(test_blink_param_overrides_and_clamp);
    RUN_TEST(test_controller_initially_off_writes_nothing);
    RUN_TEST(test_controller_value_selects_and_times_from_start);
    RUN_TEST(test_controller_off_releases_touched_channels_once);
    RUN_TEST(test_controller_unassigned_value_is_off);
    RUN_TEST(test_controller_same_value_does_not_restart);
    RUN_TEST(test_controller_reselect_restarts_timing);
    RUN_TEST(test_controller_release_uses_old_channels_after_param_change);
    RUN_TEST(test_controller_flip_off_and_resume);
    RUN_TEST(test_rules_repeater_disables_all_dmx_effects);
    RUN_TEST(test_rules_multiple_dmx_effects_allowed_without_repeater);
    return UNITY_END();
}
