#pragma once
#include "openosc/ui/components/menu_content.hpp"
#include "openosc/ui/editors/property_navigator.hpp"

namespace openosc::ui {
// The visible page of a property list as menu rows, each drawn by its kind: a switch for a Toggle,
// a slider for a Number with a range, a right triangle for a Page and for a Choice (Right acts on it),
// the value of a Number being edited between triangles. The page holds the navigator's row; where it
// stands in a longer list is said by a scrollbar at the menu's right edge (no page counter).
struct PropertyRows {
    int top, pitch, height;
    unsigned visible;
    int x = MenuRow::X, width = 290; // The rows' place in the menu.
    static constexpr int ScrollbarX = 7; // Its left edge, from the menu's right edge: between the rows and the frame.
    void draw(MenuContent &content, lv_obj_t *parent, const PropertyList &list, const PropertyNavigator &navigator,
              const MenuPalette &palette) const;
    unsigned first(unsigned row) const { return row / visible * visible; }
    // Row `index` of the list alone, `height` rows at `y` (a page laid out by its owner: Settings' home).
    void row(MenuContent &content, lv_obj_t *parent, const PropertyList &list, const PropertyNavigator &navigator,
             const MenuPalette &palette, unsigned index, int y, int height, int band = 0) const;
};
} // namespace openosc::ui
