#include <unity.h>

#include "core/strip/color.h"

using namespace core::strip;

void setUp(void) {}
void tearDown(void) {}

static void assertRgb(Rgb expected, Rgb actual)
{
    TEST_ASSERT_EQUAL_UINT8(expected.r, actual.r);
    TEST_ASSERT_EQUAL_UINT8(expected.g, actual.g);
    TEST_ASSERT_EQUAL_UINT8(expected.b, actual.b);
}

void test_heat_color_matches_fastled(void)
{
    assertRgb(Rgb{0, 0, 0}, heatColor(0));
    assertRgb(Rgb{255, 0, 0}, heatColor(85));
    assertRgb(Rgb{255, 192, 0}, heatColor(150));
    assertRgb(Rgb{255, 255, 252}, heatColor(255));
}

void test_dim_matches_neopixelbus(void)
{
    assertRgb(Rgb{255, 128, 0}, dim(Rgb{255, 128, 0}, 255));
    assertRgb(Rgb{127, 64, 0}, dim(Rgb{255, 128, 0}, 127));
    assertRgb(Rgb{0, 0, 0}, dim(Rgb{200, 200, 200}, 0));
}

void test_blend_endpoints_and_midpoint(void)
{
    TEST_ASSERT_TRUE(blend(BLACK, WHITE, 0.0f) == BLACK);
    TEST_ASSERT_TRUE(blend(BLACK, WHITE, 1.0f) == WHITE);
    TEST_ASSERT_TRUE(blend(BLACK, WHITE, 0.5f) == (Rgb{127, 127, 127}));
}

void test_color_order_round_trip(void)
{
    const ColorOrder all[] = {ColorOrder::RGB, ColorOrder::RBG, ColorOrder::GRB,
                              ColorOrder::GBR, ColorOrder::BRG, ColorOrder::BGR};
    for (ColorOrder o : all)
        TEST_ASSERT_TRUE(colorOrderFromWire(toWireString(o)) == o);
    TEST_ASSERT_TRUE(colorOrderFromWire("xyz") == ColorOrder::GRB);
    TEST_ASSERT_TRUE(colorOrderFromWire(nullptr) == ColorOrder::GRB);
}

static void checkOrder(ColorOrder o, uint8_t a, uint8_t b, uint8_t c)
{
    uint8_t out[3];
    applyOrder(o, Rgb{1, 2, 3}, out);
    TEST_ASSERT_EQUAL_UINT8(a, out[0]);
    TEST_ASSERT_EQUAL_UINT8(b, out[1]);
    TEST_ASSERT_EQUAL_UINT8(c, out[2]);
}

void test_apply_order_permutes_bytes(void)
{
    checkOrder(ColorOrder::RGB, 1, 2, 3);
    checkOrder(ColorOrder::GRB, 2, 1, 3);
    checkOrder(ColorOrder::BGR, 3, 2, 1);
    checkOrder(ColorOrder::BRG, 3, 1, 2);
    checkOrder(ColorOrder::RBG, 1, 3, 2);
    checkOrder(ColorOrder::GBR, 2, 3, 1);
}

void test_rng_deterministic_and_bounded(void)
{
    Rng a(42), b(42);
    for (int i = 0; i < 1000; i++)
        TEST_ASSERT_EQUAL_UINT8(a.random8(), b.random8());

    Rng r(7);
    for (int i = 0; i < 1000; i++)
    {
        TEST_ASSERT_TRUE(r.random8(10) < 10);
        uint8_t v = r.random8(4, 10);
        TEST_ASSERT_TRUE(v >= 4 && v < 10);
        TEST_ASSERT_TRUE(r.random16(300) < 300);
    }
    TEST_ASSERT_EQUAL_UINT8(10, r.random8(10, 4));

    Rng z(0);
    bool nonZero = false;
    for (int i = 0; i < 16; i++)
        nonZero |= z.random8() != 0;
    TEST_ASSERT_TRUE(nonZero);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_heat_color_matches_fastled);
    RUN_TEST(test_dim_matches_neopixelbus);
    RUN_TEST(test_blend_endpoints_and_midpoint);
    RUN_TEST(test_color_order_round_trip);
    RUN_TEST(test_apply_order_permutes_bytes);
    RUN_TEST(test_rng_deterministic_and_bounded);
    return UNITY_END();
}
