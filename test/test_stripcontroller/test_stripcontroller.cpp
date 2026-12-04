#include <unity.h>

#include <vector>

#include "core/strip/stripController.h"

using namespace core::strip;

void setUp(void) {}
void tearDown(void) {}

static void assertAllBlack(const Rgb *frame, uint16_t n)
{
    for (uint16_t i = 0; i < n; i++)
        TEST_ASSERT_TRUE(frame[i] == BLACK);
}

static void renderN(StripController &c, Rgb *frame, int frames)
{
    for (int i = 0; i < frames; i++)
        c.render(frame);
}

void test_initial_state_is_off_and_black(void)
{
    StripController c(10, {}, 1);
    Rgb frame[10];
    renderN(c, frame, 1);
    TEST_ASSERT_FALSE(c.isOn());
    TEST_ASSERT_EQUAL_UINT8(0, c.value());
    assertAllBlack(frame, 10);
}

void test_assigned_value_selects_effect(void)
{
    StripController c(10, {}, 1);
    c.setValue(2);
    TEST_ASSERT_TRUE(c.isOn());
    TEST_ASSERT_NOT_NULL(c.active());
    TEST_ASSERT_EQUAL_STRING("spark", c.active()->id);
}

void test_unassigned_value_blanks(void)
{
    StripController c(10, {}, 1);
    c.setValue(2);
    c.setValue(77);
    Rgb frame[10];
    renderN(c, frame, 1);
    TEST_ASSERT_FALSE(c.isOn());
    TEST_ASSERT_EQUAL_UINT8(77, c.value());
    assertAllBlack(frame, 10);
}

void test_same_value_does_not_restart(void)
{
    StripController c(10, {}, 1);
    Rgb frame[10];
    c.setValue(3);
    const Effect *before = c.effect();
    TEST_ASSERT_NOT_NULL(before);
    renderN(c, frame, 30);
    c.setValue(3);
    TEST_ASSERT_TRUE(c.effect() == before);
}

void test_switch_restarts_effect(void)
{
    StripController c(10, {}, 1);
    Rgb frame[10];
    c.setValue(3);
    const Effect *first = c.effect();
    renderN(c, frame, 30);
    c.setValue(1);
    c.setValue(3);
    TEST_ASSERT_NOT_NULL(c.effect());
    TEST_ASSERT_TRUE(c.effect() != first);
}

void test_rapid_value_changes_end_on_last(void)
{
    StripController c(10, {}, 1);
    Rgb frame[10];
    const uint8_t seq[] = {0, 1, 2, 3, 7, 3};
    for (uint8_t v : seq)
    {
        c.setValue(v);
        renderN(c, frame, 1);
    }
    TEST_ASSERT_TRUE(c.isOn());
    TEST_ASSERT_EQUAL_STRING("wonder", c.active()->id);
}

void test_flip_off_and_resume(void)
{
    StripController c(10, {}, 1);
    c.setValue(1);
    c.flip();
    TEST_ASSERT_FALSE(c.isOn());
    TEST_ASSERT_EQUAL_UINT8(0, c.value());
    c.flip();
    TEST_ASSERT_TRUE(c.isOn());
    TEST_ASSERT_EQUAL_STRING("fire", c.active()->id);
    TEST_ASSERT_EQUAL_UINT8(1, c.value());
}

void test_flip_resumes_last_dmx_selected_after_blank(void)
{
    StripController a(10, {}, 1);
    a.setValue(2);
    a.setValue(0);
    a.flip();
    TEST_ASSERT_TRUE(a.isOn());
    TEST_ASSERT_EQUAL_STRING("spark", a.active()->id);
    TEST_ASSERT_EQUAL_UINT8(2, a.value());

    StripController b(10, {}, 1);
    b.setValue(1);
    b.flip();
    b.setValue(3);
    b.setValue(0);
    b.flip();
    TEST_ASSERT_TRUE(b.isOn());
    TEST_ASSERT_EQUAL_STRING("wonder", b.active()->id);
    TEST_ASSERT_EQUAL_UINT8(3, b.value());
}

void test_flip_with_no_history_picks_lowest(void)
{
    StripController c(10, {}, 1);
    c.flip();
    TEST_ASSERT_TRUE(c.isOn());
    TEST_ASSERT_NOT_NULL(c.active());
    TEST_ASSERT_EQUAL_UINT8(1, c.active()->dmxValue);
    TEST_ASSERT_EQUAL_UINT8(1, c.value());
}

void test_length_clamped(void)
{
    TEST_ASSERT_EQUAL_UINT16(1, StripController(0, {}, 1).length());
    TEST_ASSERT_EQUAL_UINT16(MAX_STRIP_LEDS, StripController(1000, {}, 1).length());
    TEST_ASSERT_EQUAL_UINT16(10, StripController(10, {}, 1).length());
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_initial_state_is_off_and_black);
    RUN_TEST(test_assigned_value_selects_effect);
    RUN_TEST(test_unassigned_value_blanks);
    RUN_TEST(test_same_value_does_not_restart);
    RUN_TEST(test_switch_restarts_effect);
    RUN_TEST(test_rapid_value_changes_end_on_last);
    RUN_TEST(test_flip_off_and_resume);
    RUN_TEST(test_flip_resumes_last_dmx_selected_after_blank);
    RUN_TEST(test_flip_with_no_history_picks_lowest);
    RUN_TEST(test_length_clamped);
    return UNITY_END();
}
