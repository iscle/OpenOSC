#pragma once
#include "openosc/instrument/mode.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/settings/scope_keys.hpp"
#include "openosc/ui/components/menu_palette.hpp"
#include "openosc/ui/components/soft_keys.hpp"
#include "lvgl.h"

namespace openosc::ui {
// The key guide (Settings > Keys & shortcuts, a side panel's Help): every key of the instrument with
// what a tap and a hold do on one screen (Scope, DMM, generator), as the key handlers have it and
// as Settings configures it (the AUTO key, the F2 and F4 holds, the power-off hold). One self-drawn
// list over the screen under the status bar (which says "KEYS" and the instrument): the captions
// KEY, TAP and HOLD, a key cap, the tap and the hold column, the selected row outlined, a
// scrollbar; it keeps the small model only and writes each visible row's texts as it draws (no
// table of strings in RAM).
class KeyGuide {
public:
    struct Model {
        MeasurementMode instrument = MeasurementMode::Oscilloscope;
        uint8_t first = 0;         // The row at the top (scroll() keeps the selected row on show).
        uint8_t selected = 0;      // Up and Down move it; MENU opens its shortcut's setting (configurable()).
        ScopeKeys scope;           // Settings > Keys & shortcuts.
        uint16_t holdMs = 1000;    // KeyGestures::HoldMs: a hold of any key but AUTO and REL.
        uint16_t autoHoldMs = 2000; // KeyGestures::PressHoldMs: AUTO.
        uint16_t powerHoldMs = 2000; // Preferences::holdMs(): REL powers off.
        bool currentInput = false; // The DMM reports its current input: F4 is mA.
    };
    // In the menu (the screen from the bar down): the captions, a rule, the rows.
    static constexpr int Top = 2, HeaderHeight = 16, Pitch = 17, Visible = 9;
    enum Row : unsigned { F1, F2, F3, F4, Menu, Hold, Auto, Rel, ModeKey, First, Second };
    static unsigned rows(MeasurementMode instrument) { return instrument == MeasurementMode::Oscilloscope ? 10 : 11; }
    // `first` kept inside the list (a model scrolled by the keys).
    static uint8_t clamp(MeasurementMode instrument, int first) {
        const int last = int(rows(instrument)) - Visible;
        return uint8_t(first < 0 || last <= 0 ? 0 : first > last ? last : first);
    }
    // `selected` moved by `step` rows (it stops at the ends), and the first row that keeps it on show.
    static void move(Model &model, int step) {
        const int last = int(rows(model.instrument)) - 1, to = int(model.selected) + step;
        model.selected = uint8_t(to < 0 ? 0 : to > last ? last : to);
        int first = model.first;
        if (model.selected < first) first = model.selected;
        if (model.selected >= first + Visible) first = int(model.selected) - Visible + 1;
        model.first = clamp(model.instrument, first);
    }
    // The row's hold (the Scope's F2, F4, AUTO; REL's power-off hold everywhere) is a setting.
    static bool configurable(const Model &model, unsigned row) {
        return row == Rel || (model.instrument == MeasurementMode::Oscilloscope && (row == F2 || row == F4 || row == Auto));
    }
    // F1 opens the shortcuts' settings, F2 and F3 show the other two instruments' keys, F4 closes.
    static SoftKeys keys(MeasurementMode instrument);
    static MeasurementMode other(MeasurementMode instrument, unsigned key); // The instrument F2 (0) or F3 (1) shows.
    // The bar's line after "KEYS": "Scope, AUTO Quick", "Meter".
    static void title(const Model &model, char *output, size_t capacity);
    void reset() { object_ = nullptr; } // Its parent was cleaned.
    void show(lv_obj_t *parent, const Model &model, const MenuPalette &palette);
    void hide() { if (object_ && !lv_obj_is_hidden(object_)) lv_obj_set_hidden(object_, true); }
    bool visible() const { return object_ && !lv_obj_is_hidden(object_); }
    lv_obj_t *object() const { return object_; }
    const Model &model() const { return model_; }
    // Row `row` of the list in `variant`: the key's name ("" for an arrow row: `arrows` 1 Up/Down,
    // 2 Left/Right, 3 both), what a tap does and what a hold does ("-": nothing).
    struct Line { const char *key = ""; uint8_t arrows = 0; char tap[80] = "", hold[80] = ""; };
    static void line(const Model &model, unsigned row, i18n::Variant variant, Line &line);

private:
    static void draw(lv_event_t *event);
    lv_obj_t *object_ = nullptr;
    Model model_;
    MenuPalette palette_;
    int16_t tapWidth_ = 148; // The tap column's; the hold column has the rest.
};
} // namespace openosc::ui
