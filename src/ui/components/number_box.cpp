#include "openosc/ui/components/number_box.hpp"
#include "openosc/i18n/utf8.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/marks.hpp"
#include "openosc/ui/components/paint.hpp"
#include "openosc/ui/components/parameter_bar.hpp"
#include <cstdio>
#include <cstring>

namespace openosc::ui {
namespace {
constexpr int Pad = 8, NameY = 2, ValueY = 16, Side = 96; // Side: the room of "was" and of the step, at the right.
constexpr int DigitsY = 20, CellY = 22, CellHeight = 33, StepY = 37, NoteY = 64; // The cursor's box, as designed.
}
bool NumberBox::numeric(const char *value, unsigned &first, unsigned &last, unsigned &digits) {
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    unsigned i = 0;
    while (value[i] && !digit(value[i])) ++i;
    if (!value[i]) return false;
    first = i && (value[i - 1] == '-' || value[i - 1] == '+') ? i - 1 : i;
    digits = 0;
    for (; digit(value[i]) || (value[i] == '.' && digit(value[i + 1])); ++i) digits += digit(value[i]);
    last = i;
    return true;
}
void NumberBox::show(lv_obj_t *parent, int x, int y, int width, int height, const Content &content, const MenuPalette &palette) {
    if (!parent) return;
    if (!object_) {
        object_ = lv_obj_create(parent);
        lv_obj_remove_style_all(object_);
        lv_obj_set_clickable(object_, false);
        lv_obj_set_scrollable(object_, false);
        lv_obj_add_event_cb(object_, draw, LV_EVENT_DRAW_MAIN, this);
        lv_obj_add_event_cb(object_, [](lv_event_t *event) {
            static_cast<NumberBox *>(lv_event_get_user_data(event))->object_ = nullptr;
        }, LV_EVENT_DELETE, this);
    }
    palette_ = palette;
    coarse_ = int8_t(content.coarse > 1 && content.coarse <= 100 ? content.coarse : 1);
    digit_ = int8_t(content.digit);
    // The texts, one after another: name, value, was, step, note, the rows around.
    size_t used = 0;
    const auto keep = [&](const char *text) {
        const auto at = uint16_t(used);
        utf8::copy(text_ + used, sizeof text_ - used, text ? text : "");
        used += std::strlen(text_ + used) + 1;
        if (used >= sizeof text_) used = sizeof text_ - 1;
        return at;
    };
    keep(content.name);
    value_ = keep(content.value); was_ = keep(content.was); step_ = keep(content.step); note_ = keep(content.note);
    above_ = uint8_t(content.aboveCount > 2 ? 2 : content.aboveCount); below_ = uint8_t(content.belowCount > 2 ? 2 : content.belowCount);
    for (unsigned i = 0; i < 4; ++i) {
        const bool used = i < 2 ? i < above_ : i - 2 < below_;
        const auto &row = i < 2 ? content.above[i] : content.below[i - 2];
        rows_[i][0] = keep(used ? row.name : ""); rows_[i][1] = keep(used ? row.value : "");
    }
    if (digit_ >= 0) { // The cursor's box: its digits are laid out as drawn; what must fit beside them is said here.
        TextDiagnostics::drawn("NumberBox.was", text_ + was_, Elements::font(11), width - 2 * Pad - 60);
        TextDiagnostics::drawn("NumberBox.step", text_ + step_, Elements::font(11), 110);
        TextDiagnostics::drawn("NumberBox.note", text_ + note_, Elements::font(11), width - 2 * Pad);
        lv_obj_set_pos(object_, x, y);
        lv_obj_set_size(object_, width, height);
        lv_obj_set_hidden(object_, false);
        lv_obj_move_foreground(object_);
        lv_obj_invalidate(object_);
        return;
    }
    // The value: IBM Plex 24 between the triangles and the side column, else 14. A value is never cut.
    const int room = width - 2 * Pad - 2 * (Marks::Triangle + 4) - Side - 6;
    face_ = Elements::font(24);
    if (TextFit::width(text_ + value_, face_) > room) face_ = Elements::font(14);
    TextDiagnostics::drawn("NumberBox.value", text_ + value_, face_, room);
    TextDiagnostics::drawn("NumberBox.was", text_ + was_, Elements::font(12), Side + 40);
    TextDiagnostics::drawn("NumberBox.step", text_ + step_, Elements::font(12), Side + 40);
    lv_obj_set_pos(object_, x, y);
    lv_obj_set_size(object_, width, height < MinimumHeight ? MinimumHeight : height);
    lv_obj_set_hidden(object_, false);
    lv_obj_move_foreground(object_);
    lv_obj_invalidate(object_);
}
void NumberBox::draw(lv_event_t *event) {
    const auto &self = *static_cast<NumberBox *>(lv_event_get_user_data(event));
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(self.object_, &area);
    const auto &p = self.palette_;
    if (self.digit_ >= 0) { self.drawDigits(layer, area); return; }
    Paint::box(layer, area, p.selection, 2, 1, p.accent);
    const int left = area.x1 + Pad, right = area.x2 - Pad, width = right - left + 1;
    const auto *small = Elements::font(12);
    // The name, and at its right what the value was: the name gives way.
    const int wasWidth = TextFit::width(self.text_ + self.was_, small);
    Paint::text(layer, self.text_ + self.was_, small, p.secondary, right + 1 - wasWidth, area.y1 + NameY, wasWidth);
    Paint::text(layer, self.text_, small, p.secondary, left, area.y1 + NameY, width - (wasWidth ? wasWidth + 8 : 0));
    // The value between the keys that step it.
    const int line = lv_font_get_line_height(self.face_), row = lv_font_get_line_height(Elements::font(24));
    const int top = area.y1 + ValueY + (row - line) / 2, mark = area.y1 + ValueY + (row - Marks::Triangle) / 2 + 1;
    const int valueWidth = TextFit::width(self.text_ + self.value_, self.face_);
    int x = left;
    Marks::triangle(layer, x, mark, Marks::Direction::Left, p.accent);
    x += Marks::Triangle + 4;
    Paint::text(layer, self.text_ + self.value_, self.face_, p.text, x, top, valueWidth + 2);
    x += valueWidth + 4;
    Marks::triangle(layer, x, mark, Marks::Direction::Right, p.accent);
    // The step of Left and Right, and under it what Up and Down take at a time.
    const int stepWidth = TextFit::width(self.text_ + self.step_, small);
    Paint::text(layer, self.text_ + self.step_, small, p.accent, right + 1 - stepWidth, area.y1 + ValueY + 1, stepWidth);
    if (self.coarse_ > 1) {
        char times[8];
        std::snprintf(times, sizeof times, "x%d", int(self.coarse_));
        const int timesWidth = TextFit::width(times, small);
        const int y = area.y1 + ValueY + 1 + (stepWidth ? lv_font_get_line_height(small) : 0);
        Paint::text(layer, times, small, p.secondary, right + 1 - timesWidth, y, timesWidth);
        Marks::pair(layer, right + 1 - timesWidth - 3 - Marks::PairWidth, y + 4, true, p.secondary);
    }
}
void NumberBox::drawDigits(lv_layer_t *layer, const lv_area_t &area) const {
    const auto &p = palette_;
    Paint::box(layer, area, p.surface);
    const int width = lv_area_get_width(&area), height = lv_area_get_height(&area);
    const auto *small = Elements::font(11), *plain = Elements::font(12);
    // The rows around, in the muted text colour: the value whole at the right, the name in the room left.
    const auto context = [&](unsigned slot, int y) {
        const char *name = text_ + rows_[slot][0], *value = text_ + rows_[slot][1];
        const int valueWidth = TextFit::width(value, plain), room = width - 2 * 6 - (valueWidth ? valueWidth + 8 : 0);
        Paint::text(layer, value, plain, p.secondary, area.x2 - 5 - valueWidth, y + 2, valueWidth + 1);
        Paint::text(layer, name, TextFit::width(name, plain) > room ? small : plain, p.secondary, area.x1 + 6, y + 2, room);
    };
    const bool note = text_[note_] && height - (above_ + below_) * ContextPitch >= BoxHeight;
    const int boxHeight = note ? BoxHeight : ShortHeight;
    for (unsigned i = 0; i < above_; ++i) context(i, area.y1 + int(i) * ContextPitch);
    const int top = area.y1 + (above_ ? int(above_) * ContextPitch + 2 : 0);
    for (unsigned i = 0; i < below_; ++i) context(2 + i, top + boxHeight + 2 + int(i) * ContextPitch);
    const lv_area_t box = {area.x1, lv_coord_t(top), area.x2, lv_coord_t(top + boxHeight - 1)};
    Paint::box(layer, box, p.selection, 3, 1, p.accent);
    const int left = area.x1 + Pad, right = area.x2 - Pad, inner = right - left + 1;
    const int wasWidth = TextFit::width(text_ + was_, small);
    Paint::text(layer, text_ + was_, small, p.secondary, right + 1 - wasWidth, top + 5, wasWidth);
    Paint::text(layer, text_, plain, p.text, left, top + 4, inner - (wasWidth ? wasWidth + 8 : 0));
    const int stepWidth = TextFit::width(text_ + step_, small);
    Paint::text(layer, text_ + step_, small, p.accent, right + 1 - stepWidth, top + StepY, stepWidth);
    if (note) Paint::text(layer, text_ + note_, small, p.secondary, left, top + NoteY, inner);
    // The digits in cells, the cursor's on the focus colour; a cursor left of the first digit stands
    // on a leading zero.
    const char *value = text_ + value_;
    unsigned first = 0, last = 0, digits = 0;
    const auto *face = Elements::font(32), *unitFace = Elements::font(14);
    const int line = lv_font_get_line_height(face);
    int x = left;
    if (!numeric(value, first, last, digits)) { Paint::text(layer, value, Elements::font(24), p.text, x, top + DigitsY + 4, inner); return; }
    if (first) { // A text before the number ("Code 600"): small, on the digits' baseline.
        char lead[32];
        std::snprintf(lead, sizeof lead, "%.*s", int(first < sizeof lead ? first : sizeof lead - 1), value);
        const int w = TextFit::width(lead, unitFace);
        Paint::text(layer, lead, unitFace, p.secondary, x, top + DigitsY + (line - face->base_line) - (lv_font_get_line_height(unitFace) - unitFace->base_line), w + 1);
        x += w + 3;
    }
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.font = face;
    label.align = LV_TEXT_ALIGN_CENTER;
    label.text_local = 1;
    char one[2] = {0, 0};
    const auto glyph = [&](char c, int cell, bool cursor) {
        if (cursor) {
            const lv_area_t fill = {lv_coord_t(x), lv_coord_t(top + CellY), lv_coord_t(x + cell - 1), lv_coord_t(top + CellY + CellHeight - 1)};
            Paint::box(layer, fill, p.accent, 2);
        }
        one[0] = c;
        label.text = one;
        label.color = lv_color_hex(cursor ? ParameterBar::ink(p.accent) : p.text);
        const lv_area_t at = {lv_coord_t(x), lv_coord_t(top + DigitsY), lv_coord_t(x + cell - 1), lv_coord_t(top + DigitsY + line - 1)};
        lv_draw_label(layer, &label, &at);
        x += cell;
    };
    unsigned i = first;
    if (value[i] == '-' || value[i] == '+') glyph(value[i++], Cell, false);
    int place = int(digits) - 1; // Of the digit about to be drawn, counted from the last one.
    for (int lead = digit_; lead > place; --lead) glyph('0', Cell, lead == digit_);
    for (; i < last; ++i) {
        if (value[i] == '.') { glyph('.', Point, false); continue; }
        glyph(value[i], Cell, place == digit_);
        --place;
    }
    // The unit after the digits, on their baseline.
    const char *unit = value + last;
    while (*unit == ' ') ++unit;
    const int unitY = top + DigitsY + (line - face->base_line) - (lv_font_get_line_height(unitFace) - unitFace->base_line);
    Paint::text(layer, unit, unitFace, p.secondary, x + 5, unitY, right - stepWidth - 6 - (x + 5));
}
} // namespace openosc::ui
