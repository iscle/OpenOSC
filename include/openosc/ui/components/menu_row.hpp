#pragma once
#include "openosc/ui/components/color_swatch.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/menu_palette.hpp"
#include "openosc/ui/components/text_fit.hpp"

namespace openosc::ui {
// Hardware keys edit the model; these native LVGL controls display its state.
// What will stand in a menu row's value place or beside it (MenuRow::toggle(), slider(), the
// samples), so that the name is fitted once to the room really left.
struct MenuRowTrail {
    int control = 0;
    bool valueSwatch = false, nameSwatch = false;
    // The arrow keys that act on the row, as small triangles (ui::Marks) in the selected row's accent,
    // else in the secondary colour: Right at the row's right edge, in a gutter the value keeps clear
    // (Right opens a Page, takes a Choice's next option); Both adds Left before the value (a Number
    // being edited, a Choice where Left steps back). A value the row cannot hold beside them is
    // drawn without them, as before: never cut for a mark.
    enum class Marks : uint8_t { None, Right, Both };
    Marks marks = Marks::None;
    // The value is a summary (PropertyList::summary): IBM Plex 12 or the condensed 11 in the muted
    // colour, in a column just as wide as it is; left out where the whole name leaves it no room.
    bool summary = false;
    // The texts and the marks stand in the row's top `band` rows (0: its whole height): a control
    // under them has the rest (MenuRow::bar, the Settings home's brightness).
    int band = 0;
};
// The name and the value share the row by their measured widths (TextFit): the value column keeps
// its usual 105 or 150 px where that leaves the name room, else it narrows to what the value (or the
// switch, slider and colour sample that replace it) needs; the name then takes its Short or Compact
// version, then IBM Plex 12, and an ellipsis only as the last resort. A value is a setting: it keeps
// its whole text unless even the narrowest name leaves it no room (reported as an overflow).
class MenuRow {
public:
    static constexpr int SliderWidth = 86, ToggleWidth = 32;
    // The row's default x, its border and horizontal padding: NameX is where its name starts in the parent.
    static constexpr int X = 6, Border = 1, Padding = 7, NameX = X + Border + Padding;
    static constexpr int Column = 105, WideColumn = 150, Gap = 6, MinimumName = 48, TextHeight = 18;
    // The marks: the gutter right of the value (a triangle and its gap) and the room Left takes before it.
    static constexpr int MarkGutter = 10, MarkLead = 10;
    using Trail = MenuRowTrail;
    MenuRow() = default;
    void update(lv_obj_t *parent, int y, int height, const TextCandidates &name, const char *value,
                bool selected, const MenuPalette &palette, int x = X, int width = 290, Trail trail = {});
    void update(lv_obj_t *parent, int y, int height, const char *name, const char *value,
                bool selected, const MenuPalette &palette, int x = X, int width = 290, Trail trail = {}) {
        update(parent, y, height, TextCandidates::of(name), value, selected, palette, x, width, trail);
    }
    void visible(bool value) { if (root_) lv_obj_set_hidden(root_, !value); }
    MenuRow(lv_obj_t *parent, int y, int height, const char *name, const char *value,
            bool selected, const MenuPalette &palette);
    MenuRow(lv_obj_t *parent, int y, int height, TextId name, const char *value, bool selected, const MenuPalette &palette);
    void toggle(bool checked);
    void slider(unsigned value, unsigned minimum, unsigned maximum);
    // A level under the texts over the row's whole width (Trail::band): the value stays shown.
    void bar(unsigned value, unsigned minimum, unsigned maximum);
    // A colour sample before the name (an option of a colour list) or before the value (a colour
    // row; left of its slider when it has one), framed in the row's text colour. update() hides both.
    void nameSwatch(uint32_t rgb);
    void valueSwatch(uint32_t rgb);
    Trail::Marks marks() const { return marks_; }                     // As drawn (None: the value left them no room).
    lv_obj_t *root() const { return root_; }                          // Tests: the row's box,
    lv_obj_t *swatch(bool value) const { return value ? valueSwatch_.object() : nameSwatch_.object(); } // its samples.

private:
    // The row's content box (its size less its border and padding): LVGL places a child, the
    // samples too, from its top left corner.
    int contentWidth() const;
    int contentHeight() const;
    void place(lv_obj_t *control, int width, int height); // At the right edge, centred in the content height.
    // The marks are drawn by the row's own object from what it carries (its user data and line
    // colour): a row outlives this MenuRow where one is built on the stack (the frequency editor).
    static void drawMarks(lv_event_t *event);
    lv_obj_t *root_ = nullptr, *name_ = nullptr, *value_ = nullptr;
    lv_obj_t *toggle_ = nullptr, *slider_ = nullptr;
    ColorSwatch nameSwatch_, valueSwatch_;
    // update()'s palette, what toggle(), slider() and the samples draw with: only these colours,
    // since the menu's rows stay in the application's stack frame.
    struct Ink { uint32_t text = 0, accent = 0, track = 0, knob = 0, knobOn = 0; } ink_;
    int height_ = 0, width_ = 0, valueWidth_ = 0, column_ = Column, gutter_ = 0;
    Trail::Marks marks_ = Trail::Marks::None;
};
} // namespace openosc::ui
