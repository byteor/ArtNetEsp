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
    const EffectInfo *embers = findEffectByDmxValue(2);
    TEST_ASSERT_NOT_NULL(embers);
    TEST_ASSERT_EQUAL_STRING("embers", embers->id);
    TEST_ASSERT_EQUAL_PTR(embers, findEffectById("embers"));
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
    TEST_ASSERT_EQUAL_INT32(15, p[3]);   // holdChannel
    TEST_ASSERT_EQUAL_INT32(255, p[4]);  // holdLevel
}

void test_blink_timing_defaults(void)
{
    const EffectInfo *b = findEffectById("blink");
    int32_t p[strip::MAX_EFFECT_PARAMS];
    strip::resolveParams(*b, {}, p);
    auto fx = b->create(p);
    strip::Rng rng(1);
    RecOut out;
    fx->render(0, out, rng);
    TEST_ASSERT_EQUAL_INT(255, out.at(14));
    fx->render(499, out, rng);
    TEST_ASSERT_EQUAL_INT(255, out.at(14));
    fx->render(500, out, rng);
    TEST_ASSERT_EQUAL_INT(0, out.at(14));
    fx->render(999, out, rng);
    TEST_ASSERT_EQUAL_INT(0, out.at(14));
    fx->render(1000, out, rng);
    TEST_ASSERT_EQUAL_INT(255, out.at(14));
    TEST_ASSERT_EQUAL_INT(255, out.at(15)); // steady channel, every phase
    // writes only its own channels
    TEST_ASSERT_EQUAL_UINT32(2, out.last.size());
}

void test_blink_hold_channel_zero_disables_it(void)
{
    const EffectInfo *b = findEffectById("blink");
    std::vector<strip::StripParam> stored = {{"blink", "holdChannel", 0}};
    int32_t p[strip::MAX_EFFECT_PARAMS];
    strip::resolveParams(*b, stored, p);
    auto fx = b->create(p);
    strip::Rng rng(1);
    RecOut out;
    fx->render(0, out, rng);
    TEST_ASSERT_EQUAL_INT(1, out.writes);
    TEST_ASSERT_EQUAL_INT(-1, out.at(15));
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
    strip::Rng rng(1);
    RecOut out;
    fx->render(99, out, rng);
    TEST_ASSERT_EQUAL_INT(255, out.at(20));
    fx->render(100, out, rng);
    TEST_ASSERT_EQUAL_INT(0, out.at(20));
    TEST_ASSERT_EQUAL_INT(-1, out.at(14));
}

// --- embers -------------------------------------------------------------

void test_embers_default_params(void)
{
    const EffectInfo *e = findEffectById("embers");
    int32_t p[strip::MAX_EFFECT_PARAMS];
    strip::resolveParams(*e, {}, p);
    const int32_t expected[] = {16, 17, 18, 19, 255, 60, 230, 30, 2500, 25};
    TEST_ASSERT_EQUAL_INT32_ARRAY(expected, p, 10);
}

// Renders `ms` of the effect every 20 ms and checks the fire-colour rules on
// every frame: red within [minLevel, maxLevel], green never above ~70% of red
// (red..yellow, never green), blue 0, dimmer held at brightness.
static void runEmbers(const std::vector<strip::StripParam> &stored, uint32_t seed, uint32_t ms, int &minR, int &maxR,
                      int &maxHue)
{
    const EffectInfo *e = findEffectById("embers");
    int32_t p[strip::MAX_EFFECT_PARAMS];
    strip::resolveParams(*e, stored, p);
    auto fx = e->create(p);
    strip::Rng rng(seed);
    RecOut out;
    minR = 255;
    maxR = 0;
    maxHue = 0;
    for (uint32_t t = 0; t <= ms; t += 20)
    {
        fx->render(t, out, rng);
        int r = out.at(p[0]), g = out.at(p[1]);
        TEST_ASSERT_TRUE(r >= p[5] && r <= p[6]); // within [minLevel, maxLevel]
        TEST_ASSERT_TRUE(g >= 0 && g * 255 <= r * 180);
        TEST_ASSERT_EQUAL_INT(0, out.at(p[2]));
        TEST_ASSERT_EQUAL_INT(p[4], out.at(p[3]));
        minR = r < minR ? r : minR;
        maxR = r > maxR ? r : maxR;
        if (r > 0 && g * 100 / r > maxHue)
            maxHue = g * 100 / r;
    }
}

void test_embers_stays_in_fire_colours_and_varies(void)
{
    int minR, maxR, maxHue;
    runEmbers({}, 12345, 30000, minR, maxR, maxHue);
    TEST_ASSERT_TRUE(maxR - minR > 100); // dark glow to bright
    TEST_ASSERT_TRUE(maxHue > 50);       // reaches yellowish
}

