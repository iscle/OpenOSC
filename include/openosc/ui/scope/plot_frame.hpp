#pragma once

namespace openosc::plot {
// The waveform object is the plot plus a left margin for the CH1/CH2 zero tags. The trigger's
// level and position markers are drawn inside the plot, over the grid, at its right and top edges
// (no row or column of their own). The model projects onto the plot only (its Viewport is the
// plot's size); the screen places the object, so the stock layouts keep a 300-column plot.
struct PlotFrame {
    static constexpr int Left = 10, Right = 0, Top = 0, Bottom = 0;
    static constexpr int PlotX = 10, PlotWidth = 300; // The stock plot columns on the 320-pixel panel.
    // The trigger markers inside the plot: the level's at the right edge, the position's at the top.
    static constexpr int MarkDepth = 6, MarkHalf = 3;
    static constexpr int ObjectX = PlotX - Left, ObjectWidth = Left + PlotWidth + Right;
    static constexpr int objectY(int plotY) { return plotY - Top; }
    // Never negative: a custom object smaller than its margins has an empty plot.
    static constexpr int plotWidth(int objectWidth) { return objectWidth > Left + Right ? objectWidth - Left - Right : 0; }
    static constexpr int plotHeight(int objectHeight) {
        const int inset = Top + Bottom;
        return objectHeight > inset ? objectHeight - inset : 0;
    }
    static constexpr int HorizontalDivisions = 10, DefaultVerticalDivisions = 8, SquareVerticalDivisions = 5;
    static constexpr int verticalDivisions(bool square) { return square ? SquareVerticalDivisions : DefaultVerticalDivisions; }
    struct Area { int x, y, width, height; }; // Relative to the space inside the marker margins.
    static constexpr Area fit(int width, int height, bool square) {
        if (!square || width <= 1 || height <= 1) return {0, 0, width, height};
        const int horizontal = (width - 1) / HorizontalDivisions;
        const int vertical = (height - 1) / SquareVerticalDivisions;
        const int pitch = horizontal < vertical ? horizontal : vertical;
        // Include both endpoint pixels of the division span and centre it in the available space.
        if (!pitch) return {0, 0, 0, 0};
        const int w = pitch * HorizontalDivisions + 1, h = pitch * SquareVerticalDivisions + 1;
        return {(width - w) / 2, (height - h) / 2, w, h};
    }
    // A zero tag: a box with the channel digit, Tag pixels high, and a tip to the plot edge.
    static constexpr int TagWidth = 9, TagHeight = 11, TagGap = 1, TipWidth = Left - TagWidth;
    static constexpr int ArrowHeight = 4; // A zero above/below the plot: an arrow beyond its tag.
};
static_assert(PlotFrame::ObjectX >= 0 && PlotFrame::ObjectX + PlotFrame::ObjectWidth <= 320, "Stock object fits the panel");
static_assert(PlotFrame::TipWidth >= 1, "A free column between a zero tag and the plot");

// Vertical places of the two zero tags in the left margin (plot coordinates). Each tag is centred
// on its channel's zero clamped to the plot; a zero above or below the plot puts its tag at that
// end, leaving room for its arrow; two tags closer than a tag apart move away from each other
// around their middle and stay inside the margin's height; the tips still point at the exact zeros.
struct ZeroTags {
    static void place(const int (&zero)[2], const bool (&shown)[2], int plotHeight, int (&centre)[2]);
    static int mathCentre(int zero, int plotHeight, const bool (&shown)[2], const int (&centre)[2]);
};
} // namespace openosc::plot
