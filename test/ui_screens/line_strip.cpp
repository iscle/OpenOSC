// A width-one scope trace must leave the same RGB565 pixels as LVGL, including the clip edges.
#include "../../src/ui/scope/line_strip.hpp"
#include "src/draw/lv_draw_private.h"
#include "src/draw/sw/lv_draw_sw.h"
#include <cstring>
#include <initializer_list>

bool lineStripPixels() {
    constexpr unsigned Width = 32, Height = 48;
    alignas(8) uint16_t actual[Width * Height], expected[Width * Height];
    lv_draw_buf_t buffer{};
    lv_layer_t layer{};
    layer.draw_buf = &buffer;
    layer.color_format = LV_COLOR_FORMAT_RGB565;
    layer.buf_area = {0, 0, Width - 1, Height - 1};
    lv_draw_task_t task{};
    task.target_layer = &layer;
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.base.layer = &layer;
    line.color = lv_color_hex(0xfacc15);
    line.raw_end = true;
    const auto target = [&](uint16_t *pixels) {
        std::memset(pixels, 0x55, sizeof actual);
        lv_draw_buf_init(&buffer, Width, Height, LV_COLOR_FORMAT_RGB565, Width * 2, pixels, sizeof actual);
    };
    for (int dx = 1; dx <= 13; ++dx) {
        lv_point_precise_t points[] = {{4, 3}, {4 + dx, 43}, {4 + 2 * dx, 3}};
        for (int inset : {0, 6}) {
            task.clip_area = {inset, inset, int(Width) - 1 - inset, int(Height) - 1 - inset};
            target(expected);
            for (int i = 0; i < 2; ++i) {
                line.p1 = points[i];
                line.p2 = points[i + 1];
                lv_draw_sw_line(&task, &line);
            }
            target(actual);
            line.points = points;
            line.point_cnt = 3;
            openosc::plot::drawLineStrip(&task, line);
            line.points = nullptr;
            line.point_cnt = 0;
            if (std::memcmp(actual, expected, sizeof actual)) return false;
        }
    }
    return true;
}
