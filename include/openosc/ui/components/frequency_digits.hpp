#pragma once
#include "lvgl.h"
#include "openosc/ui/editors/frequency_editor.hpp"

namespace openosc::ui {
// The generator's frequency on its screen (FrequencyEditor::Digits): the digits in the 40 px numeric
// face, in groups of three around the point, the one Up/Down change on a filled cell in the focus
// colour (the digit in the ink that reads there), the unit beside them on the digits' baseline.
// One self-drawn object: nothing is created or destroyed as the digits change.
class FrequencyDigits {
public:
    static constexpr int Height = 42, Cell = 24, Point = 12, Group = 6, UnitGap = 6;
    struct Colors {
        uint32_t digits = 0, cell = 0, ink = 0, unit = 0;
        bool operator==(const Colors &o) const { return digits == o.digits && cell == o.cell && ink == o.ink && unit == o.unit; }
    };
    lv_obj_t *create(lv_obj_t *parent);
    lv_obj_t *object() const { return object_; }
    void show(const FrequencyEditor &editor, const Colors &colors);
    void blank(const char *unit, const Colors &colors); // No value yet: "--" and the unit.
    // As laid out for the box's width: the digits' width, and the whole row's with the unit.
    int digitsWidth() const;
    int width() const;
    const char *text() const { return digits_.digit; } // Tests: the digits without their point.
    const char *unit() const { return unit_; }
    unsigned cursor() const { return digits_.cursor; }

private:
    static void draw(lv_event_t *event);
    const lv_font_t *unitFace(int room) const; // 24 px, or the 14 px face where the row is full.
    lv_obj_t *object_ = nullptr;
    FrequencyEditor::Digits digits_;
    char unit_[8] = "";
    Colors colors_;
    bool blank_ = true;
};
} // namespace openosc::ui
