#pragma once
#include "lvgl.h"
#include <cstdint>

namespace openosc::ui {
// The small marks every screen draws itself (the fonts carry no arrows or chevrons): a filled
// triangle for an arrow key or a step, and the thin scrollbar of a list. Pure drawing on a layer,
// from a draw event: no object, no state.
struct Marks {
    enum class Direction : uint8_t { Up, Down, Left, Right };
    static constexpr int Triangle = 7; // The stock size: a 7x7 cell, the triangle 4 px deep in it.
    // A triangle pointing `direction` in the size x size cell whose top left corner is (x, y).
    static void triangle(lv_layer_t *layer, int x, int y, Direction direction, uint32_t color, int size = Triangle);
    // Up and Down (or Left and Right) side by side, as the hint line names an arrow pair: PairWidth wide.
    static constexpr int PairGap = 1, PairWidth = 2 * Triangle + PairGap;
    static void pair(lv_layer_t *layer, int x, int y, bool vertical, uint32_t color);
};
// Where a list stands: rows [first, first + visible) of `count`, as a thumb on a track. The thumb
// is never shorter than MinimumThumb and always inside the track; a list that fits has none
// (shown() false: nothing is drawn).
struct Scrollbar {
    static constexpr int Width = 3, MinimumThumb = 6;
    struct Thumb { int offset = 0, length = 0; };
    static constexpr bool shown(unsigned visible, unsigned count) { return visible && count > visible; }
    static Thumb thumb(int height, unsigned first, unsigned visible, unsigned count);
    // On a layer (a self-drawn component): the track at (x, y), `height` rows high.
    static void draw(lv_layer_t *layer, int x, int y, int height, unsigned first, unsigned visible, unsigned count,
                     uint32_t track, uint32_t thumbColor);
};
// The same bar as two plain objects on a menu: created with the first list that needs it, then only
// moved, recoloured or hidden, so paging a list adds no objects.
class ScrollbarObject {
public:
    void reset() { track_ = thumb_ = nullptr; } // Its parent was cleaned.
    void hide() { if (track_) lv_obj_set_hidden(track_, true); }
    void show(lv_obj_t *parent, int x, int y, int height, unsigned first, unsigned visible, unsigned count,
              uint32_t track, uint32_t thumbColor);
    lv_obj_t *track() const { return track_; } // Tests.
    lv_obj_t *thumb() const { return thumb_; }

private:
    lv_obj_t *track_ = nullptr, *thumb_ = nullptr;
};
} // namespace openosc::ui
