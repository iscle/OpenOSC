#pragma once
#include "lvgl.h"
#include "openosc/ui/scope/model.hpp"
#include "openosc/ui/scope/channel_view.hpp"
#include "openosc/ui/scope/plot_frame.hpp"
#include "openosc/ui/scope/record_gaps.hpp"
#include "openosc/ui/scope/spectrum_labels.hpp"
#include "openosc/settings/color_value.hpp"

namespace openosc::plot {
// The plot's colours. trigger: FollowSource draws the trigger marks in the source channel's colour;
// tagText: Contrast writes on a coloured tag (zero tags, the active cursor's) in the ink that
// contrasts with that tag (ColorContrast); readout: neutral texts on the plot (scales, record-edge
// and spectrum labels). The Scope appearance's Trigger, TagText and Readout roles (ScopeLook).
// channels: the on-screen CH1 and CH2 slots' colours; view: the slot each input shows in (channel()).
struct Palette {
    static constexpr uint32_t FollowSource = 0xffffffffu, Contrast = 0xfffffffeu;
    uint32_t background = 0, grid = 0, channels[2]{}, math = 0, reference = 0xa78bfa, cursor = 0xe2e8f0;
    uint32_t gridMajor = 0; // The plot's frame and centre lines: the grid colour part-way to the muted text.
    uint32_t trigger = FollowSource, tagText = Contrast, readout = 0xe2e8f0;
    ChannelView view;
    uint32_t channel(unsigned input) const { return channels[view.slot(input)]; } // An input's colour on screen.
    uint32_t triggerColor(unsigned source) const { return trigger == FollowSource ? channel(source) : trigger; }
    uint32_t tagInk(uint32_t fill) const { return tagText == Contrast ? ColorContrast::ink(fill) : tagText; }
};
// The trigger level marker's limit feedback (issue #61), drawn at the plot's right edge only. limit:
// the level at the upper (+1) or lower (-1) end of its range, a small "!" badge beside the marker
// while it stays there; pulse: a press against that end, the marker drawn larger (TriggerPulse's beats).
struct TriggerMark {
    int8_t limit = 0;
    bool pulse = false;
    bool operator==(const TriggerMark &o) const { return limit == o.limit && pulse == o.pulse; }
    bool operator!=(const TriggerMark &o) const { return !(*this == o); }
};
class Painter {
public:
    // frame: the whole waveform object; the plot is frame less the PlotFrame margins. window: the
    // columns of the whole plot when the object shows only their centre (a Scope side panel: the
    // model stays projected on `window` columns, the object is narrower; 0: the object's own).
    Painter(lv_layer_t *layer, const lv_area_t &frame, Model &model, const Palette &palette,
            bool inlineScales = true, TriggerMark trigger = {}, int counterHeight = 0, int noteHeight = 0, int window = 0)
        : layer_(layer), frame_(frame), area_(plotArea(whole(frame, window), model.options())), shown_(shown(frame, area_)),
          shift_(shown_.x1 - area_.x1), model_(model), palette_(palette), inlineScales_(inlineScales),
          trigger_(trigger), counterHeight_(counterHeight), noteHeight_(noteHeight) {}
    void draw();
    // The object's frame as it would be with all `window` columns, the shown ones in its centre.
    static lv_area_t whole(const lv_area_t &frame, int window) {
        const int visible = PlotFrame::plotWidth(lv_area_get_width(&frame));
        if (window <= visible) return frame;
        const int x = frame.x1 - (window - visible) / 2;
        return {x, frame.y1, x + PlotFrame::Left + window + PlotFrame::Right - 1, frame.y2};
    }
    // The part of the plot `area` the object `frame` shows.
    static lv_area_t shown(const lv_area_t &frame, const lv_area_t &area) {
        const int left = frame.x1 + PlotFrame::Left, right = frame.x2 - PlotFrame::Right;
        return {area.x1 > left ? area.x1 : left, area.y1, area.x2 < right ? area.x2 : right, area.y2};
    }
    static lv_area_t plotArea(const lv_area_t &frame, const Options &options) {
        const auto fitted = PlotFrame::fit(PlotFrame::plotWidth(lv_area_get_width(&frame)),
                                           PlotFrame::plotHeight(lv_area_get_height(&frame)), options.usesSquareGrid());
        const int x = frame.x1 + PlotFrame::Left + fitted.x, y = frame.y1 + PlotFrame::Top + fitted.y;
        return {x, y, x + fitted.width - 1, y + fitted.height - 1};
    }

private:
    void grid();
    // A channel's trace colour at its brightness (GitHub #86), once a layer: the marks, tags and
    // labels keep the channel's own colour (Palette::channels).
    uint32_t traceColor(unsigned channel) const;
    void recordGaps(const RecordGaps &gaps);      // The window's parts outside the record (record_edges.cpp).
    void recordEdges(const RecordGaps &gaps);     // Their dashed edges, over the grid.
    void recordGapLabels(const RecordGaps &gaps);
    void traces();
    void glow(unsigned channel);
    void density(unsigned channel); // A graded channel's density plane, from its own palette (GitHub #85).
    bool densityShown(unsigned channel) const; // Graded with levels to draw: no trace, no glow over it.
    void spectrum();
    void persistence();
    void markers();
    void cursors();
    void scales();
    void trace(const Trace &trace, uint32_t color, uint8_t opacity, unsigned width, Style style,
               int offset = 0, bool center = false);
    void queueTrace(const Trace &trace, uint32_t color, uint8_t opacity, unsigned width, Style style, int offset, bool center);
    void xy(const Point *points, unsigned count, uint32_t color, uint8_t opacity, unsigned width,
            Style style);
    void text(const char *text, int x, int y, uint32_t color, int width = 90, bool solid = false, unsigned size = 12);
    void tag(const char *text, int x, int y, uint32_t foreground, uint32_t background);
    void fill(const lv_area_t &box, uint32_t color);
    void line(int x1, int y1, int x2, int y2, uint32_t color, uint8_t opacity = 255, bool dashed = false, unsigned width = 1);
    void cursorLine(CursorLine name, const char *label, int x1, int y1, int x2, int y2, int tagX, int tagY);
    void triangle(Point a, Point b, Point c, uint32_t color);
    void zeroTag(unsigned channel, int zero, int centre, int bottom);
    void limitBadge(int y, int limit, int h, uint32_t color); // TriggerMark::limit beside the marker at y.
    lv_layer_t *layer_;
    // area_: the whole plot; drawing coordinates are relative to its corner. shown_: its part on
    // show (all of it, but in a side panel); shift_: the first shown column.
    lv_area_t frame_, area_, shown_;
    int shift_;
    void mark(int x, int y, int direction, int depth, uint32_t color); // A trigger marker: its tip at (x, y).
    Model &model_;
    const Palette &palette_;
    bool inlineScales_;
    TriggerMark trigger_;
    int counterHeight_, noteHeight_;
    SpectrumLabels spectrumLabels_{}; // The FFT view's labels, set by spectrum() before its cursors().
};
class Path {
public:
    Path(lv_layer_t *layer, const lv_area_t &area, uint32_t color, uint8_t opacity, unsigned width,
         Statistics &statistics);
    Path(lv_draw_task_t *task, const lv_area_t &area, uint32_t color, Statistics &statistics);
    ~Path() { flush(false); }
    void vertex(int x, int y);
    void gap();

private:
    void flush(bool keepLast);
    lv_layer_t *layer_;
    const lv_area_t &area_;
    lv_draw_line_dsc_t descriptor_;
    lv_point_precise_t points_[64];
    unsigned count_ = 0;
    Statistics &statistics_;
    lv_draw_task_t *task_ = nullptr;
};
} // namespace openosc::plot
