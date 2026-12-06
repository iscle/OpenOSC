#include "openosc/ui/screens/screen_host.hpp"
#include "openosc/i18n/utf8.hpp"
#include "openosc/ui/components/meter_reading.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace openosc::ui {
void ScreenHost::title(TextRef text) {
    if (!titled_) kept_ = shell();
    titled_ = false;
    status(text, StatusTone::Accent);
    titled_ = true;
}
void ScreenHost::untitle() {
    if (!titled_) return;
    titled_ = false;
    if (kept_.tone != StatusTone(255)) status(kept_.id != TextId::Count ? TextRef(kept_.id) : TextRef(kept_.text), kept_.tone);
}
void ScreenHost::status(TextRef text, StatusTone tone) {
    if (titled_) { // Kept for untitle(): the pill says the menu's name.
        kept_.active = true; kept_.tone = tone; kept_.id = text.id;
        utf8::copy(kept_.text, sizeof kept_.text, text.localized() ? "" : text.raw);
        return;
    }
    auto *pill = elements_.get(ElementId::Status);
    const auto *face = lv_obj_get_style_text_font(pill, LV_PART_MAIN);
    // The pill's fit is kept while its text, language and face stay (a state repeated every frame or
    // reading): a face other than the one chosen last (activate, build, a theme) starts it again.
    const bool fitted = statusFace_ && face == statusFace_;
    const bool same = fitted && statusRevision_ == i18n::revision() && text.id == statusId_ &&
                      (text.localized() || !std::strcmp(lv_label_get_text(pill), text.raw));
    if (!same) {
        if (!fitted) { statusNominal_ = face; lv_obj_set_width(pill, LV_SIZE_CONTENT); } // activate() sets a fixed box.
        fitStatus(pill, text);
    }
    if (tone == tone_) return;
    tone_ = tone;
    static constexpr struct { uint32_t background, text; } colors[] = {
        {0x334155, 0xe2e8f0}, {0x22c55e, 0x052e16}, {0xfbbf24, 0x1c1400}, {0xef4444, 0xffffff}};
    const uint32_t accent = theme().accent;
    const bool themed = tone == StatusTone::Accent;
    lv_obj_set_style_bg_color(pill, lv_color_hex(themed ? accent : colors[unsigned(tone)].background), 0);
    lv_obj_set_style_text_color(pill, lv_color_hex(themed ? ParameterBar::ink(accent) : colors[unsigned(tone)].text), 0);
}
// The pill's text in its nominal face, else a shorter version, else the condensed face.
void ScreenHost::fitStatus(lv_obj_t *pill, TextRef text) {
    const auto *nominal = statusNominal_;
    statusId_ = text.id;
    statusRevision_ = i18n::revision();
    const auto candidates = TextCandidates::of(text);
    auto policy = TextPolicy::faces(nominal, nominal == Elements::font(12) || nominal == Elements::font(11) ? Elements::font(11) : nominal);
    policy.critical = true; // A state or an error: never cut.
    const int room = StatusBarLayout::MaximumStatus - 2 * StatusBarLayout::PillPadding;
    const int height = lv_font_get_line_height(nominal);
    const auto choice = TextFit::choose(candidates, policy, room, height);
    TextDiagnostics::report("StatusBar.pill", candidates, policy, choice, room, height);
    elements_.text(ElementId::Status, choice.text);
    if (choice.font != lv_obj_get_style_text_font(pill, LV_PART_MAIN)) lv_obj_set_style_text_font(pill, choice.font, 0);
    statusFace_ = choice.font;
    statusWidth_ = std::min(choice.width + 2 * StatusBarLayout::PillPadding, StatusBarLayout::MaximumStatus);
    statusRight_ = statusX_ + statusWidth_;
}
void ScreenHost::statusX(int x) {
    if (x == statusX_) return;
    statusX_ = x; statusRight_ = statusX_ + statusWidth_;
    if (root_) placeStatus();
}
void ScreenHost::placeStatus() { lv_obj_set_pos(elements_.get(ElementId::Status), statusX_, StatusBarLayout::PillY); }
ScreenHost::Shell ScreenHost::shell() const {
    Shell shell;
    if (!root_ || !active_) return shell;
    if (titled_) return kept_; // The screen's own, not the menu's name.
    shell.active = true;
    shell.tone = tone_;
    shell.id = statusId_;
    utf8::copy(shell.text, sizeof shell.text, lv_label_get_text(elements_.get(ElementId::Status)));
    return shell;
}
void ScreenHost::restore(const Shell &shell) {
    if (!root_ || !shell.active) return;
    activate(mode_);
    if (shell.tone != StatusTone(255)) status(shell.id != TextId::Count ? TextRef(shell.id) : TextRef(shell.text), shell.tone);
}
void ScreenHost::build(lv_obj_t *parent, const Theme &theme) {
    clear();
    outputPill_ = panelNote_ = nullptr; // Went with the root.
    panel_ = false;
    active_ = false;
    titled_ = false;
    theme_ = &theme;
    root_ = lv_obj_create(parent);
    lv_obj_remove_style_all(root_);
    lv_obj_set_size(root_, 320, 240);
    lv_obj_set_scrollable(root_, false);
    lv_obj_add_event_cb(root_, [](lv_event_t *event) {
        static_cast<ScreenHost *>(lv_event_get_user_data(event))->root_ = nullptr;
    }, LV_EVENT_DELETE, this);
    meterPanel_ = lv_obj_create(root_); // First: below everything the theme places.
    lv_obj_remove_style_all(meterPanel_);
    lv_obj_set_scrollable(meterPanel_, false);
    lv_obj_set_style_bg_opa(meterPanel_, LV_OPA_COVER, 0);
    for (unsigned i = 0; i < ElementCount; ++i) {
        const auto id = static_cast<ElementId>(i);
        lv_obj_t *object;
        switch (id) {
        case ElementId::Waveform: object = waveform_.create(root_); break;
        case ElementId::Parameters: object = parameters_.create(root_); break;
        case ElementId::Preview: object = preview_.create(root_); break;
        case ElementId::Icon: object = lv_image_create(root_); break;
        default: object = Elements::label(root_, ""); break;
        }
        elements_.bind(id, object);
    }
    chrome_ = lv_obj_create(root_);
    lv_obj_remove_style_all(chrome_);
    // The bar: BarHeight rows in the panel colour over a one-pixel rule (its bottom border).
    lv_obj_set_size(chrome_, StatusBarLayout::Width, StatusBarLayout::BarHeight + 1);
    lv_obj_set_scrollable(chrome_, false);
    lv_obj_set_style_bg_opa(chrome_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(chrome_, 1, 0);
    lv_obj_set_style_border_side(chrome_, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(chrome_, lv_color_hex(theme.grid), 0);
    chromeBackground(theme.panel);
    auto *pill = elements_.get(ElementId::Status);
    lv_obj_set_parent(pill, chrome_);
    lv_obj_set_style_pad_hor(pill, StatusBarLayout::PillPadding, 0);
    lv_obj_set_style_max_width(pill, StatusBarLayout::MaximumStatus, 0); // Clipped before the FPS column.
    lv_obj_set_style_pad_top(pill, 1, 0); // The condensed face's line in the pill's 14 rows, as the bar's other texts (TextY).
    lv_obj_set_style_radius(pill, StatusBarLayout::PillRadius, 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    tone_ = StatusTone(255);
    statusFace_ = nullptr; // A new pill: fitted again.
    // Its meta group on the panel (the sign row); the AC frequency on the screen, after the elements:
    // over the trend's plot, which may reach under it.
    meterSummary_.create(elements_.get(ElementId::Measurements), meterPanel_, root_);
    scopeFooter_.create(elements_.get(ElementId::Measurements), theme);
    meterTrend_.create(elements_.get(ElementId::Measurements), theme);
    auto *dial = dial_.create(root_); // The dial first: the function sign is drawn over its empty corner.
    functionIcon_.create(root_);
    jacks_.create(root_); // Hidden until the DMM knows its function.
    jacks_.visible(false);
    // The DMM's jacks line over the dial too (analog: at its top right, the frequency drawn under it).
    lv_obj_move_to_index(elements_.get(ElementId::Details), int32_t(lv_obj_get_index(dial)));
    meterCards_.create(parameters_);
    decodeTable_.create(root_); // Two objects for the decoder, hidden until it shows.
    decodeStrip_.create(root_);
    waveform_.inlineScales(theme.layout == LayoutPreset::Legacy);
    waveform_.colors(theme);
    waveform_.configure(theme.plot);
    waveform_.clear();
}
void ScreenHost::activate(MeasurementMode mode) {
    mode_ = mode; // First: theme() follows the mode.
    active_ = true;
    titled_ = false;
    tone_ = StatusTone(255); // Applying the theme below resets the pill colours,
    statusFace_ = nullptr;   // its box and its face: fitted again.
    overlay_ = panel_ = false;
    waveform_.window(0);
    if (panelNote_) lv_obj_set_hidden(panelNote_, true);
    meterTrend_.visible(false);
    meterSummary_.visible(mode == MeasurementMode::Multimeter); // Every preset has the same DMM body.
    scopeFooter_.visible(mode == MeasurementMode::Oscilloscope); // Every preset, Legacy too: six readouts.
    // The DMM shows these itself (MeterScreen); every other screen has none.
    lv_obj_set_hidden(meterPanel_, true);
    functionIcon_.visible(false);
    jacks_.visible(false);
    dial_.visible(false);
    decodeTable_.hide(); decodeStrip_.hide(); // The Scope places them again (placeScope).
    if (outputPill_) lv_obj_set_hidden(outputPill_, true); // The generator places it again (placeGenerator).
    if (digits_.object()) lv_obj_set_hidden(digits_.object(), true);
    parameters_.unlit(); // A lit card (the generator's Output) is its screen's alone.
    if (mode != MeasurementMode::Oscilloscope) parameters_.untinted(); // Channel colours are the Scope's cards' alone.
    const auto &theme = this->theme();
    // The body behind the blocks (the small gaps between them) in this screen's background.
    lv_obj_set_style_bg_color(root_, lv_color_hex(theme.background), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    elements_.apply(theme.elements[unsigned(mode)]);
    // apply() raises every element (its z order): the DMM's AC frequency goes back over them, over the
    // trend's plot in the measurements block.
    lv_obj_move_foreground(meterSummary_.secondary());
    lv_obj_move_foreground(meterSummary_.dbm());
    auto *reading = elements_.get(ElementId::Reading);
    MeterReading::release(reading);
    lv_obj_remove_local_style_prop(reading, LV_STYLE_TEXT_ALIGN, 0);
    // Status is part of the instrument shell, never a hideable body element.
    auto *status = elements_.get(ElementId::Status);
    lv_obj_set_size(status, StatusBarLayout::MaximumStatus, StatusBarLayout::PillHeight);
    placeStatus();
    lv_obj_set_style_text_font(status, Elements::font(11), 0);
    lv_obj_set_hidden(status, false);
    lv_obj_move_foreground(chrome_);
    // One soft-key bar on every screen: the theme's y (the DMM and the Scope place it by their order).
    buttons(theme.elements[unsigned(mode)][unsigned(ElementId::Parameters)].y);
    paintScope();
    if (mode == MeasurementMode::Oscilloscope) placeScope();
    if (mode == MeasurementMode::Generator) placeGenerator();
    parameters_.palette(theme, theme.elements[unsigned(mode)][unsigned(ElementId::Parameters)]);
    lv_obj_set_hidden(root_, false);
}
void ScreenHost::scopeTheme(const Theme *theme, const ScopeLook *look, bool apply) {
    scopeTheme_ = theme; // Its contents may have changed at the same address: applied again.
    scopeLook_ = look;
    if (!apply) return;
    // Shown: the shell takes the colours at once, as on activation (the elements' colours and fonts,
    // the order's places, the waveform, footer and soft keys); the record and the texts stay.
    if (!root_ || mode_ != MeasurementMode::Oscilloscope || overlay_ || panel_) return;
    restore(shell()); // The pill as it was (activate resets its box, font and colours).
}
void ScreenHost::chromeBackground(uint32_t color) { lv_obj_set_style_bg_color(chrome_, lv_color_hex(color), 0); }
void ScreenHost::paintScope() {
    const auto &t = theme();
    chromeBackground(t.panel);
    lv_obj_set_style_border_color(chrome_, lv_color_hex(t.grid), 0);
    waveform_.colors(t);
    if (scopeLook_ && mode_ == MeasurementMode::Oscilloscope)
        waveform_.roles(scopeLook_->color(ScopeRole::Trigger), scopeLook_->color(ScopeRole::TagText), scopeLook_->color(ScopeRole::Readout));
    else waveform_.roles(plot::Palette::FollowSource, plot::Palette::Contrast, t.foreground);
    scopeFooter_.theme(t);
    decodeTable_.colors(t); decodeStrip_.colors(t);
}
void ScreenHost::hintRow(bool reserved) {
    if (reserved == hintRow_) return;
    hintRow_ = reserved;
    if (!root_ || !active_) return;
    if (overlay_ || panel_) { buttons(ScreenLayout::MenuKeysY, reserved); return; }
    if (mode_ == MeasurementMode::Oscilloscope) placeScope();
    if (mode_ == MeasurementMode::Generator) placeGenerator();
}
void ScreenHost::sidePanel(const char *note) {
    if (!root_ || mode_ != MeasurementMode::Oscilloscope) return;
    if (!panelNote_) {
        panelNote_ = Elements::label(root_, "", plot::PlotFrame::PlotX, ScreenLayout::PanelNoteY);
        lv_obj_set_size(panelNote_, ScreenLayout::PanelPlot, 13);
        lv_obj_set_style_text_font(panelNote_, Elements::font(11), 0);
    }
    Elements::textColor(panelNote_, theme().muted);
    Elements::setText(panelNote_, note);
    const bool was = panel_ && !overlay_;
    panel_ = true; overlay_ = false;
    if (!was) placeScope();
}
void ScreenHost::buttons(int y, bool hint) {
    auto *bar = elements_.get(ElementId::Parameters);
    buttonsY_ = y;
    hintY_ = hint ? y - ScreenLayout::HintBlock : -1;
    lv_obj_set_pos(bar, ScreenLayout::ButtonsX, y);
    lv_obj_set_size(bar, ScreenLayout::ButtonsWidth, ScreenLayout::ButtonsHeight);
    parameters_.edge(y + ScreenLayout::ButtonsHeight >= ScreenLayout::Bottom); // On the screen's bottom edge: square bottom corners.
}
void ScreenHost::scopeArrangement(const ScopeArrangement &order) {
    if (!order.valid() || order == scopeOrder_) return;
    scopeOrder_ = order;
    if (root_ && mode_ == MeasurementMode::Oscilloscope && !overlay_ && !panel_) placeScope();
}
// The order's spans for the three Scope blocks. Every preset takes them: the soft keys, the six
// readouts and the 300x156 plot are shown in Compact and Legacy too (their old top line, one-line
// readouts and narrower plot gave way; Legacy keeps its inline plot scales). The theme's colours,
// fonts and the waveform's x and width stay.
void ScreenHost::placeScope() {
    scopeSquare_ = waveform_.options().usesSquareGrid();
    ScreenLayout::scope(scopeOrder_, true, hintRow_, scopeSpans_);
    const auto *t = theme().elements[unsigned(MeasurementMode::Oscilloscope)];
    const auto &readouts = scopeSpans_[unsigned(ScopeBlock::Measurements)], &plot = scopeSpans_[unsigned(ScopeBlock::Waveform)];
    const auto &keys = scopeSpans_[unsigned(ScopeBlock::Buttons)];
    auto *measurements = elements_.get(ElementId::Measurements), *waveform = elements_.get(ElementId::Waveform);
    const auto &w = t[unsigned(ElementId::Waveform)];
    lv_obj_set_hidden(elements_.get(ElementId::Details), true); // Compact's scale line: the Scale and Position zones say it.
    lv_obj_set_hidden(elements_.get(ElementId::Parameters), false);
    if (panelNote_) lv_obj_set_hidden(panelNote_, !panel_);
    waveform_.window(panel_ ? w.width - plot::PlotFrame::Left : 0);
    if (panel_) { // The trace beside a side panel: the centre columns of the plot, as tall as on the screen.
        lv_obj_set_hidden(measurements, true);
        lv_obj_set_pos(waveform, w.x, ScreenLayout::PanelTop);
        lv_obj_set_size(waveform, plot::PlotFrame::Left + ScreenLayout::PanelPlot, ScreenLayout::PlotHeight);
        lv_obj_set_hidden(waveform, false);
        decodeTable_.hide(); decodeStrip_.hide();
        lv_obj_move_foreground(panelNote_);
        buttons(ScreenLayout::MenuKeysY, hintRow_);
        return;
    }
    if (decoderShown_ && decoderView_ != decoding::View::Annotations) { // The decoder's own layout (§4.2).
        const bool split = decoderView_ == decoding::View::Split;
        lv_obj_set_hidden(measurements, true);
        if (split) {
            lv_obj_set_pos(waveform, w.x, ScreenLayout::Top);
            lv_obj_set_size(waveform, w.width, ScreenLayout::SplitPlot);
        }
        lv_obj_set_hidden(waveform, !split);
        decodeTable_.place(split ? ScreenLayout::Top + ScreenLayout::SplitWaveform : ScreenLayout::Top,
                           split ? ScreenLayout::splitTable(hintRow_) : ScreenLayout::decoderOnlyTable(hintRow_));
        decodeStrip_.hide();
        buttons(ScreenLayout::MenuKeysY, hintRow_); // The table's keys are said on the hint line (ApplicationView::screenHints).
        return;
    }
    decodeTable_.hide();
    // The readouts row is the footer's: the full 320 px of its two panels (a theme's narrower box,
    // Legacy's x 10 / 300, would push the second channel's panel off the screen).
    lv_obj_set_pos(measurements, 0, readouts.y);
    lv_obj_set_size(measurements, StatusBarLayout::Width, readouts.height);
    lv_obj_set_hidden(measurements, false);
    // The plot ends PlotGap rows before its block does: free rows before the hint line or the next block.
    const int plotHeight = plot.height - ScreenLayout::PlotGap;
    lv_obj_set_pos(waveform, w.x, plot.y);
    lv_obj_set_size(waveform, w.width, plotHeight);
    lv_obj_set_hidden(waveform, false);
    buttons(ScreenLayout::buttonsY(keys, hintRow_), hintRow_);
    // Wave + annotations: the strip over the plot's bottom rows, in the plot's columns.
    const lv_area_t frame{w.x, plot.y, w.x + w.width - 1, plot.y + plotHeight - 1};
    const auto area = plot::Painter::plotArea(frame, waveform_.options());
    if (decoderShown_ && lv_area_get_height(&area) >= ScreenLayout::AnnotationStrip && lv_area_get_width(&area) > 0)
        decodeStrip_.place(area.x1, area.y2 + 1 - ScreenLayout::AnnotationStrip,
                           lv_area_get_width(&area), ScreenLayout::AnnotationStrip);
    else decodeStrip_.hide();
}
void ScreenHost::decoder(bool shown, decoding::View view) {
    if (shown == decoderShown_ && view == decoderView_ &&
        (!shown || view != decoding::View::Annotations || scopeSquare_ == waveform_.options().usesSquareGrid())) return;
    decoderShown_ = shown; decoderView_ = view;
    if (root_ && mode_ == MeasurementMode::Oscilloscope && !overlay_ && !panel_) placeScope();
}
void ScreenHost::generatorArrangement(const GeneratorArrangement &order) {
    if (!order.valid() || order == generatorOrder_) return;
    generatorOrder_ = order;
    if (root_ && mode_ == MeasurementMode::Generator && !overlay_) placeGenerator();
}
// The generator's blocks at the order's spans, in every preset (Legacy shows the preview and the
// keys too): the frequency block's title, digits and its one line at fixed offsets in it; the
// preview the whole preview block. The geometry is ScreenLayout's, the colours the theme's (the
// digits' the Reading's, the unit's the Unit's, the edited digit's cell the highlight).
void ScreenHost::placeGenerator() {
    ScreenLayout::generator(generatorOrder_, hintRow_, generatorSpans_);
    const auto &t = theme();
    const auto &frequency = generatorSpans_[unsigned(GeneratorBlock::Frequency)], &preview = generatorSpans_[unsigned(GeneratorBlock::Preview)];
    const auto place = [&](lv_obj_t *object, int y, int height) {
        lv_obj_set_pos(object, ScreenLayout::GeneratorX, y);
        lv_obj_set_size(object, ScreenLayout::GeneratorWidth, height);
        lv_obj_set_hidden(object, false);
    };
    const auto caption = [&](ElementId id, int offset, int height) { // A muted line in the condensed face.
        auto *object = elements_.get(id);
        place(object, frequency.y + offset, height);
        if (lv_obj_get_style_text_font(object, LV_PART_MAIN) != Elements::font(11)) lv_obj_set_style_text_font(object, Elements::font(11), 0);
        Elements::textColor(object, t.muted);
    };
    caption(ElementId::Details, ScreenLayout::GeneratorTitle, ScreenLayout::GeneratorTitleHeight);
    caption(ElementId::Measurements, ScreenLayout::GeneratorApplied, ScreenLayout::GeneratorAppliedHeight);
    // The digits are drawn by their own object: the theme's two labels stay empty and hidden.
    lv_obj_set_hidden(elements_.get(ElementId::Reading), true);
    lv_obj_set_hidden(elements_.get(ElementId::Unit), true);
    if (!digits_.object()) digits_.create(root_);
    place(digits_.object(), frequency.y + ScreenLayout::GeneratorDigits, FrequencyDigits::Height);
    place(elements_.get(ElementId::Preview), preview.y, preview.height);
    preview_.details({t.grid, t.foreground, t.muted});
    buttons(ScreenLayout::buttonsY(generatorSpans_[unsigned(GeneratorBlock::Buttons)], hintRow_), hintRow_);
    lv_obj_set_hidden(elements_.get(ElementId::Parameters), false);
    placeOutput();
}
void ScreenHost::statement(const char *const *text, unsigned count) {
    auto *label = elements_.get(ElementId::Measurements);
    TextCandidates candidates;
    for (unsigned i = 0; i < count && i < TextCandidates::Capacity; ++i) { candidates.text[i] = text[i]; candidates.variant[i] = uint8_t(i); }
    candidates.count = std::min<unsigned>(count, TextCandidates::Capacity);
    auto policy = TextPolicy::single(Elements::font(11));
    policy.critical = true; // A limit and the frequency in force: never cut.
    const int width = ScreenLayout::GeneratorWidth, height = ScreenLayout::GeneratorAppliedHeight;
    const auto choice = TextFit::choose(candidates, policy, width, height);
    if (!std::strcmp(lv_label_get_text(label), choice.text)) return;
    TextDiagnostics::report("Generator.statement", candidates, policy, choice, width, height);
    TextFit::apply(label, choice);
}
void ScreenHost::generatorOutput(TextRef text, bool on) {
    if (!root_) return;
    if (text.empty()) { // Unknown: no claim either way, the title has its whole row again.
        if (outputPill_ && lv_label_get_text(outputPill_)[0]) { lv_label_set_text(outputPill_, ""); placeOutput(); }
        return;
    }
    constexpr int Padding = 5, Height = 14;
    if (!outputPill_) {
        outputPill_ = Elements::label(root_, "");
        lv_obj_set_style_pad_hor(outputPill_, Padding, 0);
        lv_obj_set_style_radius(outputPill_, 2, 0);
        lv_obj_set_style_bg_opa(outputPill_, LV_OPA_COVER, 0);
        lv_obj_set_hidden(outputPill_, true);
    }
    // "OUTPUT ON", else its short version ("ON"): at most the room the title can spare.
    const auto *face = Elements::font(11);
    const auto candidates = TextCandidates::of(text);
    auto policy = TextPolicy::single(face);
    policy.critical = true; // A state: never cut.
    const int room = 120 - 2 * Padding;
    const auto choice = TextFit::choose(candidates, policy, room, Height);
    TextDiagnostics::report("Generator.output", candidates, policy, choice, room, Height);
    const bool changed = on != outputOn_ || std::strcmp(lv_label_get_text(outputPill_), choice.text) ||
                         lv_obj_get_style_text_font(outputPill_, LV_PART_MAIN) != face;
    outputOn_ = on;
    if (!changed && mode_ == MeasurementMode::Generator && !overlay_ && !lv_obj_is_hidden(outputPill_)) return;
    TextFit::apply(outputPill_, choice);
    outputWidth_ = int16_t(choice.width + 2 * Padding);
    lv_obj_set_size(outputPill_, outputWidth_, Height);
    lv_obj_set_style_pad_top(outputPill_, (Height - lv_font_get_line_height(face)) / 2, 0);
    placeOutput();
}
// On the title row's right end, the title's box ending before it (its own width again without a
// pill). The fill: the generator's colour for ON, the grid's for OFF; shown on the generator only.
void ScreenHost::placeOutput() {
    if (!outputPill_ || mode_ != MeasurementMode::Generator || overlay_) return;
    const auto &t = theme();
    const auto *styles = t.elements[unsigned(MeasurementMode::Generator)];
    const struct { int x, width; } title{ScreenLayout::GeneratorX, ScreenLayout::GeneratorWidth};
    auto *details = elements_.get(ElementId::Details);
    const bool shown = lv_label_get_text(outputPill_)[0] && !lv_obj_is_hidden(details);
    lv_obj_set_hidden(outputPill_, !shown);
    const int width = shown ? outputWidth_ : 0;
    lv_obj_set_width(details, std::max(1, title.width - (shown ? width + 6 : 0)));
    if (!shown) return;
    const uint32_t fill = outputOn_ ? styles[unsigned(ElementId::Parameters)].color : t.grid;
    lv_obj_set_style_bg_color(outputPill_, lv_color_hex(fill), 0);
    Elements::textColor(outputPill_, outputOn_ ? ParameterBar::ink(fill) : t.foreground);
    lv_obj_set_pos(outputPill_, title.x + title.width - width, generatorSpans_[unsigned(GeneratorBlock::Frequency)].y + ScreenLayout::GeneratorTitle - 1);
    lv_obj_move_foreground(outputPill_);
}
void ScreenHost::overlay(bool parameters) {
    overlay_ = true; panel_ = false;
    if (panelNote_) lv_obj_set_hidden(panelNote_, true);
    lv_obj_set_hidden(meterPanel_, true); // A menu over the DMM: no dial work underneath it.
    meterSummary_.visible(false); // Its frequency is not on the panel (MeterScreen shows it again).
    functionIcon_.visible(false);
    jacks_.visible(false);
    dial_.visible(false);
    for (unsigned i = 0; i < ElementCount; ++i) {
        const auto id = ElementId(i);
        lv_obj_set_hidden(elements_.get(id), id != ElementId::Status && !(parameters && id == ElementId::Parameters));
    }
    decodeTable_.hide(); decodeStrip_.hide();
    if (outputPill_) lv_obj_set_hidden(outputPill_, true);
    if (digits_.object()) lv_obj_set_hidden(digits_.object(), true);
    if (parameters) buttons(ScreenLayout::MenuKeysY, hintRow_); // Over a menu: the same bar, at the bottom over the keys.
}
} // namespace openosc::ui
