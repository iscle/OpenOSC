#pragma once
#include "lvgl.h"
#include "openosc/settings/theme.hpp"
#include "openosc/ui/components/meter_cards.hpp"

namespace openosc::ui {
// The DMM's function picker (GitHub #395): the functions of the key that was pressed, in the order
// its presses step through them, each with its unit or kind at the right, the candidate highlighted;
// the header says the key and where the candidate stands in its group, the bar along the bottom
// runs out as the candidate is about to be taken. It stands right above that key (above the hint
// line when there is one; under the keys where they are at the top), compact, and dims nothing: the
// reading goes on beside it. It only shows: the keys are the controller's (MeterPicker). One
// self-drawn object, created with the first list, then only moved, redrawn or hidden; the names are
// read from the catalogue when drawn.
class FunctionList {
public:
    static constexpr int Row = 16, Header = 15, Inset = 3, TextInset = 5, Gap = 2, Bar = 2, Foot = 6, UnitGap = 10, MinimumWidth = 132;
    struct Colors {
        uint32_t panel = 0, frame = 0, text = 0, muted = 0, accent = 0, ink = 0, track = 0; // ink: the text on the accent.
        static Colors of(const Theme &theme);
        bool operator==(const Colors &o) const {
            return panel == o.panel && frame == o.frame && text == o.text && muted == o.muted && accent == o.accent && ink == o.ink && track == o.track;
        }
    };
    void clear() { if (object_) lv_obj_delete(object_); } // Before its parent is rebuilt.
    // The list of key `key` (0..3) over `card` (that key's card, screen coordinates), row `selected`
    // highlighted, inside rows [top, bottom) of the screen; above the card it ends before row
    // `above` (the hint line's, or the card's own top). Where it would cover `keep` (the reading's
    // digits, screen coordinates; empty: nothing to keep) it moves aside along its row, off its key,
    // when that clears them. `fahrenheit`: the thermocouple's unit.
    // False (nothing shown): no such key or row, or no room.
    bool show(lv_obj_t *parent, const lv_area_t &card, int top, int above, int bottom, const lv_area_t &keep, unsigned key, unsigned selected,
              bool currentInput, bool fahrenheit, const Colors &colors);
    // What is left of the time before the candidate is taken, 0..1000: the bar's length.
    void remaining(unsigned permille);
    void hide() { if (object_ && !lv_obj_is_hidden(object_)) lv_obj_set_hidden(object_, true); }
    bool visible() const { return object_ && !lv_obj_is_hidden(object_); }
    lv_obj_t *object() const { return object_; }
    unsigned key() const { return key_; }           // Tests: whose list it is,
    unsigned count() const { return count_; }       // its rows
    unsigned selected() const { return selected_; } // and the highlighted one.
    unsigned remaining() const { return remaining_; }
    MeterGroups::Entry entry(unsigned row) const { return row < count_ ? entries_[row] : MeterGroups::Entry(); }
    // A row's unit or kind ("V", "beep"): the text, in the language in force.
    static const char *unit(MeterGroups::Entry entry, bool fahrenheit);

private:
    static void draw(lv_event_t *event);
    static void name(MeterGroups::Entry entry, char *text, size_t size); // The function's full name (" VFC" for AC V.F.C.).
    int barWidth(int width) const { return (width - 2 * (Inset + TextInset)) * int(remaining_) / 1000; }
    lv_obj_t *object_ = nullptr;
    MeterGroups::Entry entries_[MeterGroups::Maximum];
    unsigned key_ = 0, count_ = 0, selected_ = 0, remaining_ = 1000;
    bool fahrenheit_ = false;
    uint8_t headVariant_ = 0; // The header's version that fits (Full, Short, Compact).
    Colors colors_;
};
} // namespace openosc::ui
