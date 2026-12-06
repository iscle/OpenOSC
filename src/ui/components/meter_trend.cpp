#include "openosc/ui/components/meter_trend.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/scope/format.hpp"
#include "openosc/ui/format/meter.hpp"
#include "openosc/data/decimal.hpp"
#include "openosc/ui/components/parameter_bar.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <initializer_list>

namespace openosc::ui {
namespace {
constexpr int LabelHeight = 13; // A line of the condensed 11 px face.
constexpr int DashWidth = 3, DashGap = 3; // The extrema's dashed lines.
constexpr int MarkDash = 2, MarkGap = 2; // A HOLD's two dashed lines: their dashes, the pixels between them.
constexpr unsigned ValueDivisions = 4; // About this many round value steps over the window's range.
constexpr uint8_t BreakFlag = 0x80; // An overload with valid readings in the same column.
constexpr uint8_t BreakRow = 254; // An overload with no valid readings.
constexpr float TextContrast = 4.5f; // No text under it (the extrema's are in their lines' colours).
static_assert(MeterTrend::MaximumPlot < BreakRow - BreakFlag);
// `color` as a text on `background`: towards the ink, as little as it takes, keeping its hue.
uint32_t legible(uint32_t color, uint32_t background, uint32_t ink) {
    uint32_t shown = color;
    for (unsigned step = 1; step <= 8 && ParameterBar::contrast(shown, background) < TextContrast; ++step)
        shown = lv_color_to_u32(lv_color_mix(lv_color_hex(ink), lv_color_hex(color), uint8_t(step * 255 / 8))) & 0xffffff;
    return shown;
}
}
unsigned MeterTrend::timeDivisions(unsigned seconds) {
    static constexpr unsigned steps[] = {1, 2, 5, 10, 15, 20, 30, 60, 120, 300, 600, 900, 1200, 1800, 3600};
    for (unsigned step : steps)
        if (seconds % step == 0 && seconds / step <= 6) return seconds / step;
    return 1;
}

double MeterTrend::valueStep(double range, unsigned divisions) {
    const double raw = range / (divisions ? divisions : 1);
    const double power = std::pow(10.0, std::floor(std::log10(raw)));
    const double fraction = raw / power;
    return (fraction <= 1 ? 1 : fraction <= 2 ? 2 : fraction <= 5 ? 5 : 10) * power;
}
// The whole trend, one object (its labels and an lv_chart took a fifth more of LVGL's heap): the
// header, the plot's background, the grid, the HOLD marks, the curve, the frame, the extrema's dashed
// lines over them, the value axis' labels left of the plot and the time axis row under it.
void MeterTrend::drawPlot(lv_event_t *event) {
    auto &self = *static_cast<MeterTrend *>(lv_event_get_user_data(event));
    auto *layer = lv_event_get_layer(event);
    lv_area_t whole;
    lv_obj_get_coords(self.plot_, &whole);
    const lv_area_t area = self.plot();
    const int height = self.height_;
    const Texts &texts = *self.texts_;
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.text_local = 1; // Copied: the buffers change before a deferred draw.
    const auto text = [&](const char *value, int x1, int x2, int y, lv_text_align_t align, uint32_t color, const lv_font_t *font) {
        if (!*value || x2 < x1) return;
        label.text = value; label.align = align; label.color = lv_color_hex(color); label.font = font;
        const lv_area_t box = {x1, y, x2, y + font->line_height - 1};
        lv_draw_label(layer, &label, &box);
    };
    const lv_font_t *small = Elements::font(11);
    // The header: the function, its range under it; the reading keeps the right of these rows.
    // A long function name takes the condensed face (on the 12 px face's baseline).
    const lv_font_t *nominal = Elements::font(12);
    const bool condensed = TextFit::width(texts.name, nominal) > HeaderWidth;
    const lv_font_t *nameFont = condensed ? small : nominal;
    const int drop = (nominal->line_height - nominal->base_line) - (nameFont->line_height - nameFont->base_line);
    TextDiagnostics::drawn("MeterTrend.name", texts.name, nameFont, HeaderWidth);
    TextDiagnostics::drawn("MeterTrend.range", texts.range, small, HeaderWidth);
    text(texts.name, whole.x1, whole.x1 + HeaderWidth - 1, whole.y1 + NameY + drop, LV_TEXT_ALIGN_LEFT, self.inkColor_, nameFont);
    text(texts.range, whole.x1, whole.x1 + HeaderWidth - 1, whole.y1 + RangeY, LV_TEXT_ALIGN_LEFT, self.zeroColor_, small);
    lv_draw_rect_dsc_t background;
    lv_draw_rect_dsc_init(&background);
    background.bg_color = lv_color_hex(self.backgroundColor_);
    lv_draw_rect(layer, &background, &area);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(self.gridColor_); line.width = 1;
    const auto across = [&](int y) {
        line.p1 = {lv_value_precise_t(area.x1), lv_value_precise_t(y)};
        line.p2 = {lv_value_precise_t(area.x2), lv_value_precise_t(y)};
        lv_draw_line(layer, &line);
    };
    // The time lines: the divisions inside the side borders, full height.
    {
        const int inside = lv_area_get_width(&area) - 2;
        for (unsigned i = 1; i < self.timeDivisions_; ++i) {
            const int x = area.x1 + 1 + int(i) * inside / int(self.timeDivisions_);
            line.p1 = {lv_value_precise_t(x), lv_value_precise_t(area.y1)};
            line.p2 = {lv_value_precise_t(x), lv_value_precise_t(area.y2)};
            lv_draw_line(layer, &line);
        }
    }
    // The value lines on the scale's round values, each with its label left of the plot (none where
    // it would touch the one above it).
    const double range = self.gridTop_ - self.gridBottom_, step = self.gridStep_;
    const bool scaled = !texts.empty && range > 0 && step > 0 && std::isfinite(range / step) && range / step <= 20;
    const auto rowOf = [&](double value) { return area.y1 + int(std::lround((1 - (value - self.gridBottom_) / range) * (height - 1))); };
    if (scaled) {
        const int lines = int(std::lround(range / step));
        int last = -1000;
        for (int i = lines; i >= 0; --i) {
            const double value = self.gridBottom_ + i * step;
            const int y = rowOf(value);
            if (i > 0 && i < lines) across(y);
            const int top = std::clamp<int>(y - LabelHeight / 2, area.y1 - 2, area.y2 - LabelHeight + 3);
            if (top < last + LabelHeight - 2) continue;
            char number[16];
            const double shown = std::fabs(value) < step / 2 ? 0 : value / self.axisFactor_; // No "-0.0".
            if (!Decimal::fixed(shown, self.axisDecimals_, number, sizeof number)) continue;
            text(number, whole.x1, area.x1 - AxisPad, top, LV_TEXT_ALIGN_RIGHT, self.zeroColor_, small);
            last = top;
        }
        // Zero, when the window reaches it, in the labels' colour.
        if (self.gridBottom_ < 0 && self.gridTop_ > 0) {
            line.color = lv_color_hex(self.zeroColor_);
            across(rowOf(0));
        }
    }
    // Over every grid line (the curve still over them):
    // Each HOLD: two dashed lines, MarkGap pixels apart, at its column, in the zero line's colour.
    {
        lv_draw_line_dsc_t mark = line;
        mark.color = lv_color_hex(self.zeroColor_); mark.dash_width = MarkDash; mark.dash_gap = MarkDash;
        for (unsigned i = 0; i < self.markCount_; ++i) {
            const int x = columnX(area, unsigned(self.marks_[i]));
            for (const int at : {x - 1, x + MarkGap}) {
                mark.p1 = {lv_value_precise_t(at), lv_value_precise_t(area.y1 + 1)};
                mark.p2 = {lv_value_precise_t(at), lv_value_precise_t(area.y2 - 1)};
                lv_draw_line(layer, &mark);
            }
        }
    }
    self.drawCurve(layer, area);
    // The extrema's dashed lines over the curve's ends: the highest and the lowest reading of the window.
    line.dash_width = DashWidth; line.dash_gap = DashGap;
    if (self.maximumRow_ != NoRow) { line.color = lv_color_hex(self.maximumColor_); across(area.y1 + self.maximumRow_); }
    if (self.minimumRow_ != NoRow) { line.color = lv_color_hex(self.minimumColor_); across(area.y1 + self.minimumRow_); }
    line.dash_width = line.dash_gap = 0;
    // The frame over the lines, the HOLD marks and the curve.
    lv_draw_rect_dsc_t frame;
    lv_draw_rect_dsc_init(&frame);
    frame.bg_opa = LV_OPA_TRANSP; frame.border_color = lv_color_hex(self.gridColor_); frame.border_width = 1;
    lv_draw_rect(layer, &frame, &area);
    if (texts.empty)
        text(tr(TextId::TrendNoSamples), area.x1, area.x2, area.y1 + (height - LabelHeight) / 2, LV_TEXT_ALIGN_CENTER, self.zeroColor_, small);
    // The time axis row: the span and Now at its ends, the extrema spread evenly between them.
    const int axis = area.y2 + 1 + AxisGap;
    const char *now = tr(TextId::TrendNow);
    text(texts.span, area.x1, area.x2, axis, LV_TEXT_ALIGN_LEFT, self.zeroColor_, small);
    text(now, area.x1, area.x2, axis, LV_TEXT_ALIGN_RIGHT, self.zeroColor_, small);
    const auto width = [&](const char *value) {
        lv_point_t size;
        lv_text_get_size(&size, value, small, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        return int(size.x);
    };
    const int from = area.x1 + width(texts.span), to = area.x2 + 1 - width(now);
    const int high = width(texts.maximum), low = width(texts.minimum);
    const int gap = std::max(2, (to - from - high - low) / 3);
    TextDiagnostics::drawn("MeterTrend.extrema", texts.maximum, small, (to - from - low - 6) > 0 ? to - from - low - 6 : 1);
    text(texts.maximum, from + gap, to, axis, LV_TEXT_ALIGN_LEFT, legible(self.maximumColor_, self.panelColor_, self.inkColor_), small);
    text(texts.minimum, from + gap + high + gap, to, axis, LV_TEXT_ALIGN_LEFT, legible(self.minimumColor_, self.panelColor_, self.inkColor_), small);
}
lv_area_t MeterTrend::plot() const {
    lv_area_t whole;
    lv_obj_get_coords(plot_, &whole);
    return {whole.x1 + axis_, whole.y1 + PlotTop, whole.x2, whole.y1 + PlotTop + height_ - 1};
}
void MeterTrend::rows(int rows) {
    const int height = plotHeight(rows);
    lv_obj_set_size(plot_, lv_pct(100), PlotTop + height + AxisGap + AxisHeight);
    if (height == height_) return;
    height_ = uint8_t(height);
    std::fill(rows_, rows_ + 2 * dmm::History::Columns, NoRow); // The next update() places them in the new plot.
    lv_obj_invalidate(plot_);
}
void MeterTrend::header(const char *name, const char *range) {
    text(texts_->name, sizeof texts_->name, name);
    text(texts_->range, sizeof texts_->range, range);
}
// Column c of the window across the inside of the side borders, a column clear each side.
int MeterTrend::columnX(const lv_area_t &area, unsigned c) {
    return area.x1 + 1 + int(c + 1) * (lv_area_get_width(&area) - 2) / int(dmm::History::Columns + 1);
}
// The curve over the grid, drawn here (no lv_chart: its point arrays took a twelfth of LVGL's heap):
// each column's minimum and maximum (rows_: from the plot's top), the one nearer the previous point
// first, so a spike stays a stroke at any span. Empty columns connect across; HOLD and overload
// break the curve. A single reading without a connecting stroke is a MarkerSize square.
void MeterTrend::drawCurve(lv_layer_t *layer, const lv_area_t &area) const {
    if (!rows_) return;
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(curveColor_); line.width = 2;
    const lv_area_t &clip = layer->_clip_area;
    const auto segment = [&](int x1, int y1, int x2, int y2) {
        if (std::max(x1, x2) + line.width < clip.x1 || std::min(x1, x2) - line.width > clip.x2 ||
            std::max(y1, y2) + line.width < clip.y1 || std::min(y1, y2) - line.width > clip.y2) return;
        line.p1 = {lv_value_precise_t(x1), lv_value_precise_t(y1)};
        line.p2 = {lv_value_precise_t(x2), lv_value_precise_t(y2)};
        lv_draw_line(layer, &line);
    };
    unsigned mark = 0;
    bool joined = false, singlePoint = false;
    int lastX = 0, lastY = 0;
    const auto finish = [&] {
        if (singlePoint) {
            lv_draw_rect_dsc_t dot;
            lv_draw_rect_dsc_init(&dot);
            dot.bg_color = line.color;
            const lv_area_t box = {lastX - MarkerSize / 2, lastY - MarkerSize / 2, lastX + MarkerSize / 2, lastY + MarkerSize / 2};
            lv_draw_rect(layer, &dot, &box);
        }
        singlePoint = joined = false;
    };
    for (unsigned c = 0; c < dmm::History::Columns; ++c) {
        while (mark < markCount_ && unsigned(marks_[mark]) <= c) { finish(); ++mark; }
        const auto firstRow = rows_[2 * c];
        if (firstRow == NoRow) continue;
        const bool overload = (firstRow & BreakFlag) != 0;
        if (overload) finish();
        if (firstRow == BreakRow) continue;
        const int x = columnX(area, c);
        int a = area.y1 + (firstRow & ~BreakFlag), b = area.y1 + rows_[2 * c + 1];
        if (joined && std::abs(lastY - b) < std::abs(lastY - a)) std::swap(a, b);
        if (joined) segment(lastX, lastY, x, a);
        if (a != b) segment(x, a, x, b);
        singlePoint = !joined && a == b;
        lastX = x; lastY = b; joined = true;
        if (overload) finish(); // The envelope is known, but its order relative to OL is not.
    }
    finish();
}
void MeterTrend::holdMarks(const int16_t *columns, unsigned count) {
    if (count == markCount_ && std::equal(columns, columns + count, marks_)) return;
    std::copy(columns, columns + count, marks_);
    markCount_ = count;
    lv_obj_invalidate(plot_);
}
void MeterTrend::text(char *into, size_t capacity, const char *value) {
    if (!std::strncmp(into, value, capacity - 1)) return;
    std::snprintf(into, capacity, "%s", value);
    lv_obj_invalidate(plot_);
}
void MeterTrend::grid(double bottom, double top, double step) {
    if (bottom == gridBottom_ && top == gridTop_ && step == gridStep_ && timeDivisions_ == drawnDivisions_) return;
    gridBottom_ = bottom; gridTop_ = top; gridStep_ = step; drawnDivisions_ = timeDivisions_;
    lv_obj_invalidate(plot_);
}
void MeterTrend::spanText(unsigned seconds, char *output, size_t capacity) {
    if (seconds >= 3600 && seconds % 3600 == 0) std::snprintf(output, capacity, "-%u h", seconds / 3600);
    else if (seconds >= 60 && seconds % 60 == 0) std::snprintf(output, capacity, "-%u min", seconds / 60);
    else std::snprintf(output, capacity, "-%u s", seconds);
}
void MeterTrend::create(lv_obj_t *parent, const Theme &theme) {
    plot_ = lv_obj_create(parent); lv_obj_remove_style_all(plot_);
    lv_obj_set_pos(plot_, 0, 0);
    lv_obj_set_size(plot_, lv_pct(100), PlotTop + height_ + AxisGap + AxisHeight);
    lv_obj_set_scrollable(plot_, false);
    backgroundColor_ = theme.background; gridColor_ = theme.grid; zeroColor_ = theme.muted;
    curveColor_ = theme.accent; inkColor_ = theme.foreground; panelColor_ = theme.background;
    maximumColor_ = minimumColor_ = theme.foreground; // palette() gives them their own.
    // Once, from the LVGL heap (AXI, not DTCM): the screen host lives as long as the UI.
    rows_ = static_cast<uint8_t *>(lv_malloc(2 * dmm::History::Columns));
    texts_ = static_cast<Texts *>(lv_malloc_zeroed(sizeof(Texts)));
    LV_ASSERT_MALLOC(rows_); LV_ASSERT_MALLOC(texts_);
    std::fill(rows_, rows_ + 2 * dmm::History::Columns, NoRow);
    lv_obj_add_event_cb(plot_, drawPlot, LV_EVENT_DRAW_MAIN, this);
    // A rebuilt view (a theme or language change) deletes the object: its buffers with it.
    lv_obj_add_event_cb(plot_, [](lv_event_t *event) {
        auto &self = *static_cast<MeterTrend *>(lv_event_get_user_data(event));
        if (lv_event_get_target(event) != self.plot_) return; // A newer one was created already.
        lv_free(self.rows_); lv_free(self.texts_);
        self.rows_ = nullptr; self.texts_ = nullptr; self.plot_ = nullptr;
    }, LV_EVENT_DELETE, this);
}
// The highest reading's line and text in the alert colour, the lowest's in the accent (the ink where
// the curve is the accent's).
void MeterTrend::palette(const MeterLook &look) {
    const auto &palette = look.palette;
    const uint32_t background = look.color(MeterRole::Background), curve = look.color(MeterRole::Bar);
    const uint32_t minimum = palette.accent != curve ? palette.accent : palette.ink;
    if (backgroundColor_ == background && gridColor_ == palette.line && zeroColor_ == palette.muted && curveColor_ == curve &&
        inkColor_ == palette.ink && maximumColor_ == palette.alert && minimumColor_ == minimum) return;
    backgroundColor_ = panelColor_ = background; gridColor_ = palette.line; zeroColor_ = palette.muted; curveColor_ = curve; inkColor_ = palette.ink;
    maximumColor_ = palette.alert; minimumColor_ = minimum;
    lv_obj_invalidate(plot_);
}
// The scale is in the value as shown (REL's offset, degF), between the round values around the
// window's lowest and highest reading; the curve's rows are kept (rows_) and redrawn only on a change.
void MeterTrend::update(const dmm::History *history, uint64_t nowUs, Quantity quantity, double reference, bool relative,
                        bool peerRelative, const char *temperatureUnit) {
    const unsigned seconds = dmm::History::SpanSeconds[history ? history->span() : dmm::History::DefaultSpan];
    char text[64];
    spanText(seconds, text, sizeof text);
    this->text(texts_->span, sizeof texts_->span, text);
    // The window's envelope.
    bool any = false;
    double low = 0, high = 0;
    dmm::History::Column column;
    for (unsigned c = 0; history && c < dmm::History::Columns; ++c) {
        if (!history->column(c, nowUs, column) || column.empty()) continue;
        if (!any || column.minimum < low) low = column.minimum;
        if (!any || column.maximum > high) high = column.maximum;
        any = true;
    }
    const bool temperature = quantity == Quantity::Temperature, delta = relative || peerRelative;
    const double offset = relative ? reference : 0;
    const auto shown = [&](double si) { return temperature ? dmm::TemperatureUnits::display(si - offset, temperatureUnit, delta) : si - offset; };
    // The scale: the round values (the lines' step) at or beyond the window's lowest and highest
    // reading; a flat window gets a step of its value's hundredth, the reading mid-plot or on a line.
    const double lowest = any ? shown(low) : 0, highest = any ? shown(high) : 1;
    double step = 0, bottom = 0, top = 1;
    if (any && std::isfinite(lowest) && std::isfinite(highest)) {
        const double span = highest - lowest, magnitude = std::max(std::fabs(lowest), std::fabs(highest));
        step = MeterTrend::valueStep(span > 0 ? span : magnitude > 0 ? magnitude / 50 : 1e-3, ValueDivisions);
        bottom = std::floor(lowest / step + 1e-9) * step;
        top = std::ceil(highest / step - 1e-9) * step;
        if (!(top > bottom)) { top = bottom + step; if (span <= 0 && lowest <= bottom) bottom -= step; }
    }
    const double scale = top - bottom;
    timeDivisions_ = timeDivisions(seconds); // drawPlot's time lines (redrawn with the scale below).
    // The labels: in the prefix of the scale's larger end, with the decimals its step needs.
    double factor = 1;
    unsigned decimals = 0;
    if (step > 0) {
        const double magnitude = std::max(std::fabs(bottom), std::fabs(top));
        if (!temperature && magnitude > 0) {
            const int group = std::clamp(int(std::floor(std::log10(magnitude) / 3 + 1e-9)), -4, 3);
            factor = std::pow(10.0, 3 * group);
        }
        const double exponent = std::floor(std::log10(step / factor) + 1e-9);
        decimals = exponent < 0 ? unsigned(std::min(6.0, -exponent)) : 0;
    }
    int axis = AxisWidth;
    if (step > 0) { // The column takes its widest label (the ends are the longest).
        const lv_font_t *font = Elements::font(11);
        for (const double value : {bottom, top}) {
            char number[16];
            if (!Decimal::fixed(value / factor, decimals, number, sizeof number)) continue;
            lv_point_t size;
            lv_text_get_size(&size, number, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            axis = std::max(axis, int(size.x) + AxisPad);
        }
    }
    if (axis != axis_ || factor != axisFactor_ || decimals != axisDecimals_) {
        if (axis != axis_) std::fill(rows_, rows_ + 2 * dmm::History::Columns, NoRow); // Nothing to keep: every row is set below.
        axis_ = int16_t(axis); axisFactor_ = factor; axisDecimals_ = uint8_t(decimals);
        lv_obj_invalidate(plot_);
    }
    grid(bottom, top, step);
    // Rows from the plot's top.
    const int height = height_;
    const auto rowOf = [&](double value) {
        const double normalized = scale > 0 && std::isfinite(scale) ? (value - bottom) / scale : .5;
        return uint8_t(std::lround((1 - std::clamp(normalized, 0.0, 1.0)) * (height - 1)));
    };
    const auto row = [&](double si) { return rowOf(shown(si)); };
    const uint8_t maximumRow = any ? rowOf(highest) : NoRow, minimumRow = any ? rowOf(lowest) : NoRow;
    if (maximumRow != maximumRow_ || minimumRow != minimumRow_) { maximumRow_ = maximumRow; minimumRow_ = minimumRow; lv_obj_invalidate(plot_); }
    // The HOLD marks in the window: drawPlot draws them and breaks the curve at each.
    int16_t marks[dmm::History::MaxMarks];
    unsigned markCount = 0;
    for (unsigned i = 0; history && i < dmm::History::MaxMarks; ++i) {
        unsigned c;
        if (history->markColumn(i, nowUs, c)) marks[markCount++] = int16_t(c);
    }
    std::sort(marks, marks + markCount);
    holdMarks(marks, markCount);
    bool changed = false;
    for (unsigned c = 0; c < dmm::History::Columns; ++c) {
        uint8_t low = NoRow, high = NoRow;
        if (any && history->column(c, nowUs, column)) {
            if (column.empty()) low = BreakRow;
            else {
                low = row(column.minimum) | (column.overload ? BreakFlag : 0);
                high = row(column.maximum);
            }
        }
        if (rows_[2 * c] != low || rows_[2 * c + 1] != high) { rows_[2 * c] = low; rows_[2 * c + 1] = high; changed = true; }
    }
    if (changed) lv_obj_invalidate(plot_);
    if (texts_->empty == any) { texts_->empty = !any; lv_obj_invalidate(plot_); }
    if (!any) { this->text(texts_->maximum, sizeof texts_->maximum, ""); this->text(texts_->minimum, sizeof texts_->minimum, ""); return; }
    static constexpr const char *units[] = {"", "V", "A", "Ohm", "F", "Hz"};
    const char *unit = unsigned(quantity) < std::size(units) ? MeterText::unit(units[unsigned(quantity)]) : "";
    // A value as shown, its unit (with its prefix) a space after the number: "10.4 mV", "20.5 °C".
    const auto format = [&](double value, char *output, size_t capacity) {
        if (!temperature) {
            char text[32];
            if (!plot::Format::quantity(value, unit, text, sizeof text, 5)) { output[0] = 0; return; }
            size_t cut = std::strlen(text) - std::min(std::strlen(text), std::strlen(unit));
            if (cut && std::strchr("pnumkMG", text[cut - 1])) --cut; // The SI prefix goes with the unit.
            if (cut && text[cut]) std::snprintf(output, capacity, "%.*s %s", int(cut), text, text + cut);
            else std::snprintf(output, capacity, "%s", text);
            return;
        }
        // Fixed decimals, as the reading (Decimal::number turns 275.12 into 2.7512e+2 at 5 digits).
        char digits[24]{};
        if (!Decimal::fixed(value, 1, digits, sizeof digits)) Decimal::number(value, digits, sizeof digits, 5);
        std::snprintf(output, capacity, "%s %s", digits, MeterText::unit(temperatureUnit));
    };
    char value[32];
    format(highest, value, sizeof value);
    i18n::format<TextId::TrendMaximum>(text, sizeof text, value);
    this->text(texts_->maximum, sizeof texts_->maximum, text);
    format(lowest, value, sizeof value);
    i18n::format<TextId::TrendMinimum>(text, sizeof text, value);
    this->text(texts_->minimum, sizeof texts_->minimum, text);
}
} // namespace openosc::ui
