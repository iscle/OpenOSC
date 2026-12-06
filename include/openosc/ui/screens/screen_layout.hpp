#pragma once
#include "openosc/settings/screen_arrangement.hpp"
#include "openosc/ui/components/scope_footer_layout.hpp"
#include "openosc/ui/components/status_bar_layout.hpp"
#include "openosc/ui/scope/plot_frame.hpp"

namespace openosc::ui {
// Where each block of a screen stands: the blocks of an order (screen_arrangement.hpp) stacked top
// to bottom under the status bar, every block at its own fixed height (nothing is scaled to make
// room). The rows left over become small equal gaps between the blocks, so the first block starts
// right under the status bar and the last one ends at the bottom edge; an absent block (hidden:
// Statistics Off) takes no rows and leaves no hole. Pure geometry, no LVGL objects.
struct BlockSpan {
    int y = 0, height = 0;
    bool shown = false;
    constexpr int bottom() const { return y + height - 1; }
};
// The rows of the protocol decoder's table (docs/SCOPE_PROTOCOL_DECODERS_PLAN.md §4.2, §4.3), from
// its top, each one openosc_mono_12 line (13 px): the info row (state, warnings, rec/s, age,
// coverage) when the table has one, the header, then `events` event rows (or Detail lines).
struct DecoderTableRows {
    static constexpr int Row = 13, Strip = 26; // Strip: the record's overview and the free rows around it.
    bool strip = false; // The overview of the record over the header (Decoder only: no trace is drawn there).
    unsigned events = 0;
    constexpr int header() const { return strip ? Strip : 0; }                   // Its offset.
    constexpr int event(unsigned row) const { return header() + Row * int(row + 1); } // Row `row`'s offset.
    constexpr int height() const { return event(events); }
    constexpr bool operator==(const DecoderTableRows &o) const { return strip == o.strip && events == o.events; }
    constexpr bool operator!=(const DecoderTableRows &o) const { return !(*this == o); }
};
class ScreenLayout {
public:
    static constexpr int Top = StatusBarLayout::Height, Bottom = 240, Body = Bottom - Top; // y 20..239.
    // The soft keys: the same bar wherever Buttons stands, four equal 78 px zones 2 px apart.
    static constexpr int ButtonsX = 1, ButtonsWidth = 318, ButtonsHeight = 32, ButtonGap = 2;
    static constexpr int ButtonWidth = (ButtonsWidth - 3 * ButtonGap) / 4;
    // The hint line (KeyHintBar): a row of its own right above the soft keys, part of their block in
    // every screen order, so nothing is ever drawn under it. Reserved while Settings > Display >
    // Tooltips > Usage tips is on (`hints` below); off, the block is the keys alone and the content
    // above takes the rows back.
    static constexpr int HintHeight = 13, HintGap = 2, HintBlock = HintHeight + HintGap;
    static constexpr int keys(bool hints) { return ButtonsHeight + (hints ? HintBlock : 0); }
    // A menu or panel over a screen: the keys' bar at the bottom, right over the physical keys, in
    // every screen order; the menu between the status bar and it (y 22..203), or the hint line
    // where the menu has one (y 22..190).
    static constexpr int MenuKeysY = Bottom - ButtonsHeight, MenuTop = Top + 2, MenuGap = 4;
    static constexpr int MenuHeight = MenuKeysY - MenuGap - MenuTop;
    static constexpr int HintY = MenuKeysY - HintBlock; // Where it stands over the bottom keys: y 193..205.
    static constexpr int menuHeight(bool hints) { return (hints ? HintY - 2 : MenuKeysY - MenuGap) - MenuTop; }
    // Scope: the readouts row (ScopeFooter: its chips, one free row under them) and the waveform
    // block: the plot (150 rows beside the hint line, 165 without) and PlotGap free rows under it.
    // The position markers are drawn inside the plot (PlotFrame has no top or right margin).
    static constexpr int Readouts = ScopeFooterLayout::Height, PlotGap = 5;
    static constexpr int waveform(bool hints) { return Body - Readouts - keys(hints); }
    static constexpr int PlotHeight = Body - Readouts - ButtonsHeight - HintBlock - PlotGap; // Beside the hint line.
    // A Scope side panel (ui::SidePanel): the panel at the right, the trace live at its left in a
    // plot PanelPlot columns wide (the centre of the whole plot's columns), a note under it.
    static constexpr int PanelTop = Top + 1, PanelPlot = 150, PanelNoteY = PanelTop + PlotHeight + 2;
    // The DMM's blocks. Digital: the reading block is the function sign row (sign, jacks, unit
    // badge, the meta group) over the 64 px digits; the measurements block is MIN/MAX/AVG and the bar
    // (without the statistics only the bar). Analog: the dial block is the sign
    // and meta row over the 92 px dial; measurements is MIN/MAX/AVG on one row; reading is the 64 px
    // digits with their unit.
    static constexpr int SignRow = 27, Digits = 64, DigitalReading = SignRow + Digits;
    // The digital reading block also holds SecondaryRow rows under the digits: the AC frequency's (or
    // the charge's) line, never over the measurements block (a trend's plot), in any order.
    static constexpr int SecondaryRow = 10;
    static constexpr int DigitalMeasurements = 79, DigitalMeterNoStatistics = 50, DigitalMeterMetaOnly = 24;
    // Primary without bar graph and statistics: the reading takes the freed rows, in up to 80 px digits.
    static constexpr int LargeDigits = 80, DigitalReadingLarge = SignRow + LargeDigits;
    static constexpr int MetaRow = 14, DialOffset = 9, DialHeight = 92, AnalogDial = DialOffset + DialHeight;
    static constexpr int AnalogMeasurements = 14, AnalogReading = 62;
    // The generator: the frequency block is its title row (the output pill at its right end), the
    // digits being edited with their unit, and one line of what the model can do and does (offsets
    // from the block's top). The preview block takes every other row over the keys: the boxed curve
    // with the value list beside it and the level note under them, from its top (GeneratorPreview).
    static constexpr int GeneratorX = 8, GeneratorWidth = 304;
    static constexpr int GeneratorTitle = 3, GeneratorTitleHeight = 14, GeneratorDigits = 20, GeneratorApplied = 64, GeneratorAppliedHeight = 13;
    static constexpr int GeneratorFrequency = 78, GeneratorPreviewMinimum = 61;
    static constexpr int generatorPreview(bool hints) { return Body - GeneratorFrequency - keys(hints); }
    // The protocol decoder's own Scope layout (plan §4.2), not an order: the work area from the
    // status bar (which says the protocol, the frames and the errors) down, the keys at MenuKeysY
    // under the hint line. Decoder only: the record's overview, the header and 10 rows (11 with no
    // hint line). Split: the waveform's marker margin and a 92-row plot over the header and 4 rows
    // (5 with no hint line). Wave + annotations keeps the user's order: its strip covers the plot's
    // bottom rows.
    static constexpr int DecoderRow = DecoderTableRows::Row;
    static constexpr int SplitPlot = 92, SplitWaveform = SplitPlot + 8, AnnotationStrip = 12; // The plot and the free rows under it.
    static constexpr DecoderTableRows decoderOnlyTable(bool hints) { return {true, hints ? 10u : 11u}; }
    static constexpr DecoderTableRows splitTable(bool hints) { return {false, hints ? 4u : 5u}; }
    template<class Block>
    static void stack(const BlockOrder<Block> &order, const int (&heights)[BlockOrder<Block>::Size],
                      BlockSpan (&spans)[BlockOrder<Block>::Size]) {
        constexpr unsigned N = BlockOrder<Block>::Size;
        unsigned shown = 0;
        int used = 0;
        for (unsigned i = 0; i < N; ++i) {
            spans[i] = {};
            if (heights[i] > 0) { ++shown; used += heights[i]; }
        }
        const int free = Body - used, gaps = shown > 1 ? int(shown) - 1 : 1;
        int y = Top, gap = 0;
        for (unsigned slot = 0; slot < N; ++slot) {
            const unsigned block = unsigned(order.at(slot));
            if (heights[block] <= 0) continue;
            y += gap > 0 ? free / gaps + (gap <= free % gaps ? 1 : 0) : 0;
            spans[block] = {y, heights[block], true};
            y += heights[block];
            ++gap;
        }
    }
    // Scope: [Measurements, Waveform, Buttons] spans by ScopeBlock; `readouts` false: no readouts row
    // (it takes no rows).
    // The Buttons block of every order: the hint line (when reserved) and the keys under it.
    static constexpr int buttonsY(const BlockSpan &block, bool hints) { return block.y + (hints ? HintBlock : 0); }
    static void scope(const ScopeArrangement &order, bool readouts, bool hints, BlockSpan (&spans)[ScopeArrangement::Size]) {
        const int heights[] = {readouts ? Readouts : 0, waveform(hints), keys(hints)};
        stack(order, heights, spans);
    }
    // The meta and statistics rows sit on the keys; the reading takes every spare line.
    static void digital(const DigitalArrangement &order, bool statistics, bool bar, bool hints, BlockSpan (&spans)[DigitalArrangement::Size]) {
        const int meter = statistics ? DigitalMeasurements : bar ? DigitalMeterNoStatistics : DigitalMeterMetaOnly;
        const int heights[] = {Body - meter - keys(hints), meter, keys(hints)};
        stack(order, heights, spans);
    }
    // The digit size a reading block of this height holds: 80, 72 or 64 px.
    static constexpr int digitsFor(int reading) { // `reading`: without SecondaryRow.
        return reading >= SignRow + LargeDigits ? LargeDigits : reading >= SignRow + 72 ? 72 : Digits;
    }
    static void generator(const GeneratorArrangement &order, bool hints, BlockSpan (&spans)[GeneratorArrangement::Size]) {
        const int heights[] = {GeneratorFrequency, generatorPreview(hints), keys(hints)};
        stack(order, heights, spans);
    }
    // Beside the hint line the dial gives up its free rows above it (analogDialOffset).
    static constexpr int analogDialOffset(bool hints) { return hints ? DialOffset - 4 : DialOffset; }
    static void analog(const AnalogArrangement &order, bool statistics, bool hints, BlockSpan (&spans)[AnalogArrangement::Size]) {
        const int heights[] = {analogDialOffset(hints) + DialHeight, statistics ? AnalogMeasurements : 0, AnalogReading, keys(hints)};
        stack(order, heights, spans);
    }
};
static_assert(ScreenLayout::ButtonWidth == 78, "four equal 78 px zones");
static_assert(ScreenLayout::PlotHeight == 150 && ScreenLayout::HintY == 193, "the Scope's plot y 38..187, the hint line y 193..205");
static_assert(ScreenLayout::Top + ScreenLayout::decoderOnlyTable(true).height() <= ScreenLayout::HintY && ScreenLayout::Top + ScreenLayout::decoderOnlyTable(false).height() <= ScreenLayout::MenuKeysY,
              "Decoder only: the overview, the header and its rows above the hint line or the keys");
static_assert(ScreenLayout::Top + ScreenLayout::SplitWaveform + ScreenLayout::splitTable(true).height() <= ScreenLayout::HintY &&
              ScreenLayout::Top + ScreenLayout::SplitWaveform + ScreenLayout::splitTable(false).height() <= ScreenLayout::MenuKeysY, "Split: the plot, the header and its rows above the hint line or the keys");
static_assert(ScreenLayout::MenuKeysY == 208 && ScreenLayout::MenuTop + ScreenLayout::MenuHeight <= 204, "A menu ends above its keys");
static_assert(ScreenLayout::Readouts + ScreenLayout::waveform(true) + ScreenLayout::keys(true) == ScreenLayout::Body, "the Scope fills the body");
static_assert(ScreenLayout::generatorPreview(true) >= ScreenLayout::GeneratorPreviewMinimum, "the generator's preview, list and note fit beside the hint line");
static_assert(ScreenLayout::analogDialOffset(true) + ScreenLayout::DialHeight + ScreenLayout::AnalogMeasurements + ScreenLayout::AnalogReading +
              ScreenLayout::keys(true) <= ScreenLayout::Body, "analog fits beside the hint line");
static_assert(ScreenLayout::DigitalReading + ScreenLayout::DigitalMeasurements + ScreenLayout::ButtonsHeight <= ScreenLayout::Body, "digital fits");
static_assert(ScreenLayout::DigitalReadingLarge + ScreenLayout::DigitalMeterMetaOnly + ScreenLayout::ButtonsHeight <= ScreenLayout::Body,
              "the large reading fits");
static_assert(ScreenLayout::AnalogDial + ScreenLayout::AnalogMeasurements + ScreenLayout::AnalogReading + ScreenLayout::ButtonsHeight <=
              ScreenLayout::Body, "analog fits");
} // namespace openosc::ui
