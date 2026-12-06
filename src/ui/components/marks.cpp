#include "openosc/ui/components/marks.hpp"
#include <algorithm>
#include <initializer_list>

namespace openosc::ui {
namespace {
void fill(lv_layer_t *layer, int x1, int y1, int x2, int y2, uint32_t color, int radius = 0) {
    lv_draw_rect_dsc_t box;
    lv_draw_rect_dsc_init(&box);
    box.bg_color = lv_color_hex(color); box.bg_opa = LV_OPA_COVER; box.radius = radius;
    const lv_area_t area = {lv_coord_t(x1), lv_coord_t(y1), lv_coord_t(x2), lv_coord_t(y2)};
    lv_draw_rect(layer, &box, &area);
}
} // namespace
// Row by row (column by column for Left and Right): 1, 1, 3, 3, 5, 5, 7 pixels about the cell's
// middle, the same shape in each direction, so a pair reads as one sign.
void Marks::triangle(lv_layer_t *layer, int x, int y, Direction direction, uint32_t color, int size) {
    const int middle = size / 2;
    const bool vertical = direction == Direction::Up || direction == Direction::Down;
    const bool grows = direction == Direction::Up || direction == Direction::Left;
    for (int i = 0; i < size; ++i) {
        const int half = (grows ? i : size - 1 - i) / 2;
        if (vertical) fill(layer, x + middle - half, y + i, x + middle + half, y + i, color);
        else fill(layer, x + i, y + middle - half, x + i, y + middle + half, color);
    }
}
void Marks::pair(lv_layer_t *layer, int x, int y, bool vertical, uint32_t color) {
    triangle(layer, x, y, vertical ? Direction::Up : Direction::Left, color);
    triangle(layer, x + Triangle + PairGap, y, vertical ? Direction::Down : Direction::Right, color);
}
Scrollbar::Thumb Scrollbar::thumb(int height, unsigned first, unsigned visible, unsigned count) {
    if (height <= 0 || !shown(visible, count)) return {};
    if (first >= count) first = count - 1;
    const unsigned last = std::min(count, first + visible); // The last page may hold fewer rows.
    Thumb t;
    t.length = std::clamp(int(uint32_t(height) * (last - first) / count), std::min(MinimumThumb, height), height);
    t.offset = last >= count ? height - t.length : std::min(int(uint32_t(height) * first / count), height - t.length);
    return t;
}
void Scrollbar::draw(lv_layer_t *layer, int x, int y, int height, unsigned first, unsigned visible, unsigned count,
                     uint32_t track, uint32_t thumbColor) {
    const auto t = thumb(height, first, visible, count);
    if (!t.length) return;
    fill(layer, x, y, x + Width - 1, y + height - 1, track, Width / 2);
    fill(layer, x, y + t.offset, x + Width - 1, y + t.offset + t.length - 1, thumbColor, Width / 2);
}
void ScrollbarObject::show(lv_obj_t *parent, int x, int y, int height, unsigned first, unsigned visible, unsigned count,
                           uint32_t track, uint32_t thumbColor) {
    const auto t = Scrollbar::thumb(height, first, visible, count);
    if (!t.length) { hide(); return; }
    if (!track_) {
        track_ = lv_obj_create(parent);
        thumb_ = lv_obj_create(track_);
        for (auto *object : {track_, thumb_}) {
            lv_obj_remove_style_all(object);
            lv_obj_set_clickable(object, false);
            lv_obj_set_scrollable(object, false);
            lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(object, Scrollbar::Width / 2, 0);
        }
    }
    lv_obj_set_pos(track_, x, y);
    lv_obj_set_size(track_, Scrollbar::Width, height);
    lv_obj_set_pos(thumb_, 0, t.offset);
    lv_obj_set_size(thumb_, Scrollbar::Width, t.length);
    lv_obj_set_style_bg_color(track_, lv_color_hex(track), 0);
    lv_obj_set_style_bg_color(thumb_, lv_color_hex(thumbColor), 0);
    lv_obj_set_hidden(track_, false);
}
} // namespace openosc::ui
