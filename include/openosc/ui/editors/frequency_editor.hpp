#pragma once
#include <cstddef>
#include <cstdint>

namespace openosc::ui {
// The generator's frequency, edited digit by digit on its own screen: Left/Right move to another
// digit, Up/Down change it, F2 steps the unit the digits are shown in.
class FrequencyEditor {
public:
    // What the screen shows: the digits without their point (leading zeros only up to the digit
    // being edited), how many stand before and after the point, and which one is being edited.
    struct Digits {
        static constexpr unsigned Maximum = 9; // What fits the screen in the 40 px face beside the unit.
        char digit[Maximum + 1] = "";
        uint8_t integer = 1, fraction = 0, cursor = 0;
        unsigned count() const { return unsigned(integer) + fraction; }
    };
    // Millihertz as uint64: the ZT706S module's 10 MHz is 1e10 mHz. `samples`: an Arbitrary waveform's
    // sample rate in mS/s instead (S/s units, whole samples a second: no digit below 1 S/s, none shown;
    // up to the ZT706S module's 200 MS/s, 2e11 mS/s). The unit is the value's own, the digit its first.
    void begin(uint64_t millihertz, uint64_t maximum, uint64_t minimum = 1, bool samples = false);
    // The value in force (a limit changed with the shape or level, another setting applied): the
    // digit and the unit stay where the user put them. Not begun, or the other kind of value: begin().
    void sync(uint64_t millihertz, uint64_t maximum, uint64_t minimum = 1, bool samples = false);
    bool samples() const { return samples_; }
    void move(int direction);
    void adjust(int direction);
    uint64_t value() const { return value_; }
    uint64_t step() const;
    void nextUnit() { unit_ = (unit_ + 1) % 3; settle(); }
    const char *unit() const {
        static constexpr const char *names[] = {"Hz", "kHz", "MHz"}, *rates[] = {"S/s", "kS/s", "MS/s"};
        return samples_ ? rates[unit_] : names[unit_];
    }
    Digits digits() const;

private:
    unsigned unitPower() const { return 3 + unit_ * 3; } // The power of ten (of a millihertz) of the unit's ones digit.
    unsigned top() const;      // The highest digit shown: the value's, the unit's ones or the one being edited.
    unsigned fraction() const; // Digits shown after the point.
    void settle();             // The digit being edited is one of those shown.
    uint64_t value_ = 1000000, maximum_ = 1000000000, minimum_ = 1;
    uint8_t power_ = 6, unit_ = 1;
    bool samples_ = false, begun_ = false;
};
} // namespace openosc::ui