void test_embers_brightness_and_channels_from_settings(void)
{
    int minR, maxR, maxHue;
    std::vector<strip::StripParam> stored = {{"embers", "redChannel", 1}, {"embers", "greenChannel", 2}, {"embers", "blueChannel", 3}, {"embers", "dimmerChannel", 4}, {"embers", "brightness", 77}, {"embers", "minLevel", 120}};
    runEmbers(stored, 7, 10000, minR, maxR, maxHue);
    TEST_ASSERT_TRUE(minR >= 120);
}

void test_embers_zero_channel_not_written(void)
{
    const EffectInfo *e = findEffectById("embers");
    std::vector<strip::StripParam> stored = {{"embers", "blueChannel", 0}, {"embers", "dimmerChannel", 0}};
    int32_t p[strip::MAX_EFFECT_PARAMS];
    strip::resolveParams(*e, stored, p);
    auto fx = e->create(p);
    strip::Rng rng(1);
    RecOut out;
    fx->render(0, out, rng);
    fx->render(500, out, rng);
    TEST_ASSERT_EQUAL_UINT32(2, out.last.size()); // red + green only
}

void test_embers_changes_smoothly_without_flares(void)
{
    // With flares off, consecutive 20 ms frames move only a little: a step
    // changes the level by at most variation (+ the pull to the middle) over
    // at least changeMs/3.
    const EffectInfo *e = findEffectById("embers");
    std::vector<strip::StripParam> stored = {{"embers", "flareChance", 0}, {"embers", "changeMs", 3000}};
    int32_t p[strip::MAX_EFFECT_PARAMS];
    strip::resolveParams(*e, stored, p);
    auto fx = e->create(p);
    strip::Rng rng(99);
    RecOut out;
    int prev = -1, changes = 0;
    for (uint32_t t = 0; t <= 20000; t += 20)
    {
        fx->render(t, out, rng);
        int r = out.at(16);
        if (prev >= 0)
        {
            int d = r > prev ? r - prev : prev - r;
            TEST_ASSERT_TRUE(d <= 12);
            changes += d ? 1 : 0;
        }
        prev = r;
    }
    TEST_ASSERT_TRUE(changes > 100); // it keeps moving
}

void test_embers_defaults_never_change_fast(void)
{
    // With defaults (flares on), red and green never move more than 60 levels
    // in any half second (measured worst: red 34, green 51 - green moves more
    // because colour follows heat) - a regression guard against the old
    // back-to-back flares that snapped dark red to bright yellow (112 levels
    // in 0.4 s).
    const EffectInfo *e = findEffectById("embers");
    int32_t p[strip::MAX_EFFECT_PARAMS];
    strip::resolveParams(*e, {}, p);
    for (uint32_t seed = 1; seed <= 20; seed++)
    {
        auto fx = e->create(p);
        strip::Rng rng(seed);
        RecOut out;
        const int W = 25; // 25 frames x 20 ms = 0.5 s
        int r[W] = {}, g[W] = {};
        for (int n = 0; n <= 6000; n++) // 2 minutes
        {
            fx->render(static_cast<uint32_t>(n) * 20, out, rng);
            int nr = out.at(16), ng = out.at(17);
            if (n >= W)
            {
                int dr = nr - r[n % W], dg = ng - g[n % W];
                TEST_ASSERT_TRUE(dr <= 60 && dr >= -60);
                TEST_ASSERT_TRUE(dg <= 60 && dg >= -60);
            }
            r[n % W] = nr;
            g[n % W] = ng;
        }
    }
}

void test_embers_same_seed_same_output(void)
{
    int a1, a2, a3, b1, b2, b3;
    runEmbers({}, 42, 5000, a1, a2, a3);
    runEmbers({}, 42, 5000, b1, b2, b3);
    TEST_ASSERT_EQUAL_INT(a1, b1);
    TEST_ASSERT_EQUAL_INT(a2, b2);
    TEST_ASSERT_EQUAL_INT(a3, b3);
}

void test_controller_embers_releases_all_its_channels(void)
{
    DmxFxController c({}, 5);
    RecOut out;
    c.setValue(2);
    c.render(0, out);
    c.render(100, out);
    c.setValue(0);
    out.reset();
    c.render(120, out);
    for (uint16_t ch = 16; ch <= 19; ch++)
        TEST_ASSERT_EQUAL_INT(0, out.at(ch));
    TEST_ASSERT_EQUAL_INT(4, out.writes);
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
    TEST_ASSERT_EQUAL_INT(0, out.at(15)); // steady channel too
    TEST_ASSERT_EQUAL_INT(2, out.writes);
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
    RUN_TEST(test_blink_hold_channel_zero_disables_it);
    RUN_TEST(test_embers_default_params);
    RUN_TEST(test_embers_stays_in_fire_colours_and_varies);
    RUN_TEST(test_embers_brightness_and_channels_from_settings);
    RUN_TEST(test_embers_zero_channel_not_written);
    RUN_TEST(test_embers_changes_smoothly_without_flares);
    RUN_TEST(test_embers_defaults_never_change_fast);
    RUN_TEST(test_embers_same_seed_same_output);
    RUN_TEST(test_controller_embers_releases_all_its_channels);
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
