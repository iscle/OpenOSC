#pragma once
#include "openosc/ui/components/generator_preview.hpp"
#include "openosc/ui/components/frequency_digits.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include "openosc/ui/components/parameter_bar.hpp"
#include "openosc/ui/components/meter_summary.hpp"
#include "openosc/ui/components/scope_footer.hpp"
#include "openosc/ui/components/meter_trend.hpp"
#include "openosc/ui/components/analog_dial.hpp"
#include "openosc/ui/components/function_icon.hpp"
#include "openosc/ui/components/jack_diagram.hpp"
#include "openosc/ui/components/meter_cards.hpp"
#include "openosc/ui/components/status_bar_layout.hpp"
#include "openosc/ui/components/decode_table.hpp"
#include "openosc/ui/components/decode_strip.hpp"
#include "openosc/ui/screens/screen_layout.hpp"
#include "openosc/ui/components/scope_styles.hpp"
#include "openosc/ui/waveform.hpp"

namespace openosc::ui {
// A single retained LVGL tree is shared by the three screen presenters.
// Accent: the theme's highlight (the generator's "GEN": which instrument, not a state of health).
enum class StatusTone : uint8_t { Neutral, Good, Warning, Alert, Accent };
class ScreenHost {
public:
    // The coloured state pill, right of the battery: a localized state takes its shorter versions, then
    // the condensed face, to stay within StatusBarLayout::MaximumStatus.
    void status(TextRef text, StatusTone tone);
    // A menu's name in the pill while it is open ("SETTINGS", "KEYS"), in the theme's highlight. The
    // screen's own state, given meanwhile too, is kept and shown again by untitle() or by activate().
    void title(TextRef text);
    void untitle();
    bool titled() const { return titled_; }
    void statusX(int x);
    int statusRight() const { return statusRight_; } // First pixel column right of the pill.
    void clear() { if (root_) lv_obj_delete(root_); }
    // The screen in front and its state pill. A view rebuilt under a menu (a theme, a language)
    // takes them back with restore(): the pill keeps its place, colours and text until the screen
    // activates again (GitHub #336).
    struct Shell {
        bool active = false;
        StatusTone tone = StatusTone(255);
        TextId id = TextId::Count;
        char text[64] = "";
    };
    Shell shell() const;
    void build(lv_obj_t *parent, const Theme &theme);
    void restore(const Shell &shell); // After build() and the theme: activate() with the pill as it was.
    void activate(MeasurementMode mode);
    // The Scope's block order (ScreenLayout::scope): applied at once when the Scope shows, else on
    // its next activation; the same order changes nothing. Only y and heights move: the waveform,
    // its record and the footer are the same objects.
    void scopeArrangement(const ScopeArrangement &order);
    const ScopeArrangement &scopeArrangement() const { return scopeOrder_; }
    const BlockSpan &scopeSpan(ScopeBlock block) const { return scopeSpans_[unsigned(block)]; }
    // The generator's block order (ScreenLayout::generator), the same way: at once when it shows.
    void generatorArrangement(const GeneratorArrangement &order);
    const GeneratorArrangement &generatorArrangement() const { return generatorOrder_; }
    const BlockSpan &generatorSpan(GeneratorBlock block) const { return generatorSpans_[unsigned(block)]; }
    // The generator's output state at the right of its frequency block's title row, whatever the
    // block order: a pill filled in the generator's colour (`on`) or a muted one, in the text's
    // widest version that leaves the title its room; an empty text (the state is not known: no
    // snapshot yet, a frame on the wire, no acknowledge) shows none. Created with the first state.
    void generatorOutput(TextRef text, bool on);
    // The generator's one line under its digits (what the model can do and what it does): the
    // longest of `text`'s `count` versions (longest first) that fits, in the condensed face.
    void statement(const char *const *text, unsigned count);
    // The generator's digits (created with its first screen): the frequency being edited.
    FrequencyDigits &frequencyDigits() { return digits_; }
    lv_obj_t *outputPill() const { return outputPill_; } // Tests: its place, text and visibility.
    // The soft keys at `y` (x, width and height are ScreenLayout's, the same on every screen).
    // `hint`: the hint line's row stands right above them (ScreenLayout::HintBlock; hintY()).
    void buttons(int y, bool hint = false);
    int buttonsY() const { return buttonsY_; } // Where they stand now (a menu, the decoder and each order place them).
    // The hint line's row (Settings > Display > Tooltips > Usage tips): reserved above the soft keys of
    // every screen and menu while on; off, the screens take its rows back. Applied at once to the
    // Scope and the generator when they show (the DMM lays itself out: MeterScreen).
    void hintRow(bool reserved);
    bool hintRow() const { return hintRow_; }
    int hintY() const { return hintY_; } // Its top row as the keys stand now; -1: none (off, the decoder's own layout).
    // A Scope side panel (ui::SidePanel, ScreenLayout::PanelTop): the trace stays live in a plot
    // PanelPlot columns wide at the left (the centre columns of the whole plot, WaveformWidget::window),
    // `note` under it, the keys at the bottom; the readouts row and the decoder's objects are hidden.
    // Not an overlay: the capture, the projection and the readouts go on. activate() ends it.
    void sidePanel(const char *note);
    bool sidePanelShown() const { return panel_; }
    lv_obj_t *panelNote() const { return panelNote_; } // Tests.
    void overlay(bool parameters);
    // The theme in force: on the Scope its appearance's (scopeTheme), elsewhere the base one.
    const Theme &theme() const { return mode_ == MeasurementMode::Oscilloscope && scopeTheme_ ? *scopeTheme_ : *theme_; }
    // The Scope's own colours (ScopeStyles::effective of the base theme): repainted at once when the
    // Scope shows (no object rebuilt: the waveform's record, HOLD, zoom and the readouts stay).
    // `look`: the roles the theme has no field for (Trigger, TagText, Readout on the plot).
    void scopeTheme(const Theme *theme, const ScopeLook *look, bool apply = true); // apply false: only kept (a build: activate() follows).
    // Settings > Display > Swap CH1/CH2 for the Scope's plot and footer (plot::ChannelView): repainted
    // at once, a held record included; acquisition, options and readouts stay as they are.
    void channelView(const plot::ChannelView &view) { channelView_ = view; waveform_.channelView(view); scopeFooter_.view(view); }
    const plot::ChannelView &channelView() const { return channelView_; }
    StatusTone tone_ = StatusTone(255);
    TextId statusId_ = TextId::Count; // The pill's localized state (Count: a run-time text, kept by its label).
    Elements &elements() { return elements_; }
    ParameterBar &parameters() { return parameters_; }
    WaveformWidget &waveform() { return waveform_; }
    const WaveformWidget &waveform() const { return waveform_; }
    GeneratorPreview &preview() { return preview_; }
    MeterSummary &meterSummary() { return meterSummary_; }
    ScopeFooter &scopeFooter() { return scopeFooter_; }
    const ScopeFooter &scopeFooter() const { return scopeFooter_; }
    MeterTrend &meterTrend() { return meterTrend_; }
    FunctionIcon &functionIcon() { return functionIcon_; }
    MeterCards &meterCards() { return meterCards_; }
    JackDiagram &jacks() { return jacks_; } // The DMM's input jacks on its sign row (MeterScreen places it).
    AnalogDial &dial() { return dial_; }
    lv_obj_t *meterPanel() const { return meterPanel_; } // The DMM body's background, behind every element.
    void chromeBackground(uint32_t color);
    bool overlayActive() const { return overlay_; }
    MeasurementMode mode() const { return mode_; }
    // The protocol decoder's view on the Scope (plan §4.1, §4.2): Split and Decoder only take the
    // decoder's own layout for as long as they show (scopeOrder_ is never changed: it returns as it
    // was), Wave + annotations the user's order with the strip over the plot's bottom rows. Applied
    // at once when the Scope shows; the same state changes nothing.
    void decoder(bool shown, decoding::View view);
    bool decoderShown() const { return decoderShown_; }
    // Whether the trace is drawn: no menu over the Scope, and not Decoder only (plan §4.4).
    bool traceDrawn() const { return !overlay_ && (panel_ || !(decoderShown_ && decoderView_ == decoding::View::Table)); }
    DecodeTable &decodeTable() { return decodeTable_; }
    DecodeStrip &decodeStrip() { return decodeStrip_; }
    const DecodeTable &decodeTable() const { return decodeTable_; }
    const DecodeStrip &decodeStrip() const { return decodeStrip_; }

private:
    void fitStatus(lv_obj_t *pill, TextRef text);
    void placeStatus();
    void placeScope(); // The Scope's blocks at their spans for scopeOrder_.
    void placeGenerator(); // The generator's blocks at their spans for generatorOrder_.
    void placeOutput();    // The output pill on the title row, the title's box ending before it.
    void paintScope(); // The Scope's colours from theme(): waveform, footer, chrome.
    lv_obj_t *root_ = nullptr, *chrome_ = nullptr, *meterPanel_ = nullptr, *outputPill_ = nullptr, *panelNote_ = nullptr;
    bool hintRow_ = true, panel_ = false;
    int hintY_ = -1;
    bool outputOn_ = false;
    int16_t outputWidth_ = 0; // The pill's, as fitted.
    // The pill's last fit: the face it chose (null: none since activate or build), the face it fits
    // from and the language revision it was measured in.
    const lv_font_t *statusFace_ = nullptr, *statusNominal_ = nullptr;
    uint32_t statusRevision_ = 0;
    int statusX_ = StatusBarLayout::StatusX, statusWidth_ = 0, statusRight_ = 0;
    int buttonsY_ = ScreenLayout::MenuKeysY;
    bool overlay_ = false, decoderShown_ = false, scopeSquare_ = false, active_ = false; // active_: activate() since build().
    bool titled_ = false;
    Shell kept_; // The screen's state under a title.
    decoding::View decoderView_ = decoding::View::Table;
    MeasurementMode mode_ = MeasurementMode::Oscilloscope;
    ScopeArrangement scopeOrder_;
    BlockSpan scopeSpans_[ScopeArrangement::Size];
    GeneratorArrangement generatorOrder_;
    BlockSpan generatorSpans_[GeneratorArrangement::Size];
    const Theme *theme_ = nullptr, *scopeTheme_ = nullptr;
    const ScopeLook *scopeLook_ = nullptr;
    plot::ChannelView channelView_;
    Elements elements_;
    ParameterBar parameters_;
    WaveformWidget waveform_;
    GeneratorPreview preview_;
    FrequencyDigits digits_;
    MeterSummary meterSummary_;
    ScopeFooter scopeFooter_;
    MeterTrend meterTrend_;
    FunctionIcon functionIcon_;
    MeterCards meterCards_;
    JackDiagram jacks_;
    AnalogDial dial_;
    DecodeTable decodeTable_;
    DecodeStrip decodeStrip_;
};
} // namespace openosc::ui
