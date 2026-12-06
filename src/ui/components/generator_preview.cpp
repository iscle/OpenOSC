#include "openosc/ui/components/generator_preview.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/generator/capabilities.hpp"
#include <cstdio>
#include <cstring>

namespace openosc::ui {
lv_obj_t *GeneratorPreview::create(lv_obj_t *parent) {
    valid_ = described_ = false;
    object_ = lv_obj_create(parent);
    lv_obj_remove_style_all(object_);
    lv_obj_set_scrollable(object_, false);
    lv_obj_add_event_cb(object_, draw, LV_EVENT_DRAW_MAIN, this);
    return object_;
}
void GeneratorPreview::details(const Colors &colors) {
    if (detailed_ && colors == colors_) return;
    detailed_ = true;
    colors_ = colors;
    if (object_) lv_obj_invalidate(object_);
}
void GeneratorPreview::update(const generator::Settings &settings, uint32_t color, const uint16_t *samples, unsigned points, uint32_t revision) {
    using Caps = generator::Capabilities;
    char level[sizeof level_[0]], values[Rows][sizeof values_[0]] = {};
    generator::LevelText::describe(settings, level, sizeof level);
    // The list: the shape by its full name, the level's name or the amplitude, a square's duty.
    unsigned rows = 0;
    TextId names[Rows]{};
    if (detailed_) {
        names[rows] = TextId::Wave;
        i18n::copy(values[rows++], sizeof values[0], generator::ShapeTexts[unsigned(settings.shape) % generator::ShapeCount]);
        names[rows] = Caps::Levels ? TextId::Level : TextId::Amplitude;
        generator::LevelText::name(settings, values[rows++], sizeof values[0]);
        if (!settings.arbitrary() && Caps::duty(settings.shape)) {
            names[rows] = TextId::Duty;
            const unsigned duty = settings.dutyPermille; // 50.5 % as set, not cut to 50 %.
            if (duty % 10) std::snprintf(values[rows++], sizeof values[0], "%u.%u%%", duty / 10, duty % 10);
            else std::snprintf(values[rows++], sizeof values[0], "%u%%", duty / 10);
        }
    }
    const uint32_t shown = settings.arbitrary() && samples ? revision + 1 : 0; // Which waveform it draws (0: a built one).
    if (described_ && shape_ == settings.shape && duty_ == settings.dutyPermille && color_ == color && revision_ == shown &&
        !std::strcmp(level, level_[0]) && rows == rows_ && !std::memcmp(values, values_, sizeof values))
        return;
    described_ = true;
    std::memcpy(level_[0], level, sizeof level);
    generator::LevelText::describe(settings, level_[1], sizeof level_[1], i18n::Variant::Short);
    generator::LevelText::describe(settings, level_[2], sizeof level_[2], i18n::Variant::Compact);
    std::memcpy(values_, values, sizeof values);
    std::memcpy(names_, names, sizeof names);
    rows_ = rows;
    revision_ = shown;
    if (settings.arbitrary()) { // The loaded codes, one in points/96 (their full 0..4095 span on the 0..1000 grid).
        valid_ = samples && generator::ArbitraryLimits::points(points);
        for (unsigned i = 0; valid_ && i < 96; ++i)
            samples_[i] = uint16_t(uint32_t(samples[i * points / 96]) * 1000 / generator::ArbitraryLimits::MaximumCode);
    } else {
        auto preview = settings;
        preview.level=generator::Level::Custom;
        preview.minimumCode = 0;
        preview.maximumCode = 1000;
        valid_ = generator::WaveTable::build(preview, samples_, 96);
    }
    shape_ = settings.shape;
    duty_ = settings.dutyPermille;
    color_ = color;
    lv_obj_invalidate(object_);
}
void GeneratorPreview::curve(lv_layer_t *layer, int x, int y, int width, int height) const {
    if (!valid_) return;
    lv_point_precise_t points[96];
    for (unsigned i = 0; i < 96; ++i)
        points[i] = {lv_value_precise_t(x + int(i) * (width - 1) / 95), lv_value_precise_t(y + (1000 - samples_[i]) * (height - 1) / 1000)};
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(color_);
    line.width = 1;
    line.points = points;
    line.point_cnt = 96;
    lv_draw_line(layer, &line);
}
void GeneratorPreview::drawDetails(lv_layer_t *layer, const lv_area_t &area) const {
    const int width = lv_area_get_width(&area);
    // The frame and its centre line, in the grid's colour; the curve inside with a little air.
    lv_draw_rect_dsc_t frame;
    lv_draw_rect_dsc_init(&frame);
    frame.bg_opa = LV_OPA_TRANSP;
    frame.border_color = lv_color_hex(colors_.frame);
    frame.border_width = 1;
    const lv_area_t box = {area.x1, area.y1 + FrameTop, area.x1 + FrameWidth - 1, area.y1 + FrameTop + FrameHeight - 1};
    lv_draw_rect(layer, &frame, &box);
    lv_draw_line_dsc_t middle;
    lv_draw_line_dsc_init(&middle);
    middle.color = lv_color_hex(colors_.frame);
    middle.width = 1;
    middle.p1 = {lv_value_precise_t(box.x1 + 1), lv_value_precise_t(box.y1 + FrameHeight / 2)};
    middle.p2 = {lv_value_precise_t(box.x2 - 1), lv_value_precise_t(box.y1 + FrameHeight / 2)};
    lv_draw_line(layer, &middle);
    curve(layer, box.x1 + 2, box.y1 + 5, FrameWidth - 4, FrameHeight - 10);
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    const auto *small = Elements::font(11), *regular = Elements::font(12);
    const int listX = area.x1 + ListX, listWidth = width - ListX;
    for (unsigned row = 0; row < rows_; ++row) {
        const int y = area.y1 + FrameTop + int(row) * RowPitch;
        // The value whole at the right (a setting), its name in the version that fits before it.
        const auto *face = TextFit::width(values_[row], regular) <= listWidth - 30 ? regular : small;
        const int valueWidth = TextFit::width(values_[row], face);
        TextDiagnostics::drawn("GeneratorPreview.value", values_[row], face, listWidth);
        const auto candidates = TextCandidates::of(names_[row]);
        auto policy = TextPolicy::single(small, true);
        const int room = listWidth - valueWidth - 6;
        const auto choice = TextFit::choose(candidates, policy, room, RowPitch);
        TextDiagnostics::report("GeneratorPreview.name", candidates, policy, choice, room, RowPitch);
        label.font = small;
        label.text = choice.text;
        label.color = lv_color_hex(colors_.muted);
        label.align = LV_TEXT_ALIGN_LEFT;
        lv_area_t name = {listX, y + 1, listX + room - 1, y + RowPitch - 1};
        lv_draw_label(layer, &label, &name);
        label.font = face;
        label.text = values_[row];
        label.color = lv_color_hex(colors_.text);
        label.align = LV_TEXT_ALIGN_RIGHT;
        lv_area_t value = {area.x2 - valueWidth, y, area.x2, y + RowPitch - 1};
        lv_draw_label(layer, &label, &value);
    }
    // What sets the level (no calibrated amplitude exists): whole, else shorter.
    label.font = small;
    label.align = LV_TEXT_ALIGN_LEFT;
    label.color = lv_color_hex(colors_.muted);
    label.text = level_[0];
    for (unsigned i = 1; i < 3 && TextFit::width(label.text, small) > width; ++i) label.text = level_[i];
    TextDiagnostics::drawn("GeneratorPreview.note", label.text, small, width);
    lv_area_t note = {area.x1, area.y1 + NoteTop, area.x2, area.y1 + NoteTop + lv_font_get_line_height(small) - 1};
    lv_draw_label(layer, &label, &note);
}
void GeneratorPreview::draw(lv_event_t *event) {
    auto &self = *static_cast<GeneratorPreview *>(lv_event_get_user_data(event));
    lv_area_t area;
    lv_obj_get_coords(self.object_, &area);
    const int width = lv_area_get_width(&area), height = lv_area_get_height(&area);
    if (height < 24 || width < 2) return;
    if (self.detailed_) self.drawDetails(lv_event_get_layer(event), area);
    else self.curve(lv_event_get_layer(event), area.x1, area.y1 + 2, width, height - 4);
}
} // namespace openosc::ui
