#include "openosc/ui/scope/painter.hpp"
#include "openosc/ui/scope/tag_digits.hpp"
#include <algorithm>

namespace openosc::plot {
// The zero tags sit in the left margin. The trigger's markers are drawn inside the plot, over the
// grid: the level's at the right edge on its dotted line, the position's at the top edge, pointing
// down at its column. A level or position outside the plot shows as an arrow that way at the edge.
// In a side panel (shift_: the plot's first shown column) they stand at the shown part's edges.
void Painter::mark(int x, int y, int direction, int depth, uint32_t color) {
    // direction: 0 up, 1 down, 2 left, 3 right. The tip is one pixel; each row behind it grows by
    // two thirds of a pixel on each side (6 deep: 7 across at its base).
    for (int i = 0; i < depth; ++i) {
        const int half = i * 2 / 3;
        if (direction < 2) {
            const int row = area_.y1 + (direction ? y - i : y + i);
            fill({area_.x1 + x - half, row, area_.x1 + x + half, row}, color);
        } else {
            const int column = area_.x1 + (direction == 3 ? x - i : x + i);
            fill({column, area_.y1 + y - half, column, area_.y1 + y + half}, color);
        }
    }
}
void Painter::markers() {
    const auto &o = model_.options();
    const int columns = model_.viewport().width - 1, h = model_.viewport().height - 1;
    const int x0 = shift_, w = shift_ + lv_area_get_width(&shown_) - 1; // The shown part's first and last columns.
    if (w - x0 < 20 || h < 20)
        return;
    if (o.mode == Mode::XY) {
        text("XY", w - 20, 3, palette_.readout, 20);
        return;
    }
    const auto &traces = model_.storage().traces;
    const int offsets[] = {model_.positionOffset(0), model_.positionOffset(1)};
    constexpr auto math = MathView::TraceIndex;
    for (unsigned c = 0; c < 2; ++c)
        if (traces[c].enabled) {
            const auto color = palette_.channel(c);
            const int slot = int(palette_.view.slot(c)); // Each mark's row or column: its on-screen slot's.
            if (traces[c].adcClipped)
                text(slot ? "2 CLIP" : "1 CLIP", w - 52, 14 + slot * 14, color, 44);
            bool top = traces[c].clippedTop, bottom = traces[c].clippedBottom;
            if (offsets[c]) {
                top = bottom = false;
                for (unsigned x = 0; x <= unsigned(columns) && !(top && bottom); ++x) {
                    const auto &column = traces[c].columns[x];
                    if (column.first == Missing) continue;
                    top |= std::min(column.a, column.b) + offsets[c] < 0;
                    bottom |= std::max(column.a, column.b) + offsets[c] > h;
                }
            }
            if (top)
                text("^", w - 20 - slot * 12, 0, color, 12);
            if (bottom)
                text("v", w - 20 - slot * 12, h - 13, color, 12);
        }
    if (o.showZero) {
        const int zero[2] = {traces[0].zero + offsets[0], traces[1].zero + offsets[1]};
        const bool shown[2] = {traces[0].enabled, traces[1].enabled};
        int centre[2];
        ZeroTags::place(zero, shown, h + 1, centre);
        for (unsigned c = 0; c < 2; ++c)
            if (shown[c]) zeroTag(c, zero[c], centre[c], h);
        if (o.showsMath() && traces[math].enabled)
            zeroTag(math, traces[math].zero, ZeroTags::mathCentre(traces[math].zero, h + 1, shown, centre), h);
    }
    if (o.showsMath() && traces[math].enabled) {
        if (traces[math].clippedTop) text("^", w - 44, 0, palette_.math, 12);
        if (traces[math].clippedBottom) text("v", w - 44, h - 13, palette_.math, 12);
    }
    const unsigned source = unsigned(model_.triggerChannel());
    if (model_.metadata().rolling || !o.showTrigger || !model_.metadata().channels[source].enabled || !o.channels[source].visible)
        return;
    const auto color = palette_.triggerColor(source); // The Trigger role, else the source channel's colour.
    // A press against a limit: the marker larger for a beat, still at the plot's edge.
    constexpr int Depth = PlotFrame::MarkDepth, Half = PlotFrame::MarkHalf;
    const int depth = trigger_.pulse ? Depth + 4 : Depth;
    const int x = model_.triggerX();
    const bool placed = model_.triggerPlaced(), right = placed && x > w;
    // Trigger level: at the right edge, its dotted line across the plot. Above or below the plot:
    // an arrow that way in the corner (under the position's own arrow when both are out that way).
    const int y = model_.triggerY();
    if (y < 0) mark(w - Half, right ? 2 * Half + 2 : 0, 0, depth, color);
    else if (y > h) mark(w - Half, h, 1, depth, color);
    else {
        lv_draw_line_dsc_t dots;
        lv_draw_line_dsc_init(&dots);
        dots.color = lv_color_hex(color);
        dots.width = 1; dots.raw_end = true;
        dots.dash_width = 2; dots.dash_gap = 3;
        dots.p1 = {lv_value_precise_t(area_.x1 + x0), lv_value_precise_t(area_.y1 + y)};
        dots.p2 = {lv_value_precise_t(area_.x1 + w - depth), lv_value_precise_t(area_.y1 + y)};
        lv_draw_line(layer_, &dots);
        ++model_.statistics().drawBatches;
        mark(w, y, 3, depth, color);
    }
    if (trigger_.limit) limitBadge(std::clamp(y, 0, h), trigger_.limit, h, color);
    // Trigger position: at the top edge, pointing down at its column. An untriggered record (Auto's
    // newest points, an edge Noise reject refused) marks its configured pretrigger point (#65).
    if (!placed) return;
    if (x < x0) mark(x0, Half, 2, Depth, color);
    else if (right) mark(w, Half, 3, Depth, color);
    else mark(x, Depth - 1, 1, Depth, color);
}
// A warning triangle with "!" at the right edge, on the side of the marker away from its limit
// (below an upper one, above a lower one), the other side where the plot has no room. Its ink is the
// TagText role on the trigger colour, as on the zero tags.
void Painter::limitBadge(int y, int limit, int h, uint32_t color) {
    constexpr int Height = 10, Gap = 8; // Gap: clear of the marker, also while it pulses.
    const int outer = shift_ + lv_area_get_width(&shown_) - 1, right = outer - 6, middle = (right + outer) / 2;
    const int below = y + Gap, above = y - Gap - Height + 1;
    const int top = limit > 0 ? (below + Height - 1 <= h ? below : above) : (above >= 0 ? above : below);
    const int base = top + Height - 1;
    triangle({int16_t(middle), int16_t(top)}, {int16_t(outer + 1), int16_t(base + 1)}, {int16_t(right), int16_t(base + 1)}, color);
    const auto ink = palette_.tagInk(color);
    const int x = area_.x1 + middle, y0 = area_.y1 + top;
    fill({x, y0 + 3, x, y0 + 6}, ink); // The stroke and the dot of "!".
    fill({x, y0 + 8, x, y0 + 8}, ink);
}
// The channel's zero: a box with its digit in the left margin at `centre`, one free column before
// the plot; a tag moved away from its zero (two zeros close together) marks the zero itself in
// that column. A zero above or below the plot: an arrow that way.
void Painter::zeroTag(unsigned c, int zero, int centre, int h) {
    const bool math = c == MathView::TraceIndex;
    const auto color = math ? palette_.math : palette_.channel(c);
    const unsigned digit = palette_.view.slot(c); // The on-screen number, as its colour.
    const int left = shift_ - PlotFrame::Left, half = PlotFrame::TagHeight / 2, tip = left + PlotFrame::TagWidth;
    fill({area_.x1 + left, area_.y1 + centre - half, area_.x1 + tip - 1, area_.y1 + centre + half}, color);
    // The digit: TagDigits' raster, centred (two tag pixels on each side), one fill per run.
    static constexpr uint8_t plus[] = {0b1010000, 0b1110010, 0b1110111, 0b1010010, 0b1010000};
    static constexpr uint8_t minus[] = {0b1010000, 0b1110000, 0b1110111, 0b1010000, 0b1010000};
    const auto &glyph = model_.options().math == Math::Add ? plus : minus;
    const int width = math ? 7 : TagDigits::Width, height = math ? 5 : TagDigits::Height;
    const int x0 = left + (PlotFrame::TagWidth - width) / 2, y0 = centre - height / 2;
    const uint32_t ink = palette_.tagInk(color);
    const auto pixel = [&](int x, int y) { return math ? ((glyph[y] >> (6 - x)) & 1U) != 0 : TagDigits::ink(digit, x, y); };
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width;) {
            if (!pixel(x, y)) { ++x; continue; }
            const int start = x;
            while (x < width && pixel(x, y)) ++x;
            fill({area_.x1 + x0 + start, area_.y1 + y0 + y, area_.x1 + x0 + x - 1, area_.y1 + y0 + y}, ink);
        }
    const int middle = (left + tip - 1) / 2, arrow = PlotFrame::ArrowHeight;
    if (zero < 0)
        triangle({int16_t(left), int16_t(centre - half - 1)}, {int16_t(tip - 1), int16_t(centre - half - 1)},
                 {int16_t(middle), int16_t(centre - half - arrow)}, color);
    else if (zero > h)
        triangle({int16_t(left), int16_t(centre + half + 1)}, {int16_t(tip - 1), int16_t(centre + half + 1)},
                 {int16_t(middle), int16_t(centre + half + arrow)}, color);
    else if (zero < centre - half || zero > centre + half)
        fill({area_.x1 + tip, area_.y1 + zero - 1, area_.x1 + shift_ - 1, area_.y1 + zero + 1}, color);
}
} // namespace openosc::plot
