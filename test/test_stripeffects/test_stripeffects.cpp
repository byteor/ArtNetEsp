#include <unity.h>

#include <vector>

#include "core/strip/effectRegistry.h"
#include "core/strip/wonderEffect.h"

using namespace core::strip;

void setUp(void) {}
void tearDown(void) {}

void test_registry_dmx_values_are_permanent(void)
{
    // Golden: never change these lines; only update the nullptr line when a new effect is appended.
    TEST_ASSERT_NOT_NULL(findEffectByDmxValue(1));
    TEST_ASSERT_EQUAL_STRING("fire", findEffectByDmxValue(1)->id);
    TEST_ASSERT_NOT_NULL(findEffectByDmxValue(2));
    TEST_ASSERT_EQUAL_STRING("spark", findEffectByDmxValue(2)->id);
    TEST_ASSERT_NOT_NULL(findEffectByDmxValue(3));
    TEST_ASSERT_EQUAL_STRING("wonder", findEffectByDmxValue(3)->id);
    TEST_ASSERT_NULL(findEffectByDmxValue(0));
    TEST_ASSERT_NULL(findEffectByDmxValue(4));
    TEST_ASSERT_NOT_NULL(findEffectById("spark"));
    TEST_ASSERT_NULL(findEffectById("nosuch"));
    TEST_ASSERT_NULL(findEffectById(nullptr));
}

void test_registry_values_and_ids_unique(void)
{
    const EffectInfo *e = effects();
    size_t n = effectCount();
    TEST_ASSERT_TRUE(n >= 1);
    for (size_t i = 0; i < n; i++)
    {
        TEST_ASSERT_TRUE(e[i].dmxValue != 0);
        TEST_ASSERT_TRUE(e[i].paramCount <= MAX_EFFECT_PARAMS);
        TEST_ASSERT_NOT_NULL(e[i].create);
        for (uint8_t p = 0; p < e[i].paramCount; p++)
            TEST_ASSERT_TRUE(e[i].params[p].def >= e[i].params[p].min && e[i].params[p].def <= e[i].params[p].max);
        if (i > 0)
            TEST_ASSERT_TRUE(e[i].dmxValue > e[i - 1].dmxValue);
        for (size_t j = i + 1; j < n; j++)
        {
            TEST_ASSERT_TRUE(e[i].dmxValue != e[j].dmxValue);
            TEST_ASSERT_TRUE(std::strcmp(e[i].id, e[j].id) != 0);
        }
    }
}

void test_resolve_params_defaults_clamp_and_ignore(void)
{
    const EffectInfo *s = findEffectById("spark");
    std::vector<StripParam> stored = {{"spark", "sparking", 999}, {"spark", "bogus", 5}, {"nosuch", "count", 5}, {"spark", "count", -3}};
    int32_t out[MAX_EFFECT_PARAMS] = {};
    resolveParams(*s, stored, out);
    TEST_ASSERT_EQUAL_INT32(255, out[0]);
    TEST_ASSERT_EQUAL_INT32(1, out[1]);
    TEST_ASSERT_EQUAL_INT32(4, out[2]);
    TEST_ASSERT_EQUAL_INT32(2, out[3]);
    TEST_ASSERT_EQUAL_INT32(255, out[4]);
}

static std::unique_ptr<Effect> makeSpark(uint16_t len, int32_t sparking)
{
    const EffectInfo *s = findEffectById("spark");
    int32_t p[MAX_EFFECT_PARAMS];
    resolveParams(*s, {{"spark", "sparking", sparking}}, p);
    return s->create(len, p);
}

void test_spark_background_and_peak(void)
{
    std::vector<Rgb> f(50);
    Rng rng(1);
    auto off = makeSpark(50, 0);
    for (int i = 0; i < 10; i++)
        off->render(f.data(), 50, rng);
    for (const Rgb &c : f)
        TEST_ASSERT_TRUE(c == grey(2));

    // New spark is lit at end of frame 1 (progress = fadeFrames+1); drawn at peak on frame 2.
    Rng rng2(1);
    auto on = makeSpark(50, 255);
    on->render(f.data(), 50, rng2);
    on->render(f.data(), 50, rng2);
    bool peak = false;
    for (const Rgb &c : f)
        peak |= c == grey(255);
    TEST_ASSERT_TRUE(peak);
}

void test_spark_extreme_lengths(void)
{
    for (uint16_t len : {uint16_t(1), uint16_t(300)})
    {
        std::vector<Rgb> f(len);
        Rng rng(3);
        auto e = makeSpark(len, 255);
        for (int i = 0; i < 500; i++)
            e->render(f.data(), len, rng);
    }
}

static std::unique_ptr<Effect> makeFire(uint16_t len, const std::vector<StripParam> &stored)
{
    const EffectInfo *f = findEffectById("fire");
    int32_t p[MAX_EFFECT_PARAMS];
    resolveParams(*f, stored, p);
    return f->create(len, p);
}

