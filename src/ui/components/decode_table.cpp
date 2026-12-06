#include "openosc/ui/components/decode_table.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/fonts.hpp"
#include "openosc/ui/screens/screen_layout.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/marks.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace openosc::ui {
namespace {
using decoding::TableText;
constexpr int Row = ScreenLayout::DecoderRow;
// Character `n`'s left edge in a mono_12 run from 0: every glyph advances 115/16 px.
constexpr int columns(unsigned n) { return int((n * 115 + 15) / 16); }
void text(lv_layer_t *layer, const char *value, uint32_t color, int x, int y, int right,
          lv_text_align_t align = LV_TEXT_ALIGN_LEFT, const lv_font_t *font = &openosc_mono_12) {
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.font = font;
    label.color = lv_color_hex(color);
    label.text = value;
    label.text_local = 1;
    label.align = align;
    label.flag = LV_TEXT_FLAG_EXPAND; // One row: never wrapped (TableText fits the width).
    const int line = lv_font_get_line_height(font);
    const int top = y + (line < Row ? (Row - line) / 2 : 0);
    const lv_area_t box = {lv_coord_t(x), lv_coord_t(top), lv_coord_t(right), lv_coord_t(top + std::max(line, Row) - 1)};
    TextDiagnostics::drawn("DecodeTable", value, label.font, right - x + 1);
    lv_draw_label(layer, &label, &box);
}
void fill(lv_layer_t *layer, const lv_area_t &area, uint32_t color) {
    lv_draw_rect_dsc_t box;
    lv_draw_rect_dsc_init(&box);
    box.bg_color = lv_color_hex(color); box.bg_opa = LV_OPA_COVER;
    lv_draw_rect(layer, &box, &area);
}
bool same(const DecodeTable::Content &a, const DecodeTable::Content &b) {
    return a.set == b.set && a.sets == b.sets && a.revision == b.revision && a.selected == b.selected && a.empty == b.empty &&
           a.settings == b.settings && a.detail == b.detail && a.detailLine == b.detailLine;
}
} // namespace
void DecodeTable::create(lv_obj_t *parent) {
    object_ = lv_obj_create(parent);
    lv_obj_remove_style_all(object_);
    lv_obj_set_scrollable(object_, false);
    lv_obj_add_event_cb(object_, draw, LV_EVENT_DRAW_MAIN, this);
    content_ = {}; first_ = 0; rows_ = {}; drawn_ = false;
    lv_obj_set_hidden(object_, true);
}
void DecodeTable::colors(const Theme &theme) {
    foreground_ = theme.foreground; background_ = theme.background; muted_ = theme.muted; panel_ = theme.panel;
    id_ = theme.channel1; selection_ = theme.grid; outline_ = theme.accent;
    if (object_) lv_obj_invalidate(object_);
}
void DecodeTable::place(int y, const DecoderTableRows &rows) {
    if (rows != rows_) { rows_ = rows; drawn_ = false; } // The window follows the new rows.
    lv_obj_set_pos(object_, 0, y);
    lv_obj_set_size(object_, 320, rows.height());
    if (lv_obj_is_hidden(object_)) lv_obj_set_hidden(object_, false);
    lv_obj_move_foreground(object_); // Over the elements (Elements::apply raises them on each activation).
}
void DecodeTable::hide() { if (object_ && !lv_obj_is_hidden(object_)) lv_obj_set_hidden(object_, true); }
void DecodeTable::show(const Content &content) {
    if (!object_) return;
    Content next = content;
    if (!next.empty) next.empty = "";
    const unsigned count = next.set ? next.set->count() : 0;
    if (count && next.selected >= count) next.selected = count - 1;
    unsigned first = first_;
    if (next.selected < first) first = next.selected;
    const unsigned rows = rows_.events;
    if (rows && next.selected >= first + rows) first = next.selected - rows + 1;
    if (first + rows > count) first = count > rows ? count - rows : 0;
    if (drawn_ && same(next, content_) && first == first_) return;
    content_ = next; first_ = first; drawn_ = true;
    lv_obj_invalidate(object_);
}
unsigned DecodeTable::dataColumns(unsigned time, unsigned id) {
    const int from = CellX + columns(time) + Gap + columns(id) + Gap, to = 320 - StatusRight - StatusWidth - Gap;
    const int characters = to > from ? (to - from) * 16 / 115 : 1;
    return unsigned(std::clamp(characters, 1, int(TableText::DataCapacity) - 1));
}
void DecodeTable::draw(lv_event_t *event) {
    const auto &table = *static_cast<DecodeTable *>(lv_event_get_user_data(event));
    auto c = table.content_;
    if (c.set && (!c.sets || c.sets->published() != c.set || c.sets->revision() != c.revision)) c.set = nullptr; // Stale.
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(table.object_, &area);
    fill(layer, area, table.background_);
    const int left = area.x1 + TextX, right = area.x2 - TextX;
    const DecoderTableRows &rows = table.rows_;
    const int header = area.y1 + rows.header();
    const auto row = [&](unsigned r) { return area.y1 + rows.event(r); };
    fill(layer, {area.x1, lv_coord_t(header), area.x2, lv_coord_t(row(0) - 1)}, table.panel_); // The header.
    TableText::Line line;
    const auto unit = c.set ? TableText::unit(*c.set) : TableText::Unit{};
    TableText::header(c.set, unit, line);
    if (rows.strip) { // The record from its first point to its last: where the frames are, which one is selected.
        const int x0 = area.x1 + StripX, y0 = area.y1 + StripY, lane = y0 + StripHeight / 2;
        fill(layer, {lv_coord_t(x0), lv_coord_t(y0), lv_coord_t(x0 + StripWidth - 1), lv_coord_t(y0 + StripHeight - 1)}, table.panel_);
        fill(layer, {lv_coord_t(x0), lv_coord_t(lane), lv_coord_t(x0 + StripWidth - 1), lv_coord_t(lane)}, table.selection_);
        if (c.set && c.set->samples > 1) {
            const auto at = [&](uint32_t point) { return x0 + int(uint64_t(std::min(point, c.set->samples - 1)) * (StripWidth - 1) / (c.set->samples - 1)); };
            for (unsigned i = 0; i < c.set->count(); ++i) {
                const auto &e = c.set->event(i);
                const int from = at(e.first), to = std::max(at(e.last), from + 1);
                fill(layer, {lv_coord_t(from), lv_coord_t(lane - 4), lv_coord_t(to), lv_coord_t(lane + 4)}, TableText::error(e) ? Bad : table.id_);
            }
            if (c.set->triggered) // The trigger: a dashed line, as on the plot.
                for (int y = y0; y < y0 + StripHeight; y += 4) fill(layer, {lv_coord_t(at(c.set->triggerIndex)), lv_coord_t(y), lv_coord_t(at(c.set->triggerIndex)), lv_coord_t(y + 1)}, Bad);
            if (c.selected < c.set->count()) {
                const auto &e = c.set->event(c.selected);
                lv_draw_rect_dsc_t box;
                lv_draw_rect_dsc_init(&box);
                box.bg_opa = LV_OPA_TRANSP; box.border_color = lv_color_hex(table.outline_); box.border_width = 1; box.border_opa = LV_OPA_COVER;
                const lv_area_t mark = {lv_coord_t(std::max(x0, at(e.first) - 3)), lv_coord_t(y0), lv_coord_t(std::min(x0 + StripWidth - 1, std::max(at(e.last), at(e.first) + 1) + 3)), lv_coord_t(y0 + StripHeight - 1)};
                lv_draw_rect(layer, &box, &mark);
            }
        }
    }
    if (c.detail && c.set && c.settings) {
        // The lines from the header's place down: one more than the table's rows (the hint row names the keys).
        for (unsigned r = 0; r <= rows.events && TableText::detail(*c.set, c.selected, *c.settings, c.detailLine + r, line); ++r)
            text(layer, line, table.foreground_, left, r ? row(r - 1) : header, right);
        return;
    }
    // The columns of this record: the same for every row of it, wherever the list stands.
    const unsigned timeChars = c.set ? TableText::timeWidth(*c.set, unit) : TableText::Time, idChars = TableText::idColumn(c.set);
    const unsigned dataChars = dataColumns(timeChars, idChars);
    const int timeX = area.x1 + CellX, timeRight = timeX + columns(timeChars) - 1;
    const int idX = timeRight + 1 + Gap, dataX = idX + columns(idChars) + Gap;
    const int statusRight = area.x2 - StatusRight, statusX = statusRight - StatusWidth + 1, dataRight = statusX - Gap - 1;
    { // The columns' names over them: the time's (its origin and unit) from TableText's header.
        unsigned from = 1, to = 1 + TableText::Time;
        while (from < to && line[from] == ' ') ++from;
        while (to > from && line[to - 1] == ' ') --to;
        line[to] = 0;
        text(layer, line + from, table.muted_, std::min(timeX, timeRight + 1 - columns(to - from)), header, timeRight, LV_TEXT_ALIGN_RIGHT);
        text(layer, "ID", table.muted_, idX, header, dataX - 1);
        text(layer, "DATA", table.muted_, dataX, header, dataRight);
        text(layer, "ST", table.muted_, statusX, header, statusRight, LV_TEXT_ALIGN_RIGHT);
    }
    const unsigned count = c.set ? c.set->count() : 0;
    if (!count) {
        text(layer, c.empty, table.muted_, left, row(0), right);
        return;
    }
    const auto *small = Elements::font(11);
    for (unsigned r = 0; r < rows.events && table.first_ + r < count; ++r) {
        const unsigned index = table.first_ + r;
        const int y = row(r);
        const bool selected = index == c.selected;
        if (selected) { // Outlined on the selection fill: the cells keep their colours (the time, muted elsewhere, the text's).
            lv_draw_rect_dsc_t box;
            lv_draw_rect_dsc_init(&box);
            box.bg_color = lv_color_hex(table.selection_); box.bg_opa = LV_OPA_COVER;
            box.border_color = lv_color_hex(table.outline_); box.border_width = 1; box.border_opa = LV_OPA_COVER;
            const lv_area_t mark = {area.x1, lv_coord_t(y), lv_coord_t(area.x2 - StatusRight + 2), lv_coord_t(y + Row - 1)};
            lv_draw_rect(layer, &box, &mark);
        }
        TableText::Cells cells;
        TableText::cells(*c.set, index, unit, dataChars, cells);
        text(layer, cells.time, selected ? table.foreground_ : table.muted_, timeX, y, timeRight, LV_TEXT_ALIGN_RIGHT);
        text(layer, cells.id, table.id_, idX, y, dataX - 1);
        text(layer, cells.data, table.foreground_, dataX, y, dataRight);
        if (cells.error) { // A filled badge as wide as its code, and the code: never by colour alone.
            const int width = std::min(StatusWidth, TextFit::width(cells.code, small) + 4);
            lv_draw_rect_dsc_t badge;
            lv_draw_rect_dsc_init(&badge);
            badge.bg_color = lv_color_hex(Bad); badge.bg_opa = LV_OPA_COVER; badge.radius = 2;
            const lv_area_t box = {lv_coord_t(statusRight - width + 1), lv_coord_t(y + 1), lv_coord_t(statusRight), lv_coord_t(y + Row - 2)};
            lv_draw_rect(layer, &badge, &box);
            text(layer, cells.code, OnBad, box.x1, y, box.x2, LV_TEXT_ALIGN_CENTER, small);
        } else {
            const bool good = !std::strcmp(cells.code, "ok");
            text(layer, cells.code, good ? Good : table.muted_, statusX, y, statusRight - 1, LV_TEXT_ALIGN_RIGHT, small);
        }
    }
    Scrollbar::draw(layer, area.x2 + 1 - ScrollbarRight, row(0), int(rows.events) * Row, table.first_, rows.events, count,
                    table.selection_, table.muted_);
}
} // namespace openosc::ui
