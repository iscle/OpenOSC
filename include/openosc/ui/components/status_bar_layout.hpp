#pragma once

namespace openosc::ui {
struct StatusColumn {
    int x, width;
    constexpr int right() const { return x + width; } // First column past it.
};
// The persistent status bar: BarHeight rows in the panel colour over a one-pixel rule, two free rows
// before the screen's body (Height in all). Everything on it is the condensed 11 px face on one
// line (TextY). Two flows:
//   from the left    the state pill, then what the screen in front says about itself, each part
//                    Gap after the last: on the Scope the trigger's edge glyph and level, the
//                    counter (the sample rate or FPS) and the record's depth with its map; on any
//                    other screen one info text (ApplicationView::statusInfo);
//   from the right   the battery at the panel's edge (its icon, or volts/percent ending at the same
//                    column), the USB icon's place, the run profile glyph when it shows, the
//                    generator's chip while its output is on.
// The right flow never gives way. A left part that would reach it is left out whole, the later
// parts first (the depth, then the counter, then the trigger); nothing is ever cut or overlapped.
struct StatusBarLayout {
    using Column = StatusColumn;
    static constexpr int Width = 320, Height = 20, BarHeight = 18, Gap = 7, TextY = 3, Line = 13;
    static constexpr int PillPadding = 4; // Each side of the state text.
    static constexpr int PillRadius = 2;  // The RUN/HOLD pill's corners; the soft-key cards take the same.
    static constexpr int StatusX = 3, PillY = 2, PillHeight = 14, PillGap = 6; // The pill; the flow starts PillGap past it.
    static constexpr int RightMargin = 4;
    static constexpr Column BatteryIcon{Width - RightMargin - 18, 18}, BatteryText{Width - RightMargin - 32, 32};
    static constexpr Column battery(bool text) { return text ? BatteryText : BatteryIcon; }
    // The USB icon's place is kept whether or not a host is connected: nothing moves when it plugs in.
    static constexpr int IconWidth = 10, IconY = 3, UsbGap = 4, RightGap = 5;
    static constexpr Column usb(bool textBattery) { return {battery(textBattery).x - UsbGap - IconWidth, IconWidth}; }
    static constexpr int right(bool textBattery) { return usb(textBattery).x - RightGap; } // First column the left flow may not reach.
    // The run profile glyph (Settings > Display > Clock indicator, ProfileGlyph 5 x 7, GitHub #47),
    // ending at right(): the generator's chip then ends ClockGap before it.
    static constexpr int ClockWidth = 5, ClockHeight = 7, ClockGap = 4, ClockY = 6;
    // The generator's chip: an outline in its colour around its icon and "GEN 1k".
    static constexpr int ChipY = 3, ChipHeight = 12, ChipIconX = 3, ChipTextX = 15, ChipPadding = 4, ChipGap = 5;
    // The trigger: the edge glyph, then its level. The record's map after its caption.
    static constexpr int EdgeWidth = 9, EdgeY = 5, EdgeGap = 2;
    static constexpr int MapWidth = 34, MapHeight = 7, MapY = 6, MapGap = 4;
    // The pill is clipped here rather than run into the right flow.
    static constexpr int MaximumStatus = 190;
};
static_assert(StatusBarLayout::BatteryIcon.right() == StatusBarLayout::BatteryText.right(), "Battery at the right edge in every mode");
static_assert(StatusBarLayout::StatusX + StatusBarLayout::MaximumStatus <= StatusBarLayout::right(true) - 52 - StatusBarLayout::ChipGap,
              "The widest pill ends before the generator's chip");
static_assert(StatusBarLayout::MaximumStatus >= 154, "\"CAPTURE CONFIG ERROR\" must stay readable");
} // namespace openosc::ui
