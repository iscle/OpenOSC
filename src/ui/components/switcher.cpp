#include "openosc/ui/components/switcher.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/paint.hpp"
#include <cstdio>
#include <cstring>

namespace openosc::ui {
namespace {
constexpr int TitleHeight = 14, TileTop = TitleHeight, TileHeight = 50, TileWidth = 76, TilePitch = 80, TileX = 2;
constexpr TextId Names[Switcher::Tiles] = {TextId::WakeScope, TextId::WakeMeter, TextId::InstrumentGenerator, TextId::MsgBode};
// The signs, on a 20 x 10 grid: a square wave, a dial with its needle, a sine, a low-pass response.
struct Sign { uint8_t count; int8_t points[9][2]; };
constexpr Sign Signs[Switcher::Tiles] = {
    {8, {{0, 9}, {4, 9}, {4, 1}, {10, 1}, {10, 9}, {16, 9}, {16, 1}, {20, 1}}},
    {7, {{1, 9}, {2, 5}, {6, 2}, {10, 1}, {14, 2}, {18, 5}, {19, 9}}},
    {9, {{0, 5}, {2, 2}, {5, 1}, {8, 2}, {10, 5}, {12, 8}, {15, 9}, {18, 8}, {20, 5}}},
    {5, {{0, 2}, {9, 2}, {12, 3}, {15, 6}, {20, 9}}},
};
// A tile's name: IBM Plex 12, the condensed 11 for one too wide ("Осциллограф").
const lv_font_t *nameFace(const char *name) {
    return TextFit::width(name, Elements::font(12)) <= TileWidth - 4 ? Elements::font(12) : Elements::font(11);
}
void lines(lv_layer_t *layer, int x, int y, const int8_t (*points)[2], unsigned count, uint32_t color) {
    lv_point_precise_t path[9];
    for (unsigned i = 0; i < count && i < 9; ++i) path[i] = {lv_value_precise_t(x + points[i][0]), lv_value_precise_t(y + points[i][1])};
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(color);
    line.width = 1;
    line.points = path;
    line.point_cnt = count;
    lv_draw_line(layer, &line);
}
} // namespace
Switcher::Colors Switcher::Colors::of(const Theme &theme) {
    Colors c{theme.panel, theme.grid, theme.foreground, theme.muted, theme.accent, theme.background, {}};
    for (unsigned i = 0; i < 3; ++i) c.signs[i] = theme.elements[i][unsigned(ElementId::Parameters)].color;
    c.signs[Bode] = theme.accent;
    return c;
}
void Switcher::show(lv_obj_t *parent, int y, const Data &data, const Colors &colors) {
    if (!parent) return;
    if (!object_) {
        object_ = lv_obj_create(parent);
        lv_obj_remove_style_all(object_);
        lv_obj_set_clickable(object_, false);
        lv_obj_set_scrollable(object_, false);
        lv_obj_set_size(object_, Width, Height);
        lv_obj_add_event_cb(object_, draw, LV_EVENT_DRAW_MAIN, this);
        lv_obj_add_event_cb(object_, [](lv_event_t *event) {
            static_cast<Switcher *>(lv_event_get_user_data(event))->object_ = nullptr;
        }, LV_EVENT_DELETE, this);
    }
    data_ = data;
    for (auto &line : data_.status) line[sizeof line - 1] = 0;
    colors_ = colors;
    const auto *small = Elements::font(11);
    // "ON 1kHz" too wide for its tile (long words for ON): the frequency alone, in the output colour, says the same.
    if (data_.generatorOn && TextFit::width(data_.status[2], small) > TileWidth - 4)
        if (const char *space = std::strrchr(data_.status[2], ' ')) std::memmove(data_.status[2], space + 1, std::strlen(space + 1) + 1);
    for (unsigned i = 0; i < Tiles; ++i) { // A name is never cut; a state line too long is a finding.
        TextDiagnostics::drawn("Switcher.name", tr(Names[i]), nameFace(tr(Names[i])), TileWidth - 4);
        TextDiagnostics::drawn("Switcher.status", data_.status[i], small, TileWidth - 4);
    }
    lv_obj_set_pos(object_, 0, y);
    lv_obj_set_hidden(object_, false);
    lv_obj_move_foreground(object_);
    lv_obj_invalidate(object_);
}
void Switcher::draw(lv_event_t *event) {
    const auto &self = *static_cast<Switcher *>(lv_event_get_user_data(event));
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(self.object_, &area);
    const auto &c = self.colors_;
    const auto &d = self.data_;
    const auto *small = Elements::font(11);
    Paint::box(layer, area, c.panel);
    const lv_area_t rule = {area.x1, area.y1, area.x2, area.y1};
    Paint::box(layer, rule, c.accent);
    Paint::text(layer, tr(TextId::SwitcherTitle), small, c.muted, area.x1 + 6, area.y1 + 2, Width - 12);
    for (unsigned i = 0; i < Tiles; ++i) {
        const bool current = i == d.current;
        const int x = area.x1 + TileX + int(i) * TilePitch, y = area.y1 + TileTop;
        const lv_area_t tile = {lv_coord_t(x), lv_coord_t(y), lv_coord_t(x + TileWidth - 1), lv_coord_t(y + TileHeight - 1)};
        Paint::box(layer, tile, c.tile, 2, 1, current ? c.accent : c.rule);
        if (current) { // The highlighted one: the accent frame and a bar along its bottom edge.
            const lv_area_t bar = {lv_coord_t(x + 1), lv_coord_t(tile.y2 - 2), lv_coord_t(tile.x2 - 1), lv_coord_t(tile.y2 - 1)};
            Paint::box(layer, bar, c.accent);
        }
        lines(layer, x + (TileWidth - 20) / 2, y + 5, Signs[i].points, Signs[i].count, c.signs[i]);
        if (i == 1) { // The dial's needle.
            static constexpr int8_t needle[2][2] = {{10, 9}, {14, 4}};
            lines(layer, x + (TileWidth - 20) / 2, y + 5, needle, 2, c.signs[i]);
        }
        const auto *face = nameFace(tr(Names[i]));
        Paint::text(layer, tr(Names[i]), face, c.text, x + 2, y + 17 + (face == small ? 1 : 0), TileWidth - 4, Paint::Align::Center);
        Paint::text(layer, d.status[i], small, i == 2 && d.generatorOn ? c.signs[2] : c.muted, x + 2, y + 32, TileWidth - 4, Paint::Align::Center);
    }
}
} // namespace openosc::ui
