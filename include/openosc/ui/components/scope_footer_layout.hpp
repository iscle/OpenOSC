#pragma once
#include "openosc/ui/components/status_bar_layout.hpp"

namespace openosc::ui {
// The Scope's readouts row, right above the plot: two chips, each a thin frame in its channel's
// colour round a small colour square and two readouts in fixed cells: CH1 left and CH2 right, or
// both for the one channel on; the page dots stand in the gap between them. Texts are the
// condensed 11 px face (13-pixel line). The chip's bottom frame row is the Full basis rail
// (ScopeFooter: lit as the pass covers the record).
struct ScopeFooterLayout {
    using Column = StatusColumn;
    using Bar = StatusBarLayout;
    // The row: 18 px under the status bar; each chip 14 px high in it, one free row above it and
    // three under it (the plot starts right after the row).
    static constexpr int Height = 18;
    static constexpr int Line = 13, TextY = 2; // From the row's top: inside the chip's frame.
    static constexpr int Panels = 2, PerChannel = 2, Cells = Panels * PerChannel; // PerChannel: readouts per panel.
    static constexpr int PanelGap = 3, PanelY = 1, PanelHeight = 14, Border = 1;
    static constexpr int PanelX = 10, PanelWidth = 151; // From the plot's left edge: x 10..160 and 164..314.
    static constexpr Column panel(int channel) { return {PanelX + channel * (PanelWidth + PanelGap), PanelWidth}; }
    // The channel's colour square, then the text: a frame pixel, the square and its gaps before
    // it, three pixels after it.
    static constexpr int Square = 5, SquareX = Border + 4, SquareY = Border + 4;
    static constexpr int Inset = Border + 12, TextWidth = PanelWidth - Inset - 3; // 135
    static constexpr Column text(int channel) { return {panel(channel).x + Inset, TextWidth}; }
    // Two cells of the panel's text (67 px); a text keeps CellGap to the next one.
    static constexpr int CellWidth = TextWidth / PerChannel, CellGap = 2;
    static constexpr int RailY = PanelY + PanelHeight - Border; // The bottom frame row.
    static constexpr Column rail(int channel) { return {panel(channel).x + Border, PanelWidth - 2 * Border}; }
    static constexpr int PageDot = 2, PageDotStep = 4, MaximumPages = 4;
    static constexpr Column Pager{PanelX + PanelWidth + (PanelGap - PageDot) / 2, PageDot}; // In the gap.
};
namespace scope_footer_checks {
using F = ScopeFooterLayout;
static_assert(F::panel(1).right() <= StatusBarLayout::Width, "The chips stay on the screen");
static_assert(F::text(0).width - F::PerChannel * F::CellWidth < F::PerChannel, "The cells share a panel's text");
static_assert(F::Pager.x >= F::panel(0).right() && F::Pager.right() <= F::panel(1).x, "The page dots touch neither panel");
static_assert(F::TextY > F::PanelY && F::TextY + F::Line <= F::PanelY + F::PanelHeight, "Text rows inside the chip");
static_assert(F::MaximumPages * F::PageDotStep <= F::Height, "Every page has a dot in the row");
} // namespace scope_footer_checks
} // namespace openosc::ui
