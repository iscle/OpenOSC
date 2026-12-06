#pragma once
#include "openosc/ui/components/menu_palette.hpp"
#include "lvgl.h"

namespace openosc::ui {
// A Number being edited, large. With a digit cursor (PropertyList::digits): over the list's rows, the
// value's digits in the 32 px numeric face in cells, the one Up/Down change on a filled cell in the
// focus colour, the unit after them, what the value was and the step in force at the right, the
// list's note under them, and the rows before and after it in the muted text colour (context; they
// are not dimmed below what reads). Without one (a series, a level in pixels): over its row and the
// next, the value between the Left and Right triangles. One self-drawn object on the menu, created
// with the first edit, then only shown, redrawn or hidden; it keeps a copy of its texts and nothing
// else. The keys stay the navigator's: the box only says so.
class NumberBox {
public:
    static constexpr int MinimumHeight = 46; // No cursor: the name's line and the value's, in IBM Plex 24.
    static constexpr int BoxHeight = 84, ShortHeight = 62, ContextPitch = 20, Cell = 20, Point = 10; // With one; Short: no note line.
    struct Row { const char *name = "", *value = ""; };
    struct Content {
        const char *name = "", *value = "";
        const char *was = "";  // "was 2.480 V" (TextId::NumberWas); empty: unchanged so far.
        const char *step = ""; // "step 10 mV" (TextId::NumberStep); empty: the list names none.
        int coarse = 1;        // No cursor: Up/Down take this many steps (1: as Left/Right, not shown).
        int digit = -1;        // The cursor: this many places before the value's last digit; -1: none.
        const char *note = ""; // With a cursor: one muted line under the digits.
        Row above[2], below[2]; // With a cursor: the rows around it, nearest last (above) and first (below).
        unsigned aboveCount = 0, belowCount = 0;
    };
    // The numeric part of a value's text ("+1.5" of "+1.5 %", "600" of "Code 600"): [first, last) and
    // how many digits it has. False: the text has no digit.
    static bool numeric(const char *value, unsigned &first, unsigned &last, unsigned &digits);
    void reset() { object_ = nullptr; } // Its parent was cleaned.
    void show(lv_obj_t *parent, int x, int y, int width, int height, const Content &content, const MenuPalette &palette);
    void hide() { if (object_ && !lv_obj_is_hidden(object_)) lv_obj_set_hidden(object_, true); }
    bool visible() const { return object_ && !lv_obj_is_hidden(object_); }
    lv_obj_t *object() const { return object_; }
    const char *value() const { return text_ + value_; } // Tests.
    const char *was() const { return text_ + was_; }

private:
    static void draw(lv_event_t *event);
    lv_obj_t *object_ = nullptr;
    void drawDigits(lv_layer_t *layer, const lv_area_t &area) const;
    const lv_font_t *face_ = nullptr; // No cursor, the value's: 24, else 14 for one too wide.
    MenuPalette palette_;
    char text_[512] = "";
    uint16_t value_ = 0, was_ = 0, step_ = 0, note_ = 0, rows_[4][2]{};
    int8_t coarse_ = 1, digit_ = -1;
    uint8_t above_ = 0, below_ = 0;
};
} // namespace openosc::ui
