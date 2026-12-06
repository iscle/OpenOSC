#pragma once
#include "lvgl.h"
#include "openosc/generator/waveform.hpp"
#include "openosc/i18n/text.hpp"

namespace openosc::ui {
// One period of the generator's waveform. Plain (a panel's draft): the curve alone in its box.
// Detailed (the generator's own screen, details()): the curve in a frame with its centre line at
// the left, the settings beside it as a list (Wave, Level or Amplitude, Duty where the shape has
// one), and the note on what sets the level under both. Self-drawn: no objects of its own.
class GeneratorPreview {
public:
    static constexpr int FrameTop = 4, FrameWidth = 150, FrameHeight = 40, ListX = 160, RowPitch = 14, NoteTop = FrameTop + FrameHeight + 4;
    struct Colors {
        uint32_t frame = 0, text = 0, muted = 0;
        bool operator==(const Colors &o) const { return frame == o.frame && text == o.text && muted == o.muted; }
    };
    lv_obj_t *create(lv_obj_t *parent);
    // An Arbitrary setting draws `samples` (its `points` codes, `revision` the loaded one's); none: no curve.
    void update(const generator::Settings &settings, uint32_t color, const uint16_t *samples = nullptr, unsigned points = 0, uint32_t revision = 0);
    void details(const Colors &colors); // The frame, the list and the note too, from the next update().
    unsigned rows() const { return rows_; } // Tests.
    const char *value(unsigned row) const { return row < rows_ ? values_[row] : ""; }
    const char *note() const { return level_[0]; }

private:
    static constexpr unsigned Rows = 3;
    static void draw(lv_event_t *event);
    void drawDetails(lv_layer_t *layer, const lv_area_t &area) const;
    void curve(lv_layer_t *layer, int x, int y, int width, int height) const;
    lv_obj_t *object_ = nullptr;
    uint16_t samples_[96]{};
    // generator::LevelText::describe(): the note, whole and in its shorter versions for a line it
    // does not fit (UTF-8: Cyrillic takes two bytes a letter).
    char level_[3][112] = {"", "", ""};
    TextId names_[Rows]{};
    char values_[Rows][24]{};
    unsigned rows_ = 0;
    generator::Shape shape_ = generator::Shape::Sine;
    uint16_t duty_ = 0;
    uint32_t revision_ = 0;
    uint32_t color_ = 0;
    Colors colors_;
    bool valid_ = false, detailed_ = false, described_ = false;
};
} // namespace openosc::ui
