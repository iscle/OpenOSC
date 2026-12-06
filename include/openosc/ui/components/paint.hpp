#pragma once
#include "openosc/ui/components/text_fit.hpp"
#include "lvgl.h"

namespace openosc::ui {
// What the self-drawn overlays (NumberBox, KeyGuide, Switcher) share: one line of text and a filled,
// optionally framed box on a draw event's layer. No object, no state.
struct Paint {
    enum class Align : uint8_t { Left, Right, Center };
    // `value` on one line from (x, y), never wrapped, clipped at x + width; Right and Center place it
    // in that width. The text must outlive the draw event only (it is copied by LVGL).
    static void text(lv_layer_t *layer, const char *value, const lv_font_t *font, uint32_t color, int x, int y, int width,
                     Align align = Align::Left) {
        if (!value || !value[0] || width <= 0) return;
        lv_draw_label_dsc_t label;
        lv_draw_label_dsc_init(&label);
        label.font = font;
        label.color = lv_color_hex(color);
        label.text = value;
        label.text_local = 1;
        label.flag = LV_TEXT_FLAG_EXPAND;
        if (align != Align::Left) {
            const int free = width - TextFit::width(value, font);
            if (free > 0) x += align == Align::Right ? free : free / 2;
        }
        const lv_area_t box = {lv_coord_t(x), lv_coord_t(y), lv_coord_t(x + width - 1), lv_coord_t(y + lv_font_get_line_height(font) - 1)};
        lv_draw_label(layer, &label, &box);
    }
    static void box(lv_layer_t *layer, const lv_area_t &area, uint32_t fill, int radius = 0, int border = 0, uint32_t frame = 0) {
        lv_draw_rect_dsc_t rect;
        lv_draw_rect_dsc_init(&rect);
        rect.bg_opa = LV_OPA_COVER;
        rect.bg_color = lv_color_hex(fill);
        rect.radius = radius;
        rect.border_width = border;
        rect.border_color = lv_color_hex(frame);
        rect.border_opa = border ? LV_OPA_COVER : LV_OPA_TRANSP;
        lv_draw_rect(layer, &rect, &area);
    }
};
} // namespace openosc::ui
