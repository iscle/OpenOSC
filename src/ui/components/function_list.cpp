#include "openosc/ui/components/function_list.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/measurement/meter_function.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include <algorithm>
#include <cstdio>

namespace openosc::ui {
namespace {
constexpr unsigned NameBytes = 64;
const lv_font_t *rowFace() { return Elements::font(12); }
const lv_font_t *headFace() { return Elements::font(11); }
void text(lv_layer_t *layer, const char *value, const lv_font_t *font, uint32_t color, int x, int y, int right, lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.font = font;
    label.color = lv_color_hex(color);
    label.text = value;
    label.text_local = 1;
    label.align = align;
    label.flag = LV_TEXT_FLAG_EXPAND;
    const lv_area_t box = {lv_coord_t(x), lv_coord_t(y), lv_coord_t(right), lv_coord_t(y + lv_font_get_line_height(font) - 1)};
    lv_draw_label(layer, &label, &box);
}
} // namespace
FunctionList::Colors FunctionList::Colors::of(const Theme &theme) {
    return {theme.panel, theme.accent, theme.foreground, theme.muted, theme.accent, ParameterBar::ink(theme.accent), theme.grid};
}
void FunctionList::name(MeterGroups::Entry entry, char *out, size_t size) {
    const unsigned index = unsigned(entry.function);
    std::snprintf(out, size, "%s%s", index < MeterFunctionCount ? tr(MeterFunctions[index].name) : "", entry.vfc ? " VFC" : "");
}
const char *FunctionList::unit(MeterGroups::Entry entry, bool fahrenheit) {
    using F = dmm::Function;
    switch (entry.function) {
    case F::VoltageDc: case F::VoltageAc: case F::Diode: return "V";
    case F::Resistance: return "\xce\xa9"; // Ohm.
    case F::Continuity: return tr(TextId::PickerBeep);
    case F::Capacitance: return "F";
    case F::CurrentDc: case F::CurrentAc: return "A";
    case F::MillivoltsDc: case F::MillivoltsAc: return "mV";
    case F::MilliampsDc: case F::MilliampsAc: return "mA";
    case F::Temperature: return fahrenheit ? "\xc2\xb0""F" : "\xc2\xb0""C";
    default: return "";
    }
}
namespace {
void header(unsigned key, unsigned selected, unsigned count, i18n::Variant variant, char *out, size_t size) {
    char name[4];
    std::snprintf(name, sizeof name, "F%u", key + 1);
    i18n::format<TextId::PickerHeader>(out, size, variant, name, i18n::Integer(long(selected + 1)), i18n::Integer(long(count)));
}
} // namespace
bool FunctionList::show(lv_obj_t *parent, const lv_area_t &card, int top, int above, int bottom, const lv_area_t &keep, unsigned key,
                        unsigned selected, bool currentInput, bool fahrenheit, const Colors &colors) {
    if (!parent || key >= MeterGroups::Keys) { hide(); return false; }
    MeterGroups::Entry entries[MeterGroups::Maximum];
    const unsigned count = MeterGroups::functions(key, currentInput, entries);
    if (selected >= count) { hide(); return false; }
    int width = std::max<int>(lv_area_get_width(&card), MinimumWidth);
    char label[NameBytes];
    for (unsigned i = 0; i < count; ++i) {
        name(entries[i], label, sizeof label);
        width = std::max(width, TextFit::width(label, rowFace()) + UnitGap + TextFit::width(unit(entries[i], fahrenheit), headFace()) + 2 * (Inset + TextInset));
    }
    const int height = Header + int(count) * Row + Foot;
    const int screen = lv_obj_get_width(parent);
    if (width > screen - 4 || height > bottom - top) { hide(); return false; }
    // The header in its longest version that fits the list.
    unsigned variant = 0;
    for (; variant < 2; ++variant) {
        header(key, selected, count, i18n::Variant(variant), label, sizeof label);
        if (TextFit::width(label, headFace()) <= width - 2 * (Inset + TextInset)) break;
    }
    // Over the card, centred on it and kept on the screen; under it where there is no room above.
    int x = std::clamp(int(card.x1 + card.x2 + 1 - width) / 2, 2, screen - 2 - width);
    int y = std::min<int>(card.y1 - Gap, above) - height;
    if (y < top) y = card.y2 + 1 + Gap;
    if (y + height > bottom) { hide(); return false; }
    // The reading is never covered where the list has another place on its row.
    if (keep.x2 >= keep.x1 && keep.y2 >= keep.y1 && y <= keep.y2 && y + height - 1 >= keep.y1 && x <= keep.x2 && x + width - 1 >= keep.x1) {
        if (keep.x1 - Gap - width >= 2) x = keep.x1 - Gap - width;
        else if (keep.x2 + 1 + Gap + width <= screen - 2) x = keep.x2 + 1 + Gap;
    }
    if (!object_) {
        object_ = lv_obj_create(parent);
        lv_obj_remove_style_all(object_);
        lv_obj_set_clickable(object_, false);
        lv_obj_set_scrollable(object_, false);
        lv_obj_add_event_cb(object_, draw, LV_EVENT_DRAW_MAIN, this);
        lv_obj_add_event_cb(object_, [](lv_event_t *event) {
            static_cast<FunctionList *>(lv_event_get_user_data(event))->object_ = nullptr;
        }, LV_EVENT_DELETE, this);
    }
    for (unsigned i = 0; i < count; ++i) entries_[i] = entries[i];
    key_ = key; count_ = count; selected_ = selected; colors_ = colors; fahrenheit_ = fahrenheit; headVariant_ = uint8_t(variant);
    lv_obj_set_pos(object_, x, y);
    lv_obj_set_size(object_, width, height);
    lv_obj_set_hidden(object_, false);
    lv_obj_move_foreground(object_);
    lv_obj_invalidate(object_);
    return true;
}
void FunctionList::remaining(unsigned permille) {
    permille = std::min(permille, 1000U);
    if (permille == remaining_) return;
    const int width = object_ ? lv_obj_get_width(object_) : 0, before = barWidth(width);
    remaining_ = permille;
    if (!visible() || barWidth(width) == before) return;
    lv_area_t area; // The bar's rows alone.
    lv_obj_get_coords(object_, &area);
    area.y1 = lv_coord_t(area.y2 - Foot + 1);
    lv_obj_invalidate_area(object_, &area);
}
void FunctionList::draw(lv_event_t *event) {
    const auto &self = *static_cast<FunctionList *>(lv_event_get_user_data(event));
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(self.object_, &area);
    const auto &c = self.colors_;
    lv_draw_rect_dsc_t box;
    lv_draw_rect_dsc_init(&box);
    box.bg_color = lv_color_hex(c.panel); box.bg_opa = LV_OPA_COVER; box.radius = 3;
    box.border_color = lv_color_hex(c.frame); box.border_width = 1; box.border_opa = LV_OPA_COVER;
    lv_draw_rect(layer, &box, &area);
    // The key and where the candidate stands: "F2 group, 2 of 4".
    char label[NameBytes];
    header(self.key_, self.selected_, self.count_, i18n::Variant(self.headVariant_), label, sizeof label);
    const int left = area.x1 + Inset + TextInset, right = area.x2 - Inset - TextInset;
    const int headY = area.y1 + 1 + (Header - 1 - lv_font_get_line_height(headFace())) / 2;
    TextDiagnostics::drawn("FunctionList.header", label, headFace(), right - left + 1);
    text(layer, label, headFace(), c.muted, left, headY, right);
    lv_draw_rect_dsc_init(&box);
    box.bg_color = lv_color_hex(c.accent); box.bg_opa = LV_OPA_COVER; box.radius = 2;
    const int inRow = (Row - lv_font_get_line_height(rowFace())) / 2, unitDrop = lv_font_get_line_height(rowFace()) - lv_font_get_line_height(headFace());
    for (unsigned i = 0; i < self.count_; ++i) {
        const int y = area.y1 + Header + int(i) * Row;
        const bool on = i == self.selected_;
        if (on) {
            const lv_area_t row = {lv_coord_t(area.x1 + Inset), lv_coord_t(y), lv_coord_t(area.x2 - Inset), lv_coord_t(y + Row - 1)};
            lv_draw_rect(layer, &box, &row);
        }
        name(self.entries_[i], label, sizeof label);
        text(layer, label, rowFace(), on ? c.ink : c.text, left, y + inRow, right);
        text(layer, unit(self.entries_[i], self.fahrenheit_), headFace(), on ? c.ink : c.muted, left, y + inRow + unitDrop - 1, right, LV_TEXT_ALIGN_RIGHT);
    }
    // The countdown: what is left of the bar, on its track.
    lv_draw_rect_dsc_init(&box);
    box.bg_opa = LV_OPA_COVER; box.radius = 0;
    const int barY = area.y2 - Foot + 2;
    box.bg_color = lv_color_hex(c.track);
    const lv_area_t track = {lv_coord_t(left), lv_coord_t(barY), lv_coord_t(right), lv_coord_t(barY + Bar - 1)};
    lv_draw_rect(layer, &box, &track);
    if (const int width = self.barWidth(lv_area_get_width(&area)); width > 0) {
        box.bg_color = lv_color_hex(c.accent);
        const lv_area_t bar = {lv_coord_t(left), lv_coord_t(barY), lv_coord_t(left + width - 1), lv_coord_t(barY + Bar - 1)};
        lv_draw_rect(layer, &box, &bar);
    }
}
} // namespace openosc::ui
