#pragma once
#include "openosc/ui/components/elements.hpp"
#include "openosc/measurement/dmm/session.hpp"
#include "openosc/ui/components/meter_style.hpp"

namespace openosc::ui {
// The DMM's live trend (display 2), one object over the body above the keys: the function and its
// range at the top left (the compact reading is the screen's, at the top right), the plot with its
// value axis on round values at its left, and under it the time axis row: the span on the left, the
// window's highest and lowest reading in their lines' colours, Now on the right. The window is
// History's fixed span ending now: the curve enters at the right and fills it. The time grid is in
// round steps (2 s .. 10 min a division); the value scale runs between round values (1, 2 or 5 x
// 10^n of the unit as shown) around the window's readings, the extrema dashed lines across it.
class MeterTrend {
public:
    void create(lv_obj_t *parent, const Theme &theme);
    void visible(bool value) { lv_obj_set_hidden(plot_, !value); }
    void palette(const MeterLook &look); // Plot in Background, curve in Bar, grid in the base line colour.
    void update(const dmm::History *history, uint64_t nowUs, Quantity quantity, double reference, bool relative,
                bool peerRelative = false, const char *temperatureUnit = "degC");
    void rows(int rows); // The block's rows: the plot takes what the header, the axis row and Spare leave.
    void header(const char *name, const char *range); // "DC voltage", "Range 2.5 V, AUTO".
    static constexpr int32_t MarkerSize = 3; // The single column's marker (px).
    static constexpr uint8_t NoRow = 255; // A column without readings (rows_).
    // From the block's top: the header's two lines, the plot from PlotTop, AxisGap rows, the axis row.
    static constexpr int NameY = 2, RangeY = 16, PlotTop = 36, AxisGap = 2, AxisHeight = 13, Spare = 22;
    static constexpr int MinimumPlot = 40, MaximumPlot = 124; // rows_ holds a row in seven bits.
    static constexpr int HeaderWidth = 140; // The header's texts end here: the reading's digits start past it.
    static constexpr int AxisWidth = 22, AxisPad = 4; // The value labels' column, at least; their gap to the plot.
    static constexpr int plotHeight(int rows) {
        const int free = rows - PlotTop - AxisGap - AxisHeight - Spare;
        return free < MinimumPlot ? MinimumPlot : free > MaximumPlot ? MaximumPlot : free;
    }
    lv_area_t plot() const; // The plot's frame on the screen (tests).
    const char *maximum() const { return texts_ ? texts_->maximum : ""; }
    const char *minimum() const { return texts_ ? texts_->minimum : ""; }
    const char *range() const { return texts_ ? texts_->range : ""; }
    uint32_t maximumColor() const { return maximumColor_; }
    uint32_t minimumColor() const { return minimumColor_; }
    uint32_t backgroundColor() const { return backgroundColor_; }
    static void spanText(unsigned seconds, char *output, size_t capacity); // "-10 s", "-2 min", "-1 h".
    // A round value step (1, 2 or 5 x 10^n) for about `divisions` steps over range (> 0).
    static double valueStep(double range, unsigned divisions);
    // The time grid of a span: its divisions (each a round step) and their step in seconds.
    static unsigned timeDivisions(unsigned seconds);
private:
    static void drawPlot(lv_event_t *event);
    void drawCurve(lv_layer_t *layer, const lv_area_t &area) const;
    static int columnX(const lv_area_t &area, unsigned column);
    void grid(double bottom, double top, double step); // The value lines' scale; redrawn on a change.
    void holdMarks(const int16_t *columns, unsigned count); // The HOLD marks' columns; redrawn on a change.
    // The texts, from the LVGL heap: the header, the max and min ("max 13.8 kΩ"), the span ("-1 min").
    struct Texts { char name[48], range[72], maximum[48], minimum[48], span[16]; bool empty; };
    void text(char *into, size_t capacity, const char *value); // Redrawn on a change.
    lv_obj_t *plot_ = nullptr;
    Texts *texts_ = nullptr;
    uint8_t *rows_ = nullptr; // Per column: its minimum's and maximum's row; from the LVGL heap (AXI): not in DTCM.
    uint32_t curveColor_ = 0, backgroundColor_ = 0, panelColor_ = 0, inkColor_ = 0xffffff;
    double gridBottom_ = 0, gridTop_ = 0, gridStep_ = 0;
    unsigned timeDivisions_ = 6, drawnDivisions_ = 0; // The time lines' divisions (drawPlot), and as last drawn.
    int16_t marks_[dmm::History::MaxMarks] = {};
    unsigned markCount_ = 0;
    uint32_t gridColor_ = 0, zeroColor_ = 0xffffff; // The value lines; the zero line (the time axis labels' muted colour).
    uint32_t maximumColor_ = 0xffffff, minimumColor_ = 0xffffff; // The extrema's lines and texts.
    double axisFactor_ = 1; // A value label is the value over this (the prefix of the window's magnitude).
    uint8_t axisDecimals_ = 0, height_ = 100, maximumRow_ = NoRow, minimumRow_ = NoRow;
    int16_t axis_ = AxisWidth; // The value labels' column in use.
};
} // namespace openosc::ui
