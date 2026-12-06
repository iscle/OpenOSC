#include "openosc/ui/components/side_panel.hpp"
#include "openosc/i18n/utf8.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/marks.hpp"
#include "src/draw/lv_draw_private.h"
#include "src/misc/lv_area_private.h"
#include <algorithm>
#include <cstring>

namespace openosc::ui {
namespace {
void rect(lv_layer_t *layer, int x, int y, int w, int h, uint32_t fill, bool filled, uint32_t border, bool bordered, int radius) {
    lv_draw_rect_dsc_t box;
    lv_draw_rect_dsc_init(&box);
    box.radius = radius;
    box.bg_opa = filled ? LV_OPA_COVER : LV_OPA_TRANSP;
    box.bg_color = lv_color_hex(fill);
    box.border_width = bordered ? 1 : 0;
    box.border_color = lv_color_hex(border);
    const lv_area_t area = {lv_coord_t(x), lv_coord_t(y), lv_coord_t(x + w - 1), lv_coord_t(y + h - 1)};
    lv_draw_rect(layer, &box, &area);
}
void text(lv_layer_t *layer, const char *value, const lv_font_t *face, uint32_t color, int x, int y, int width, lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    if (!value[0] || width <= 0) return;
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.font = face;
    label.color = lv_color_hex(color);
    label.text = value;
    label.align = align;
    label.flag = LV_TEXT_FLAG_EXPAND; // One line, as fitted.
    const lv_area_t box = {lv_coord_t(x), lv_coord_t(y), lv_coord_t(x + width - 1), lv_coord_t(y + lv_font_get_line_height(face) - 1)};
    // Within its box: a name fitted with an ellipsis ends there, never under the value.
    const lv_area_t saved = layer->_clip_area;
    lv_area_t clip;
    if (!lv_area_intersect(&clip, &saved, &box)) return;
    layer->_clip_area = clip;
    lv_draw_label(layer, &label, &box);
    layer->_clip_area = saved;
}
// What stands right of a row's value, and before it: the room its name and value do not get.
constexpr int trail(SidePanel::Kind kind) {
    return kind == SidePanel::Kind::Stepper || kind == SidePanel::Kind::Page || kind == SidePanel::Kind::Current ? SidePanel::CaretRoom
         : kind == SidePanel::Kind::On || kind == SidePanel::Kind::Off ? SidePanel::SwitchRoom : 0;
}
constexpr int lead(SidePanel::Kind kind) { return kind == SidePanel::Kind::Stepper ? SidePanel::CaretLead : 0; }
} // namespace
// The value whole in IBM Plex 12, else the condensed 11 (a setting is never cut); the name in the
// room it leaves: its shorter versions, the condensed face, an ellipsis last.
void SidePanel::fit(Row &row, const TextCandidates &name, TextId value) {
    const auto *f12 = Elements::font(12), *f11 = Elements::font(11);
    const int inside = RowsWidth - NameX - Edge - trail(row.kind) - lead(row.kind);
    row.valueFace = f12; row.valueWidth = int16_t(TextFit::width(row.value, f12));
    if (row.valueWidth > inside - 24) { row.valueFace = f11; row.valueWidth = int16_t(TextFit::width(row.value, f11)); }
    if (row.valueWidth > inside && value != TextId::Count) { // A catalogue text too wide for the row: its shorter version.
        const auto shorter = TextFit::choose(TextCandidates::of(value), TextPolicy::faces(f12, f11), inside, RowHeight - 2);
        utf8::copy(row.value, sizeof row.value, shorter.text);
        row.valueFace = shorter.font ? shorter.font : f11; row.valueWidth = int16_t(shorter.width);
    }
    int room = std::max(1, inside - (row.valueWidth ? row.valueWidth + NameX : 0));
    const auto policy = TextPolicy::faces(f12, f11, true);
    auto choice = TextFit::choose(name, policy, room, RowHeight - 2);
    // A switch says On or Off itself: its word (and what a list adds to it) gives way to a name
    // that would not fit beside it.
    if (!choice.fits() && (row.kind == Kind::On || row.kind == Kind::Off)) {
        row.value[0] = 0; row.valueWidth = 0;
        room = inside;
        choice = TextFit::choose(name, policy, room, RowHeight - 2);
    }
    // Neither is cut: the name takes the row's line, the value the line under it.
    if (!choice.fits() && row.valueWidth) {
        row.tall = true;
        room = RowsWidth - NameX - Edge;
        choice = TextFit::choose(name, policy, room, RowHeight - 2);
    }
    TextDiagnostics::report("SidePanel.row", name, policy, choice, room, RowHeight - 2);
    utf8::copy(row.name, sizeof row.name, choice.text);
    row.nameFace = choice.font ? choice.font : f12;
#if defined(OPENOSC_TEXT_DIAGNOSTICS)
    if (row.valueWidth > inside) { // A value wider than the whole row: a finding of its own.
        TextChoice wide;
        wide.text = row.value; wide.font = row.valueFace; wide.width = row.valueWidth; wide.outcome = TextChoice::Outcome::Overflow;
        auto critical = TextPolicy::single(row.valueFace);
        critical.critical = true;
        TextDiagnostics::report("SidePanel.value", TextCandidates::of(row.value), critical, wide, inside, RowHeight - 2);
    }
#endif
}
void SidePanel::show(lv_obj_t *parent, const PropertyList &list, const PropertyNavigator &navigator, const Colors &colors) {
    if (!parent) return;
    if (!object_) {
        object_ = lv_obj_create(parent);
        lv_obj_remove_style_all(object_);
        lv_obj_set_clickable(object_, false);
        lv_obj_set_scrollable(object_, false);
        lv_obj_set_pos(object_, X, Y);
        lv_obj_set_size(object_, Width, Height);
        lv_obj_add_event_cb(object_, draw, LV_EVENT_DRAW_MAIN, this);
        lv_obj_add_event_cb(object_, [](lv_event_t *event) {
            static_cast<SidePanel *>(lv_event_get_user_data(event))->object_ = nullptr;
        }, LV_EVENT_DELETE, this);
    }
    colors_ = colors;
    const unsigned all = list.count(), selected = std::min(navigator.row(), all ? all - 1 : 0);
    const int tabsRow = list.tabs();
    listing_ = navigator.mode() == PropertyNavigator::Mode::Choice && selected < all && list.options(selected);
    tabs_ = 0; tabsFocused_ = false; selected_ = -1; count_ = 0;
    char buffer[96];
    if (listing_) { // The options of the row MENU opened, under its name.
        list.name(selected, buffer, sizeof buffer);
        utf8::copy(title_, sizeof title_, buffer);
        total_ = list.options(selected);
        const unsigned draft = std::min(navigator.draft(), total_ - 1), current = list.option(selected);
        first_ = draft < Rows ? 0 : draft - Rows + 1;
        for (unsigned i = first_; i < total_ && count_ < Rows; ++i) {
            auto &row = rows_[count_];
            row = {};
            row.kind = i == current ? Kind::Current : Kind::Option;
            list.optionName(selected, i, buffer, sizeof buffer);
            fit(row, TextCandidates::of(buffer));
            if (i == draft) selected_ = int(count_);
            ++count_;
        }
    } else {
        utf8::copy(title_, sizeof title_, list.title());
        if (tabsRow >= 0 && unsigned(tabsRow) < all) {
            tabs_ = std::min(2U, list.options(unsigned(tabsRow)));
            tabSelected_ = list.option(unsigned(tabsRow));
            for (unsigned i = 0; i < tabs_; ++i) { list.optionName(unsigned(tabsRow), i, buffer, sizeof buffer); utf8::copy(tab_[i], sizeof tab_[i], buffer); }
            tabsFocused_ = selected == unsigned(tabsRow);
        }
        // The rows without the tabs' one: `at` is the selected row's place among them.
        const auto shown = [&](unsigned row) { return !tabs_ || int(row) != tabsRow; };
        unsigned at = 0;
        total_ = 0;
        for (unsigned i = 0; i < all; ++i) if (shown(i)) { if (i == selected) at = total_; ++total_; }
        // From the row that leaves the selected one last of a full page; a taller row before it
        // (TextDiagnostics hears each row once more then) moves the start on until it shows.
        for (first_ = at < Rows ? 0 : at - Rows + 1;; ++first_) {
            unsigned index = 0;
            int used = 0;
            count_ = 0; selected_ = -1;
            for (unsigned i = 0; i < all && count_ < Rows; ++i) {
                if (!shown(i)) continue;
                if (index++ < first_) continue;
                auto &row = rows_[count_];
                row = {};
                const auto kind = list.kind(i);
                list.value(i, buffer, sizeof buffer);
                utf8::copy(row.value, sizeof row.value, buffer);
                row.kind = kind == PropertyKind::Toggle ? (list.option(i) ? Kind::On : Kind::Off)
                         : kind == PropertyKind::Page ? Kind::Page
                         : (kind == PropertyKind::Choice && list.options(i) > 1) || kind == PropertyKind::Number ? Kind::Stepper : Kind::Plain;
                const TextId id = list.nameId(i);
                if (id != TextId::Count) fit(row, TextCandidates::of(id), list.valueId(i));
                else { list.name(i, buffer, sizeof buffer); fit(row, TextCandidates::of(buffer), list.valueId(i)); }
                used += Pitch + (row.tall ? Tall : 0);
                if (used > int(Rows) * Pitch) break;
                if (i == selected && !tabsFocused_) selected_ = int(count_);
                ++count_;
            }
            if (tabsFocused_ || selected_ >= 0 || first_ >= at) break;
        }
    }
    lv_obj_set_hidden(object_, false);
    lv_obj_invalidate(object_);
}
void SidePanel::draw(lv_event_t *event) {
    const auto &p = *static_cast<SidePanel *>(lv_event_get_user_data(event));
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(p.object_, &area);
    const auto &c = p.colors_.menu;
    const auto *f11 = Elements::font(11);
    const int x0 = area.x1, y0 = area.y1;
    rect(layer, x0, y0, Width, Height, c.surface, true, c.frame, true, 3);
    const int tabsLeft = TabsRight - int(p.tabs_) * TabWidth - (p.tabs_ ? int(p.tabs_ - 1) * TabGap : 0);
    text(layer, p.title_, f11, p.listing_ ? c.accent : c.secondary, x0 + TitleX, y0 + TitleY, (p.tabs_ ? tabsLeft - 4 : Width - Edge) - TitleX);
    for (unsigned i = 0; i < p.tabs_; ++i) {
        const int x = x0 + tabsLeft + int(i) * (TabWidth + TabGap), y = y0 + TabY;
        const bool on = i == p.tabSelected_;
        const uint32_t color = p.colors_.tabs[i];
        rect(layer, x, y, TabWidth, TabHeight, color, on, color, !on, 2);
        text(layer, p.tab_[i], f11, on ? p.colors_.tabInk : color, x, y + 1, TabWidth, LV_TEXT_ALIGN_CENTER);
    }
    // The tabs selected (Up from the first row): the accent around them, Left and Right change the tab.
    if (p.tabsFocused_ && p.tabs_) rect(layer, x0 + tabsLeft - 2, y0 + TabY - 2, TabsRight - tabsLeft + 4, TabHeight + 4, 0, false, c.accent, true, 3);
    int rowTop = y0 + RowsY;
    for (unsigned i = 0; i < p.count_; ++i) {
        const auto &row = p.rows_[i];
        const bool selected = int(i) == p.selected_;
        const int x = x0 + RowsX, down = row.tall ? Tall : 0;
        rect(layer, x, rowTop, RowsWidth, RowHeight + down, c.selection, true, c.accent, selected, 2);
        const int y = rowTop + down; // The value's line (a tall row's second).
        rowTop += Pitch + down;
        const uint32_t mark = selected ? c.accent : c.secondary;
        int right = x + RowsWidth - Edge;
        switch (row.kind) {
        case Kind::Stepper: Marks::triangle(layer, right - 5, y + CaretY, Marks::Direction::Right, mark); right -= CaretRoom; break;
        case Kind::Page: Marks::triangle(layer, right - 5, y + CaretY, Marks::Direction::Right, c.secondary); right -= CaretRoom; break;
        case Kind::Current: rect(layer, right - 5, y + CaretY + 1, 5, 5, c.accent, true, 0, false, 1); right -= CaretRoom; break;
        case Kind::On:
        case Kind::Off: {
            const bool on = row.kind == Kind::On;
            rect(layer, right - SwitchWidth, y + SwitchY, SwitchWidth, SwitchHeight, on ? c.accent : c.track, true, 0, false, SwitchHeight / 2);
            rect(layer, right - SwitchWidth + (on ? SwitchWidth - Knob - 2 : 2), y + SwitchY + 2, Knob, Knob, on ? c.knobOn : c.knob, true, 0, false, Knob / 2);
            right -= SwitchRoom;
            break;
        }
        default: break;
        }
        const int line = lv_font_get_line_height(Elements::font(12));
        const auto top = [&](const lv_font_t *face) { return y + TextY + (line - lv_font_get_line_height(face)) / 2; };
        const int left = right - row.valueWidth;
        text(layer, row.value, row.valueFace, selected ? c.accent : c.text, left, top(row.valueFace), row.valueWidth + 1);
        if (row.kind == Kind::Stepper) Marks::triangle(layer, left - CaretLead, y + CaretY, Marks::Direction::Left, mark);
        const int nameEnd = row.tall ? x + RowsWidth - Edge : left - lead(row.kind) - (row.valueWidth ? NameX : 0);
        text(layer, row.name, row.nameFace, c.text, x + NameX, top(row.nameFace) - down, nameEnd - (x + NameX));
    }
    if (Scrollbar::shown(Rows, p.total_)) Scrollbar::draw(layer, x0 + BarX, y0 + BarY, BarHeight, p.first_, Rows, p.total_, c.track, c.secondary);
}
} // namespace openosc::ui
