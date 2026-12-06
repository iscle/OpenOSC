#pragma once
#include "openosc/measurement/dmm/function.hpp"
#include "openosc/measurement/dmm/temperature_axis.hpp"
#include "openosc/ui/screens/instrument_screen.hpp"
#include "openosc/ui/screens/meter_context.hpp"
#include "openosc/ui/components/jack_diagram.hpp"
#include "openosc/ui/components/key_hints.hpp"
#include "openosc/ui/components/meter_style.hpp"
#include "openosc/ui/screens/screen_layout.hpp"

namespace openosc::ui {
// The DMM screen: places the function sign, the reading or the analog dial, the summary/trend and
// applies the DMM palette and reading face. The components draw; this only arranges and feeds them.
class MeterScreen final : public InstrumentScreen {
public:
    static constexpr unsigned AnalogDisplay = 3; // MeterPreferences::display.
    static constexpr int UnitGap = 8; // Between the digits and their unit (digital and analog).
    // The theme's default DMM body began at y 55 under its top cards: its sign row's y there is the
    // origin its element positions are taken relative to inside the reading block.
    static constexpr int ThemeBodyTop = 55;
    static constexpr int AnalogStatsLift = 4; // MIN/MAX/AVG this far above their block's row (analog).
    static constexpr int ReadingDrop = 6; // Every digital display: the digits this far below their block's centre.
    static constexpr int MetaClear = 8; // At least between the jacks' line and the meta group.
    // The same space each side of the sign row: the sign's own ink to the jacks, the meta group to the
    // unit's text above the digits.
    static constexpr int SideGap = 12;
    static constexpr int SecondaryGap = 11; // The AC frequency's line this far under the digits' baseline.
    // Digital without statistics or without the bar: the free rows split into equal gaps (above the
    // reading, between it and the measurements, below them), each at least MinGap for the larger digits.
    static constexpr int MinGap = 6;
    static constexpr int TagGap = 5; // Between "RMS" (or "VFC") and the jacks' drawing.
    // Analog: the jacks' line (VFC, RMS, the drawing) may start here, right of the sign and HOLD.
    static constexpr int AnalogJacksLeft = 128;
    using InstrumentScreen::InstrumentScreen;
    void activate(const ApplicationState &state) override;
    void update(const dmm::Result &result, bool held, DataStatus status, const MeterContext &context);
    // The state pill. held: the reading shown is frozen (a HOLD or a hold mode's snapshot); `mode`: the
    // hold mode's word in place of "HOLD" (or, armed over live readings, before the state: "WAIT").
    void status(const dmm::Result &result, bool held, DataStatus status, bool relative = false, const char *mode = nullptr);
    // The bar and the needle, every ~8 ms: `now` is the monotonic time the needle moves by.
    void fastBar(const dmm::Result &result, DataStatus status, const dmm::RelativeReading *relative, uint32_t now);
    // The block orders of the digital faces and of the analog dial (ScreenLayout): placed at once
    // when `shown` (the DMM is the screen and no menu covers it), else on its next activation; the
    // same orders change nothing; no element is rebuilt.
    void arrangement(const DigitalArrangement &digital, const AnalogArrangement &analog, bool shown);
    const DigitalArrangement &digitalArrangement() const { return digital_; }
    const AnalogArrangement &analogArrangement() const { return analogOrder_; }
    const BlockSpan &digitalSpan(DigitalBlock block) const { return digitalSpans_[unsigned(block)]; }
    const BlockSpan &analogSpan(AnalogBlock block) const { return analogSpans_[unsigned(block)]; }

