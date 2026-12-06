#pragma once
#include "openosc/settings/theme.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include "lvgl.h"

namespace openosc::ui {
// What the keys beside the soft keys do right now, in one line: the arrow pairs, MENU, a key tapped
// again, a key held. One description (as ui::SoftKeys is for F1-F4), built by whoever knows the
// state (a screen, the controller), one renderer (KeyHintBar), one entry point
// (ApplicationView::keyHints). Parts are listed most important first: a line too wide for the
// screen takes the actions' Short and Compact versions, then leaves out its last parts.
struct KeyHint {
    enum class Key : uint8_t {
        UpDown,    // The Up and Down arrows, drawn as a pair of triangles.
        LeftRight, // The Left and Right arrows.
        Press,     // A key by the name printed on the instrument ("MENU", "F1"): never translated.
        Hold,      // The same key held: "Hold F1" in the language in force (TextId::HintHold).
    };
    Key key = Key::Press;
    const char *name = ""; // Press, Hold: the key's name (a literal; only read while the hints are shown).
    TextRef action;        // What it does now: a TextId (its shorter versions may be taken) or a run-time text.
};
struct KeyHints {
    static constexpr unsigned Capacity = 5;
    KeyHint parts[Capacity];
    unsigned count = 0;
    KeyHints &add(KeyHint::Key key, const char *name, TextRef action) {
        if (count < Capacity && !action.empty()) parts[count++] = {key, name, action};
        return *this;
    }
    KeyHints &upDown(TextRef action) { return add(KeyHint::Key::UpDown, "", action); }
    KeyHints &leftRight(TextRef action) { return add(KeyHint::Key::LeftRight, "", action); }
    KeyHints &press(const char *key, TextRef action) { return add(KeyHint::Key::Press, key, action); }
    KeyHints &hold(const char *key, TextRef action) { return add(KeyHint::Key::Hold, key, action); }
    bool empty() const { return !count; }
};
// The hint line: one self-drawn row, Height rows over the whole screen width, in the condensed
// 11 px face: arrow pairs as triangles and key names in the highlight colour, each action after it
// in the muted colour, on the screen's own background (the row is reserved for it: ScreenLayout::
// HintBlock, nothing else is drawn there). It keeps the texts it shows (a
// copy: the description may be a temporary) and nothing else; created with the first hint, then
// only shown, redrawn or hidden.
class KeyHintBar {
public:
    static constexpr int Height = 13, Width = 320;
    static constexpr int Margin = 5, PairGap = 3, KeyGap = 3, PartGap = 9; // The mock's spacing.
    struct Colors {
        uint32_t background = 0, rule = 0, key = 0, action = 0;
        static Colors of(const Theme &theme) { return {theme.panel, theme.grid, theme.accent, theme.muted}; }
        bool operator==(const Colors &o) const { return background == o.background && rule == o.rule && key == o.key && action == o.action; }
    };
    void clear() { if (object_) lv_obj_delete(object_); } // Before its parent is rebuilt.
    // The hints at row `y` of `parent` (its place among the parent's children is its owner's). Nothing to show: hidden.
    void show(lv_obj_t *parent, int y, const KeyHints &hints, const Colors &colors);
    void colors(const Colors &colors);
    void hide() { if (object_ && !lv_obj_is_hidden(object_)) lv_obj_set_hidden(object_, true); }
    bool visible() const { return object_ && !lv_obj_is_hidden(object_); }
    lv_obj_t *object() const { return object_; }
    unsigned parts() const { return count_; } // As drawn (fewer than asked for: the last did not fit).
    int width() const { return width_; }      // Of the parts drawn, from Margin.
    const char *action(unsigned part) const { return part < count_ ? text_ + parts_[part].action : ""; } // Tests.

private:
    static constexpr unsigned TextBytes = 224; // Five key names and actions in any language (UTF-8).
    struct Part {
        KeyHint::Key key = KeyHint::Key::Press;
        uint8_t name = 0, action = 0;       // Offsets in text_ (name: "" for an arrow pair).
        int16_t x = 0, nameWidth = 0, actionX = 0;
    };
    static void draw(lv_event_t *event);
    // The parts' texts in `variant` (0 Full, 1 Short, 2 Compact) laid out from Margin; the width used.
    int layout(const KeyHints &hints, unsigned count, unsigned variant);
    lv_obj_t *object_ = nullptr;
    Part parts_[KeyHints::Capacity];
    unsigned count_ = 0;
    int width_ = 0;
    Colors colors_;
    char text_[TextBytes] = "";
};
} // namespace openosc::ui
