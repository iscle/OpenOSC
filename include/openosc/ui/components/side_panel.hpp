#pragma once
#include "openosc/ui/components/menu_palette.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include "openosc/ui/editors/property_navigator.hpp"
#include "openosc/ui/screens/screen_layout.hpp"
#include "lvgl.h"

namespace openosc::ui {
// A Scope panel beside the live trace (PropertyList::side): one self-drawn box at the screen's right,
// its title (and the list's tabs() row as tabs: CH1 CH2) over Rows rows of a property list, a thin
// scrollbar when the list is longer. A row shows what the arrows do to it where they do it: a
// Choice's or a Number's value between a Left and a Right caret (changed in place, the navigator's
// direct mode), a Toggle as a switch after its word, a Page with one Right caret. The selected row
// has the accent's border and value. A name and a value that do not fit one line whole stand on two:
// the row is taller, and fewer rows show. MENU on a Choice lists its options in the same box (the
// navigator's Choice mode: the draft row selected, a square after the option in force).
// It keeps the texts it shows and nothing else: created with the first panel, then only redrawn.
class SidePanel {
public:
    static constexpr int X = 164, Y = ScreenLayout::PanelTop, Width = 155, Height = 168;
    static constexpr int TitleX = 6, TitleY = 3;
    static constexpr int TabWidth = 26, TabHeight = 14, TabY = 3, TabGap = 2, TabsRight = 150;
    static constexpr int RowsX = 2, RowsY = 20, RowsWidth = 145, RowHeight = 19, Pitch = 20, Rows = 7;
    static constexpr int NameX = 6, TextY = 2, Edge = 6, Caret = 7, CaretRoom = 9, CaretLead = 10, CaretY = 6;
    static constexpr int SwitchWidth = 18, SwitchHeight = 10, SwitchY = 4, SwitchRoom = 22, Knob = 6;
    static constexpr int Tall = 16; // What a row with its value under its name adds to RowHeight.
    static constexpr int BarX = 149, BarY = 21, BarHeight = 140;
    enum class Kind : uint8_t { Plain, Stepper, Page, On, Off, Option, Current };
    struct Colors {
        MenuPalette menu;
        uint32_t tabs[2]{}, tabInk = 0; // The tabs' own colours (the channels'), the text on a filled one.
    };
    void clear() { if (object_) lv_obj_delete(object_); } // Before its parent is rebuilt.
    void show(lv_obj_t *parent, const PropertyList &list, const PropertyNavigator &navigator, const Colors &colors);
    void hide() { if (object_ && !lv_obj_is_hidden(object_)) lv_obj_set_hidden(object_, true); }
    bool visible() const { return object_ && !lv_obj_is_hidden(object_); }
    lv_obj_t *object() const { return object_; }
    // Tests: what is drawn.
    unsigned rows() const { return count_; }
    const char *name(unsigned row) const { return row < count_ ? rows_[row].name : ""; }
    const char *value(unsigned row) const { return row < count_ ? rows_[row].value : ""; }
    Kind kind(unsigned row) const { return row < count_ ? rows_[row].kind : Kind::Plain; }
    int selected() const { return selected_; } // The shown row selected; -1: none (the tabs are).
    unsigned tabs() const { return tabs_; }
    bool listing() const { return listing_; } // A Choice's options are on show.

private:
    struct Row {
        char name[48] = "", value[32] = "";
        const lv_font_t *nameFace = nullptr, *valueFace = nullptr;
        int16_t valueWidth = 0;
        Kind kind = Kind::Plain;
        bool tall = false; // The name over its value: the two do not fit one line whole.
    };
    static void draw(lv_event_t *event);
    void fit(Row &row, const TextCandidates &name, TextId value = TextId::Count);
    lv_obj_t *object_ = nullptr;
    Row rows_[Rows];
    char title_[40] = "", tab_[2][8]{};
    unsigned count_ = 0, tabs_ = 0, tabSelected_ = 0, first_ = 0, total_ = 0;
    int selected_ = -1;
    bool listing_ = false, tabsFocused_ = false;
    Colors colors_;
};
} // namespace openosc::ui