void test_fire_idle_is_uniform_default_heat(void)
{
    std::vector<Rgb> f(30);
    Rng rng(1);
    auto e = makeFire(30, {{"fire", "sparking", 0}});
    for (int i = 0; i < 5; i++)
        e->render(f.data(), 30, rng);
    for (const Rgb &c : f)
        TEST_ASSERT_TRUE(c == heatColor(85));
}

void test_fire_flames_vary_heat(void)
{
    std::vector<Rgb> f(100);
    Rng rng(7);
    auto e = makeFire(100, {});
    bool varied = false;
    for (int i = 0; i < 200; i++)
    {
        e->render(f.data(), 100, rng);
        for (const Rgb &c : f)
            varied |= c != heatColor(85);
    }
    TEST_ASSERT_TRUE(varied);
}

void test_fire_min_width_above_max_width(void)
{
    std::vector<Rgb> f(60);
    Rng rng(5);
    auto e = makeFire(60, {{"fire", "minWidth", 20}, {"fire", "maxWidth", 5}, {"fire", "minHeat", 200}, {"fire", "maxHeat", 10}});
    for (int i = 0; i < 200; i++)
        e->render(f.data(), 60, rng);
}

void test_fire_extreme_lengths(void)
{
    for (uint16_t len : {uint16_t(1), uint16_t(300)})
    {
        std::vector<Rgb> f(len);
        Rng rng(3);
        auto e = makeFire(len, {{"fire", "sparking", 255}});
        for (int i = 0; i < 500; i++)
            e->render(f.data(), len, rng);
    }
}

static std::unique_ptr<WonderEffect> makeWonder(uint16_t len, std::vector<StripParam> stored)
{
    const EffectInfo *w = findEffectById("wonder");
    TEST_ASSERT_NOT_NULL(w);
    int32_t p[MAX_EFFECT_PARAMS];
    resolveParams(*w, stored, p);
    return std::unique_ptr<WonderEffect>(new WonderEffect(len, p));
}

void test_wonder_starts_at_step_zero(void)
{
    auto e = makeWonder(60, {});
    TEST_ASSERT_EQUAL_INT(0, e->currentStep());
}

void test_wonder_advances_every_20_frames(void)
{
    std::vector<Rgb> f(60);
    Rng rng(1);
    auto e = makeWonder(60, {});
    for (int i = 0; i < 20; i++)
        e->render(f.data(), 60, rng);
    TEST_ASSERT_EQUAL_INT(1, e->currentStep());
    for (int i = 20; i < 200; i++)
        e->render(f.data(), 60, rng);
    TEST_ASSERT_EQUAL_INT(10, e->currentStep());
}

void test_wonder_holds_last_step(void)
{
    std::vector<Rgb> f(60);
    Rng rng(1);
    auto e = makeWonder(60, {{"wonder", "sparking", 0}});
    for (int i = 0; i < 2000; i++)
        e->render(f.data(), 60, rng);
    TEST_ASSERT_EQUAL_INT(10, e->currentStep());
    const Rgb expect = dim(WHITE, 7);
    for (const Rgb &px : f)
        TEST_ASSERT_TRUE(px == expect);
}

void test_wonder_fades_in_green(void)
{
    std::vector<Rgb> f(60);
    Rng rng(1);
    auto e = makeWonder(60, {{"wonder", "chases", 1}});
    int g41 = -1, g60 = -1;
    for (int n = 1; n <= 60; n++)
    {
        e->render(f.data(), 60, rng);
        if (n == 41 || n == 60)
        {
            int mx = 0;
            for (const Rgb &px : f)
                mx = px.g > mx ? px.g : mx; // with one chase, its colour (red) has g == 0
            (n == 41 ? g41 : g60) = mx;
        }
    }
    TEST_ASSERT_TRUE(g60 > g41);
}

void test_wonder_extreme_lengths(void)
{
    for (uint16_t len : {uint16_t(1), uint16_t(300)})
    {
        std::vector<Rgb> f(len);
        Rng rng(3);
        auto e = makeWonder(len, {{"wonder", "sparking", 255}});
        for (int i = 0; i < 500; i++)
            e->render(f.data(), len, rng);
    }
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_registry_dmx_values_are_permanent);
    RUN_TEST(test_registry_values_and_ids_unique);
    RUN_TEST(test_resolve_params_defaults_clamp_and_ignore);
    RUN_TEST(test_spark_background_and_peak);
    RUN_TEST(test_spark_extreme_lengths);
    RUN_TEST(test_fire_idle_is_uniform_default_heat);
    RUN_TEST(test_fire_flames_vary_heat);
    RUN_TEST(test_fire_min_width_above_max_width);
    RUN_TEST(test_fire_extreme_lengths);
    RUN_TEST(test_wonder_starts_at_step_zero);
    RUN_TEST(test_wonder_advances_every_20_frames);
    RUN_TEST(test_wonder_holds_last_step);
    RUN_TEST(test_wonder_fades_in_green);
    RUN_TEST(test_wonder_extreme_lengths);
    return UNITY_END();
}
