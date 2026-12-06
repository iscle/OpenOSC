#include "openosc/ui/components/frequency_digits.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include <cstdio>
#include <cstring>

namespace openosc::ui {
lv_obj_t *FrequencyDigits::create(lv_obj_t *parent) {
    object_ = lv_obj_create(parent);
    lv_obj_remove_style_all(object_);
    lv_obj_set_scrollable(object_, false);
    lv_obj_add_event_cb(object_, draw, LV_EVENT_DRAW_MAIN, this);
    lv_obj_add_event_cb(object_, [](lv_event_t *event) {
        static_cast<FrequencyDigits *>(lv_event_get_user_data(event))->object_ = nullptr;
    }, LV_EVENT_DELETE, this);
    return object_;
}
void FrequencyDigits::show(const FrequencyEditor &editor, const Colors &colors) {
    const auto digits = editor.digits();
    const char *unit = editor.unit();
    if (!blank_ && colors == colors_ && !std::strcmp(unit, unit_) && !std::memcmp(&digits, &digits_, sizeof digits)) return;
    digits_ = digits;
    std::snprintf(unit_, sizeof unit_, "%s", unit);
    colors_ = colors;
    blank_ = false;
    if (object_) lv_obj_invalidate(object_);
}
void FrequencyDigits::blank(const char *unit, const Colors &colors) {
    if (blank_ && colors == colors_ && !std::strcmp(unit, unit_)) return;
    digits_ = {};
    std::snprintf(unit_, sizeof unit_, "%s", unit);
    colors_ = colors;
    blank_ = true;
    if (object_) lv_obj_invalidate(object_);
}
int FrequencyDigits::digitsWidth() const {
    if (blank_) return 2 * Cell;
    const int integer = digits_.integer, fraction = digits_.fraction;
    return (integer + fraction) * Cell + (integer - 1) / 3 * Group + (fraction ? Point + (fraction - 1) / 3 * Group : 0);
}
const lv_font_t *FrequencyDigits::unitFace(int room) const {
    const auto *face = Elements::font(24);
    return digitsWidth() + UnitGap + TextFit::width(unit_, face) <= room ? face : Elements::font(14);
}
int FrequencyDigits::width() const {
    const int room = object_ ? lv_obj_get_width(object_) : 320;
    return digitsWidth() + UnitGap + TextFit::width(unit_, unitFace(room));
}
void FrequencyDigits::draw(lv_event_t *event) {
    auto &self = *static_cast<FrequencyDigits *>(lv_event_get_user_data(event));
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(self.object_, &area);
    const auto *face = Elements::font(40);
    const int top = area.y1 + 1, line = lv_font_get_line_height(face);
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.font = face;
    label.align = LV_TEXT_ALIGN_CENTER;
    int x = area.x1;
    const auto glyph = [&](const char *text, int width, uint32_t color) {
        label.text = text;
        label.color = lv_color_hex(color);
        lv_area_t box = {x, top, x + width - 1, top + line - 1};
        lv_draw_label(layer, &label, &box);
        x += width;
    };
    if (self.blank_) glyph("--", 2 * Cell, self.colors_.digits);
    const int integer = self.digits_.integer, count = int(self.digits_.count());
    char one[2] = {0, 0};
    for (int i = 0; i < count && !self.blank_; ++i) {
        if (i == integer) { one[0] = '.'; glyph(one, Point, self.colors_.digits); }
        // A gap between groups of three, counted from the point either way.
        if (i && i < integer && (integer - i) % 3 == 0) x += Group;
        if (i > integer && (i - integer) % 3 == 0) x += Group;
        const bool edited = i == self.digits_.cursor;
        if (edited) {
            lv_draw_rect_dsc_t cell;
            lv_draw_rect_dsc_init(&cell);
            cell.bg_color = lv_color_hex(self.colors_.cell);
            cell.radius = 2;
            lv_area_t box = {x, area.y1, x + Cell - 1, area.y1 + Height - 3};
            lv_draw_rect(layer, &cell, &box);
        }
        one[0] = self.digits_.digit[i];
        glyph(one, Cell, edited ? self.colors_.ink : self.colors_.digits);
    }
    // The unit on the digits' baseline.
    const auto *unitFace = self.unitFace(lv_area_get_width(&area));
    label.font = unitFace;
    label.align = LV_TEXT_ALIGN_LEFT;
    label.text = self.unit_;
    label.color = lv_color_hex(self.colors_.unit);
    const int y = top + (line - face->base_line) - (lv_font_get_line_height(unitFace) - unitFace->base_line);
    lv_area_t box = {x + UnitGap, y, area.x2, y + lv_font_get_line_height(unitFace) - 1};
    lv_draw_label(layer, &label, &box);
}
} // namespace openosc::ui