    // What the keys beside F1-F4 do on the DMM now (ApplicationView::keyHints): Up/Down the trend's
    // window, or the range while it is manual; Left/Right the display; REL; AUTO/RANGE (a press
    // steps the range, held on a manual range it returns to automatic), only where the function
    // has ranges. hintContext(): the display and whether the range is manual; the hints are shown
    // again when it changes (not for every function: the keys do the same in most). hintsReady():
    // a function is known (before that the range keys could not be named).
    KeyHints keyHints() const;
    bool hintsReady() const { return !waiting_ && jackFunction_ != dmm::Function::Unknown; }
    uint8_t hintContext() const { return uint8_t(display_ | (ranged_ && manual_ ? 0x10U : 0U)); }
    // The jacks' drawing shows (false: the text "COM+V" stands in, where the drawing has no room).
    bool jacksDrawn() const { return host_.jacks().visible(); }
    const MeterLook &look() const { return look_; } // What is applied (tests).
    unsigned paletteScheme() const { return palette_; }
    const lv_area_t &readingBox() const { return readingBox_; } // The reading row's box (tests).
    // The status bar's line after the pill: the readings a second (0: not known yet), and the
    // session log's state while one records (MeterContext::log).
    unsigned rate() const { return rate_; }
    bool recording() const { return recording_; }
    const MeterLog &log() const { return log_; }
    // The trend's page: its block's x and width, the compact reading (its digits' and unit's face).
    static constexpr int TrendX = 8, TrendWidth = 304, TrendReadingGap = 2, TrendReadingY = -1, TrendUnitGap = 4;
    static constexpr int TrendDigits = 32, TrendUnitFont = 14;
    static constexpr unsigned Displays = 4; // Primary, Statistics, Trend, Analog: "view 3 of 4".
    static constexpr uint64_t RateWindowUs = 1000000;

private:
    void feed(const dmm::Result &result, DataStatus status, const dmm::RelativeReading *relative); // Bar or dial target.
    void reading(const char *text, DataStatus state);
    // The DMM's look (palette, face, overrides): resolved and applied only when it changes.
    void style(unsigned face, unsigned palette, const MeterAppearance &appearance);
    void layout(bool analog);
    // The DC/AC letters' baseline (screen y) on the digital sign row.
    int signBaseline() const;
    void centre(); // Digital: the digits (and the AC frequency) centred under the sign row.
    void meta(); // Digital: the meta group left of the unit above the digits (or at the edge), the jacks clear of it.
    void analogJacks(); // Analog: VFC, RMS and the jacks at the top right.
    // "VFC", "RMS" (what the sign does not say) joined by `separator`, and with `terminals` the jacks as text.
    void tags(char *text, size_t size, const char *separator, bool terminals) const;
    JackDiagram::Colors jackColors() const;
    // The function the jacks are shown for; Unknown (and before the first reading): none, the drawing hidden.
    dmm::Function jackFunction_ = dmm::Function::Unknown;
    bool waiting_ = true, rms_ = false, vfc_ = false; // waiting_: the line says "Waiting for DMM".
    bool ranged_ = false, manual_ = false;            // Of the function and reading shown (keyHints).
    unsigned display_ = 0;
    int jacksY_ = 0; // Analog: the jacks' line's top (screen y).
    unsigned face_ = 0, palette_ = 0;
    MeterAppearance appearance_;
    MeterLook look_;
    bool analog_ = false, held_ = false, styled_ = false;
    bool statistics_ = true; // The measurements block has its statistics' rows (or the trend).
    bool recording_ = false;
    MeterLog log_;
    void rate(const dmm::Result &result, bool held, DataStatus status);
    uint64_t rateFromUs_ = 0;
    uint32_t rateFrom_ = 0;
    uint8_t rate_ = 0;
    char spanHint_[40] = "", viewHint_[40] = ""; // The trend's hints (keyHints): "window 1 min", "view 3 of 4".
    bool bar_ = true, largeReading_ = true, trend_ = false;
    dmm::TemperatureAxis temperatureAxis_;
    DataStatus shownState_ = DataStatus::NoData; // Of the reading shown (its row is placed again on a layout).
    lv_area_t readingBox_{}; // The reading row's box (MeterReading::showRow): the theme's, in its block.
    int detailsWidth_ = 0, detailsX_ = 0; // The jacks' line as meta() left it.
    int readingBottom_ = 0, readingY_ = 0, unitY_ = 0, readingBaseline_ = 0; // centre(): the block's end, showRow's places.
    bool unitMoves_ = false; // The unit beside the digits (or none), not in the sign row.
    int signY_ = 0, holdY_ = 0; // holdY_: analog, HOLD's label's top (screen y). // Digital: the sign row's top (screen y): the sign, the jacks, the meta group, the large unit.
    int digits_ = ScreenLayout::Digits; // Digital: the size the reading block holds (ScreenLayout::digitsFor).
    DigitalArrangement digital_;
    AnalogArrangement analogOrder_;
    BlockSpan digitalSpans_[DigitalArrangement::Size], analogSpans_[AnalogArrangement::Size];
};
} // namespace openosc::ui
