#include "openosc/ui/components/key_hints.hpp"
#include "openosc/i18n/utf8.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/marks.hpp"
#include <cstring>

namespace openosc::ui {
namespace {
constexpr int Unfit = 1 << 14; // A layout that cannot be shown: wider than any screen.
const lv_font_t *face() { return Elements::font(11); }
void text(lv_layer_t *layer, const char *value, uint32_t color, int x, int y, int right) {
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.font = face();
    label.color = lv_color_hex(color);
    label.text = value;
    label.text_local = 1;
    label.flag = LV_TEXT_FLAG_EXPAND; // One line: laid out to fit, never wrapped.
    const lv_area_t box = {lv_coord_t(x), lv_coord_t(y), lv_coord_t(right), lv_coord_t(y + lv_font_get_line_height(label.font) - 1)};
    lv_draw_label(layer, &label, &box);
}
} // namespace
int KeyHintBar::layout(const KeyHints &hints, unsigned count, unsigned variant) {
    size_t used = 0;
    int x = Margin;
    count_ = 0;
    const auto v = i18n::Variant(variant);
    for (unsigned i = 0; i < count && i < KeyHints::Capacity; ++i) {
        const auto &h = hints.parts[i];
        auto &p = parts_[i];
        p = {};
        p.key = h.key;
        p.x = int16_t(x);
        const bool arrows = h.key == KeyHint::Key::UpDown || h.key == KeyHint::Key::LeftRight;
        // Room for the longest key name and action before either is written: a text is never cut.
        const char *name = h.name ? h.name : "";
        const auto candidates = TextCandidates::of(h.action);
        const char *action = candidates.text[variant < candidates.count ? variant : candidates.count - 1];
        if (used + std::strlen(tr(TextId::HintHold, v)) + std::strlen(name) + std::strlen(action) + 2 > sizeof text_) return Unfit;
        p.name = uint8_t(used);
        if (arrows) text_[used] = 0;
        else if (h.key == KeyHint::Key::Hold) i18n::format<TextId::HintHold>(text_ + used, sizeof text_ - used, v, name);
        else utf8::copy(text_ + used, sizeof text_ - used, name);
        p.nameWidth = int16_t(arrows ? Marks::PairWidth : TextFit::width(text_ + used, face()));
        used += std::strlen(text_ + used) + 1;
        p.action = uint8_t(used);
        utf8::copy(text_ + used, sizeof text_ - used, action);
        p.actionX = int16_t(x + p.nameWidth + (arrows ? PairGap : KeyGap));
        x = p.actionX + TextFit::width(text_ + used, face());
        used += std::strlen(text_ + used) + 1;
        count_ = i + 1;
        if (i + 1 < count) x += PartGap;
    }
    return x - Margin;
}
void KeyHintBar::show(lv_obj_t *parent, int y, const KeyHints &hints, const Colors &colors) {
    if (hints.empty() || !parent) { hide(); return; }
    if (!object_) {
        object_ = lv_obj_create(parent);
        lv_obj_remove_style_all(object_);
        lv_obj_set_clickable(object_, false);
        lv_obj_set_scrollable(object_, false);
        lv_obj_set_size(object_, Width, Height);
        lv_obj_add_event_cb(object_, draw, LV_EVENT_DRAW_MAIN, this);
        lv_obj_add_event_cb(object_, [](lv_event_t *event) {
            static_cast<KeyHintBar *>(lv_event_get_user_data(event))->object_ = nullptr;
        }, LV_EVENT_DELETE, this);
    }
    colors_ = colors;
    // Every part in the actions' Full, then Short, then Compact versions; else the Compact line
    // without its last parts (the first one always shows: reported when even that is too wide).
    constexpr int Room = Width - 2 * Margin;
    unsigned count = hints.count < KeyHints::Capacity ? hints.count : KeyHints::Capacity;
    int width = Unfit;
    for (unsigned variant = 0; variant < 3 && width > Room; ++variant) width = layout(hints, count, variant);
    while (width > Room && count > 1) width = layout(hints, --count, 2);
    width_ = width;
#if defined(OPENOSC_TEXT_DIAGNOSTICS)
    if (width > Room || count < hints.count) { // A hint left out is a finding, not a failure; a line still too wide is one.
        const auto &last = hints.parts[count < hints.count ? count : 0];
        TextChoice choice;
        choice.text = last.action.text(); choice.font = face(); choice.width = width; choice.height = Height;
        choice.outcome = TextChoice::Outcome::Overflow;
        auto policy = TextPolicy::single(face());
        policy.critical = width > Room;
        TextDiagnostics::report("KeyHints", TextCandidates::of(last.action), policy, choice, Room, Height);
    }
#endif
    lv_obj_set_pos(object_, 0, y);
    lv_obj_set_hidden(object_, false);
    lv_obj_invalidate(object_);
}
void KeyHintBar::colors(const Colors &colors) {
    if (colors == colors_) return;
    colors_ = colors;
    if (visible()) lv_obj_invalidate(object_);
}
void KeyHintBar::draw(lv_event_t *event) {
    const auto &bar = *static_cast<KeyHintBar *>(lv_event_get_user_data(event));
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(bar.object_, &area);
    // The row's own line on the screen's background: the triangles level with the capitals.
    const int line = lv_font_get_line_height(face());
    const int top = area.y1 + (Height - line) / 2;
    const int marks = top + 3;
    for (unsigned i = 0; i < bar.count_; ++i) {
        const auto &p = bar.parts_[i];
        const int x = area.x1 + p.x;
        if (p.key == KeyHint::Key::UpDown || p.key == KeyHint::Key::LeftRight)
            Marks::pair(layer, x, marks, p.key == KeyHint::Key::UpDown, bar.colors_.key);
        else text(layer, bar.text_ + p.name, bar.colors_.key, x, top, area.x2);
        text(layer, bar.text_ + p.action, bar.colors_.action, area.x1 + p.actionX, top, area.x2);
    }
}
} // namespace openosc::ui
