#include "openosc/application/meter_picker.hpp"
#include <unity.h>

using openosc::MeterPicker;

void setUp() {}
void tearDown() {}

void test_opens_on_its_candidate_and_sends_nothing_until_due() {
    MeterPicker picker;
    TEST_ASSERT_FALSE(picker.shown());
    TEST_ASSERT_EQUAL_UINT(MeterPicker::NoKey, picker.key());
    picker.open(1, 4, 2, 1000);
    TEST_ASSERT_TRUE(picker.shown());
    TEST_ASSERT_EQUAL_UINT(1, picker.key());
    TEST_ASSERT_EQUAL_UINT(2, picker.index());
    TEST_ASSERT_FALSE(picker.due(1000 + MeterPicker::TakeMs - 1));
    TEST_ASSERT_TRUE(picker.due(1000 + MeterPicker::TakeMs));
}
void test_the_same_key_goes_round_the_list_and_restarts_the_countdown() {
    MeterPicker picker;
    picker.open(1, 4, 3, 0);
    picker.next(1000);
    TEST_ASSERT_EQUAL_UINT(0, picker.index());
    TEST_ASSERT_EQUAL_UINT32(1000, picker.since());
    TEST_ASSERT_FALSE(picker.due(MeterPicker::TakeMs));
    TEST_ASSERT_TRUE(picker.due(1000 + MeterPicker::TakeMs));
}
void test_up_and_down_stop_at_the_ends() {
    MeterPicker picker;
    picker.open(0, 2, 0, 0);
    picker.move(-1, 10);
    TEST_ASSERT_EQUAL_UINT(0, picker.index());
    TEST_ASSERT_EQUAL_UINT32(10, picker.since()); // A key at an end still restarts the countdown.
    picker.move(1, 20); picker.move(1, 30);
    TEST_ASSERT_EQUAL_UINT(1, picker.index());
}
void test_cancel_is_f4_or_f1_for_f4s_own_list() {
    TEST_ASSERT_EQUAL_UINT(3, MeterPicker::cancelKey(0));
    TEST_ASSERT_EQUAL_UINT(3, MeterPicker::cancelKey(2));
    TEST_ASSERT_EQUAL_UINT(0, MeterPicker::cancelKey(3));
}
void test_closed_or_empty_never_takes() {
    MeterPicker picker;
    picker.open(2, 0, 0, 0); // A key without functions.
    TEST_ASSERT_FALSE(picker.shown());
    picker.open(2, 3, 7, 0); // A candidate past the list wraps into it.
    TEST_ASSERT_EQUAL_UINT(1, picker.index());
    picker.close();
    TEST_ASSERT_FALSE(picker.due(100000));
    picker.next(5); picker.move(1, 5);
    TEST_ASSERT_FALSE(picker.shown());
}
void test_the_countdown_survives_the_tick_wrapping() {
    MeterPicker picker;
    picker.open(0, 2, 0, 0xffffff00u);
    TEST_ASSERT_FALSE(picker.due(0xffffff00u + 100));
    TEST_ASSERT_TRUE(picker.due(uint32_t(0xffffff00u + MeterPicker::TakeMs)));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_opens_on_its_candidate_and_sends_nothing_until_due);
    RUN_TEST(test_the_same_key_goes_round_the_list_and_restarts_the_countdown);
    RUN_TEST(test_up_and_down_stop_at_the_ends);
    RUN_TEST(test_cancel_is_f4_or_f1_for_f4s_own_list);
    RUN_TEST(test_closed_or_empty_never_takes);
    RUN_TEST(test_the_countdown_survives_the_tick_wrapping);
    return UNITY_END();
}
