#include "openosc/ui/editors/frequency_editor.hpp"
#include <algorithm>

namespace openosc::ui {
namespace {
unsigned highest(uint64_t value) { // The power of ten of the value's first digit (0 for 0..9).
    unsigned power = 0;
    while (value >= 10) { value /= 10; ++power; }
    return power;
}
uint64_t power10(unsigned power) {
    uint64_t result = 1;
    while (power--) result *= 10;
    return result;
}
} // namespace
void FrequencyEditor::begin(uint64_t millihertz, uint64_t maximum, uint64_t minimum, bool samples) {
    samples_ = samples;
    begun_ = true;
    maximum_ = std::clamp<uint64_t>(maximum, 1, samples ? 200000000000ULL : 10000000000ULL);
    minimum_ = std::clamp<uint64_t>(minimum, 1, maximum_);
    value_ = std::clamp<uint64_t>(millihertz, minimum_, maximum_);
    unit_ = value_ >= 1000000000 ? 2 : value_ >= 1000000 ? 1 : 0;
    power_ = uint8_t(std::max(highest(value_), unitPower()));
    settle();
}
void FrequencyEditor::sync(uint64_t millihertz, uint64_t maximum, uint64_t minimum, bool samples) {
    if (!begun_ || samples != samples_) { begin(millihertz, maximum, minimum, samples); return; }
    maximum_ = std::clamp<uint64_t>(maximum, 1, samples ? 200000000000ULL : 10000000000ULL);
    minimum_ = std::clamp<uint64_t>(minimum, 1, maximum_);
    value_ = std::clamp<uint64_t>(millihertz, minimum_, maximum_);
    settle();
}
uint64_t FrequencyEditor::step() const { return power10(power_); }
unsigned FrequencyEditor::top() const { return std::max({highest(value_), unitPower(), unsigned(power_)}); }
// The unit's usual digits (1.000 Hz, 1.000 00 kHz, 1.000 000 MHz; a sample rate has none below
// 1 S/s), more where the value has digits below them, fewer where the digits before the point need
// the room: Digits::Maximum in all.
unsigned FrequencyEditor::fraction() const {
    const unsigned lowest = samples_ ? 3 : 0, full = unitPower() - lowest;
    unsigned shown = samples_ ? full : unit_ == 0 ? 3 : unit_ == 1 ? 5 : 6;
    while (shown < full && value_ % power10(unitPower() - shown)) ++shown;
    const unsigned integer = top() - unitPower() + 1;
    return integer >= Digits::Maximum ? 0 : std::min(shown, Digits::Maximum - integer);
}
void FrequencyEditor::settle() {
    const unsigned limit = highest(maximum_);
    if (power_ > limit && power_ > unitPower()) power_ = uint8_t(std::max(limit, unitPower()));
    // Raising the digit never adds one before the point, so the digits after it stay as counted.
    power_ = uint8_t(std::max<unsigned>(power_, unitPower() - fraction()));
}
void FrequencyEditor::move(int direction) {
    if (!direction) return;
    if (direction < 0) { // Left: at most the first digit the limit has, and never a tenth digit.
        const unsigned limit = std::max(highest(maximum_), unitPower());
        if (power_ < limit && power_ + 1 - unitPower() < Digits::Maximum) ++power_;
    } else if (power_ > unitPower() - fraction()) --power_;
    settle();
}
void FrequencyEditor::adjust(int direction) {
    if (!direction) return;
    const int64_t next = int64_t(value_) + int64_t(step()) * (direction > 0 ? 1 : -1);
    value_ = uint64_t(std::clamp<int64_t>(next, int64_t(minimum_), int64_t(maximum_)));
    settle();
}
FrequencyEditor::Digits FrequencyEditor::digits() const {
    Digits result;
    const unsigned first = top(), after = fraction(), last = unitPower() - after;
    result.integer = uint8_t(first - unitPower() + 1);
    result.fraction = uint8_t(after);
    unsigned count = 0;
    for (unsigned power = first + 1; power-- > last && count < Digits::Maximum;) {
        if (power == power_) result.cursor = uint8_t(count);
        result.digit[count++] = char('0' + value_ / power10(power) % 10);
    }
    result.digit[count] = 0;
    return result;
}
} // namespace openosc::ui
