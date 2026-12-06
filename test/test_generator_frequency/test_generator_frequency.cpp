#include "openosc/ui/editors/frequency_editor.hpp"
#include <cstring>
#include <unity.h>

using openosc::ui::FrequencyEditor;

void setUp() {}
void tearDown() {}

// 1 kHz on the ZT703S sine limit: "1.000 00 kHz", the first digit being edited.
void test_begins_on_the_first_digit_in_the_values_unit() {
    FrequencyEditor editor;
    editor.begin(1000000, 344000000);
    const auto digits = editor.digits();
    TEST_ASSERT_EQUAL_STRING("kHz", editor.unit());
    TEST_ASSERT_EQUAL_STRING("100000", digits.digit);
    TEST_ASSERT_EQUAL_UINT8(1, digits.integer);
    TEST_ASSERT_EQUAL_UINT8(5, digits.fraction);
    TEST_ASSERT_EQUAL_UINT8(0, digits.cursor);
    TEST_ASSERT_EQUAL_UINT64(1000000, editor.step());
}
void test_a_digit_steps_by_its_own_weight_and_carries() {
    FrequencyEditor editor;
    editor.begin(1000000, 344000000);
    editor.move(1); editor.move(1); // The hundredths of a kilohertz: 10 Hz.
    TEST_ASSERT_EQUAL_UINT8(2, editor.digits().cursor);
    editor.adjust(1); editor.adjust(1);
    TEST_ASSERT_EQUAL_UINT64(1020000, editor.value());
    TEST_ASSERT_EQUAL_STRING("102000", editor.digits().digit);
    for (int i = 0; i < 3; ++i) editor.adjust(-1); // Below 1 kHz: the leading zero stays under the unit.
    TEST_ASSERT_EQUAL_UINT64(990000, editor.value());
    TEST_ASSERT_EQUAL_STRING("099000", editor.digits().digit);
    TEST_ASSERT_EQUAL_UINT8(2, editor.digits().cursor);
}
void test_the_limits_hold_the_value() {
    FrequencyEditor editor;
    editor.begin(300000000, 344000000);
    editor.adjust(1); // 400 kHz is past the limit.
    TEST_ASSERT_EQUAL_UINT64(344000000, editor.value());
    editor.begin(1000, 344000000, 1000);
    editor.adjust(-1);
    TEST_ASSERT_EQUAL_UINT64(1000, editor.value());
}
void test_left_stops_at_the_limits_first_digit_and_right_at_the_last_shown() {
    FrequencyEditor editor;
    editor.begin(1000000, 344000000);
    for (int i = 0; i < 12; ++i) editor.move(-1);
    TEST_ASSERT_EQUAL_UINT64(100000000, editor.step()); // 100 kHz: the limit's first digit.
    TEST_ASSERT_EQUAL_STRING("00100000", editor.digits().digit);
    TEST_ASSERT_EQUAL_UINT8(0, editor.digits().cursor);
    for (int i = 0; i < 12; ++i) editor.move(1);
    TEST_ASSERT_EQUAL_UINT64(10, editor.step()); // 0.01 Hz (10 mHz): the kilohertz' fifth decimal.
}
void test_the_unit_changes_the_digits_not_the_value() {
    FrequencyEditor editor;
    editor.begin(1000000, 10000000000ULL);
    editor.nextUnit();
    TEST_ASSERT_EQUAL_STRING("MHz", editor.unit());
    TEST_ASSERT_EQUAL_UINT64(1000000, editor.value());
    TEST_ASSERT_EQUAL_STRING("0001000", editor.digits().digit);
    TEST_ASSERT_EQUAL_UINT8(1, editor.digits().integer);
    TEST_ASSERT_EQUAL_UINT8(6, editor.digits().fraction);
    editor.nextUnit();
    TEST_ASSERT_EQUAL_STRING("Hz", editor.unit());
    TEST_ASSERT_EQUAL_UINT8(4, editor.digits().integer);
    TEST_ASSERT_EQUAL_UINT8(3, editor.digits().fraction);
    TEST_ASSERT_TRUE(editor.digits().count() <= FrequencyEditor::Digits::Maximum);
}
void test_sync_keeps_the_digit_and_the_unit() {
    FrequencyEditor editor;
    editor.begin(1000000, 344000000);
    editor.move(1);
    editor.nextUnit(); // MHz.
    const uint64_t step = editor.step();
    editor.sync(2000000, 344000000);
    TEST_ASSERT_EQUAL_STRING("MHz", editor.unit());
    TEST_ASSERT_EQUAL_UINT64(step, editor.step());
    TEST_ASSERT_EQUAL_UINT64(2000000, editor.value());
    editor.sync(48000000, 200000000000ULL, 1000, true); // Another kind of value begins again.
    TEST_ASSERT_TRUE(editor.samples());
    TEST_ASSERT_EQUAL_STRING("kS/s", editor.unit());
    TEST_ASSERT_EQUAL_UINT8(0, editor.digits().cursor);
}
void test_a_sample_rate_has_no_digit_below_one_sample() {
    FrequencyEditor editor;
    editor.begin(48000000, 200000000000ULL, 1000, true);
    for (int i = 0; i < 12; ++i) editor.move(1);
    TEST_ASSERT_EQUAL_UINT64(1000, editor.step());
    editor.nextUnit(); editor.nextUnit(); // S/s: whole samples, no decimals.
    TEST_ASSERT_EQUAL_STRING("S/s", editor.unit());
    TEST_ASSERT_EQUAL_UINT8(0, editor.digits().fraction);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_begins_on_the_first_digit_in_the_values_unit);
    RUN_TEST(test_a_digit_steps_by_its_own_weight_and_carries);
    RUN_TEST(test_the_limits_hold_the_value);
    RUN_TEST(test_left_stops_at_the_limits_first_digit_and_right_at_the_last_shown);
    RUN_TEST(test_the_unit_changes_the_digits_not_the_value);
    RUN_TEST(test_sync_keeps_the_digit_and_the_unit);
    RUN_TEST(test_a_sample_rate_has_no_digit_below_one_sample);
    return UNITY_END();
}
