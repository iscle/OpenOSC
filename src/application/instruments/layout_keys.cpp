#include "openosc/application/controller.hpp"
#include "openosc/ui/editors/scope_actions.hpp"
#include "openosc/input/gestures.hpp"
#include "openosc/platform/input.hpp"
#include "openosc/ui/components/meter_cards.hpp"
#include "openosc/ui/scope/format.hpp"
#include <cstdio>

namespace openosc {
// The saved looks to the view: block orders and Scope colours. Each is a no-op when the view
// already has it, and none reaches the capture, HOLD or the measurements.
void ApplicationController::applyLooks() {
    view_.scopeArrangement(prefs_.scope.arrangement);
    view_.generatorArrangement(prefs_.generatorArrangement);
    view_.meterArrangement(prefs_.meter.digitalArrangement, prefs_.meter.analogArrangement);
    view_.scopeAppearance(prefs_.scope.appearance);
}
const Theme &ApplicationController::activeTheme() const {
    return prefs_.useBuiltinTheme() ? Theme::builtin() : themes_.theme();
}
void ApplicationController::buildView(const plot::Options *plot) {
    view_.build(activeTheme());
    const auto &savedPlot = prefs_.theme == Preferences::ThemeMode::BuiltinDefaults ? Theme::builtin().plot : themes_.theme().plot;
    view_.waveform().configure(plot ? *plot : savedPlot);
    applyLooks();
    dataRefresh_ = counterStale_ = true;
}
// A rebuild while the view is up (a theme, a language, missing fonts). Open Settings is redrawn by its
// caller (showSettings). From the measurement screen, activate it again after the rebuild restores
// its shell (GitHub #333, #336).
void ApplicationController::rebuildView() {
    const auto plot = view_.waveform().options();
    buildView(&plot);
    if (!state_.settingsOpen && panel_ == Panel::None) view_.measurement(state_);
}
void ApplicationController::useBuiltinTheme(uint32_t now) {
    if (prefs_.useBuiltinTheme()) return;
    prefs_.theme = Preferences::ThemeMode::Builtin;
    changed(now);
    rebuildView();
}
// One LAYOUT list's keys: a committed position is saved and restyles the screen (applyLooks); the
// other rows already show the shifted order. True on Back (the caller opens the parent panel).
template<class Block> bool ApplicationController::layoutKeys(uint32_t keys, ui::ArrangementProperties<Block> &editor,
                                                             BlockOrder<Block> &field, uint32_t now) {
    if (!keys) return false;
    using Outcome = ui::PropertyNavigator::Outcome;
    const auto outcome = navigator_.keys(keys, editor);
    if (outcome == Outcome::Back) return true;
    if (outcome == Outcome::Changed) keepLayout(editor.order(), field, now);
    view_.properties(editor, navigator_);
    return false;
}
void ApplicationController::scopeLayoutKeys(uint32_t keys, uint32_t now) {
    if (layoutKeys(keys, scopeLayout_, prefs_.scope.arrangement, now)) openAnalyze(ui::ScopeActions::Layout);
}
void ApplicationController::openGeneratorLayout(bool fromSettings) {
    generatorLayoutFromSettings_ = fromSettings;
    state_.settingsOpen = false;
    generatorLayout_ = ui::ArrangementProperties<GeneratorBlock>(TextId::GeneratorLayoutTitle, prefs_.generatorArrangement);
    openPanel(Panel::GeneratorLayout, generatorLayout_);
}
void ApplicationController::openKeyGuide(bool fromPanel) {
    keyGuideFromPanel_ = fromPanel;
    state_.settingsOpen = false;
    panel_ = Panel::KeyGuide;
    keyGuide_ = {state_.mode, 0, 0}; // The instrument in front first.
    showKeyGuide();
}
void ApplicationController::showKeyGuide() {
    ui::KeyGuide::Model model;
    model.instrument = keyGuide_.instrument;
    model.first = keyGuide_.first; model.selected = keyGuide_.selected;
    model.scope = prefs_.scope.keys;
    model.holdMs = uint16_t(KeyGestures::HoldMs);
    model.autoHoldMs = uint16_t(KeyGestures::PressHoldMs);
    model.powerHoldMs = uint16_t(prefs_.holdMs());
    model.currentInput = data_.meter().latest().currentInput;
    view_.keyGuide(model);
}
// F1 and MENU on a row whose hold is a setting: that setting's row in Settings (F1 from any row: the
// AUTO key's); F2 and F3 the other instruments' keys; F4 and Left back where the guide was opened.
void ApplicationController::keyGuideKeys(uint32_t keys) {
    if (!keys) return;
    using Guide = ui::KeyGuide;
    Guide::Model model;
    model.instrument = keyGuide_.instrument; model.first = keyGuide_.first; model.selected = keyGuide_.selected;
    const bool setting = (keys & Keypad::Menu) && Guide::configurable(model, model.selected);
    if ((keys & Keypad::F1) || setting) {
        using Action = ui::SettingsAction;
        const unsigned row = keys & Keypad::F1 ? unsigned(Guide::Auto) : model.selected;
        panel_ = Panel::None; state_.settingsOpen = true;
        if (row == Guide::Rel) settingsMenu_.open(ui::SettingsPage::Power, Action::HoldTime);
        else settingsMenu_.open(ui::SettingsPage::ScopeKeys, row == Guide::F2 ? Action::ResetHold : row == Guide::F4 ? Action::ShortcutHold : Action::AutoKey);
        navigator_.reset(settingsMenu_.selected());
        showSettings();
        return;
    }
    if ((keys & (Keypad::F4 | Keypad::Left)) && keyGuideFromPanel_) { closePanel(); return; } // A side panel's Help: the Scope again.
    if (keys & (Keypad::F4 | Keypad::Left)) { // Back to its row in Settings.
        panel_ = Panel::None; state_.settingsOpen = true;
        navigator_.reset(settingsMenu_.selected());
        showSettings();
        return;
    }
    if (keys & (Keypad::F2 | Keypad::F3)) keyGuide_ = {Guide::other(model.instrument, keys & Keypad::F2 ? 0 : 1), 0, 0};
    else {
        if (keys & Keypad::Up) Guide::move(model, -1);
        if (keys & Keypad::Down) Guide::move(model, 1);
        keyGuide_.first = model.first; keyGuide_.selected = model.selected;
    }
    showKeyGuide();
}
// One line a tile, only what the instrument knows now: the Scope's Run or HOLD while it acquires,
// the DMM's function while it measures, the generator's output and frequency, and where Bode opens.
void ApplicationController::showSwitcher() {
    if (!uiReady_) return;
    ui::Switcher::Data tiles;
    tiles.current = switcherPick_;
    if (data_.scopeEnabled()) std::snprintf(tiles.status[0], sizeof tiles.status[0], "%s", tr(data_.scopeHeld() ? TextId::HoldTitle : TextId::MsgRun));
    if (data_.meterEnabled() && data_.meter().latest().sequence) {
        const auto mode = meterMode();
        std::snprintf(tiles.status[1], sizeof tiles.status[1], "%s", ui::MeterGroups::word({mode.function, mode.vfc}).text());
    }
    const auto output = data_.generator().snapshot();
    tiles.generatorOn = output.enabled && output.status == DataStatus::Ok;
    char frequency[24] = "";
    if (tiles.generatorOn && !output.requested.arbitrary()) plot::Format::quantity(output.requested.frequencyHz.value(), "Hz", frequency, sizeof frequency);
    if (tiles.generatorOn) std::snprintf(tiles.status[2], sizeof tiles.status[2], "%s %s", tr(TextId::OutputOn), frequency);
    else if (output.status == DataStatus::Ok) std::snprintf(tiles.status[2], sizeof tiles.status[2], "%s", tr(TextId::OutputOff));
    std::snprintf(tiles.status[3], sizeof tiles.status[3], "%s", tr(TextId::CardAnalyze));
    view_.switcher(tiles);
    if (!view_.switcherShowing()) switching_ = false; // No place for it now: MODE did nothing.
    refreshSoftKeys();
}
// While the switcher shows: MODE highlights the next tile and the wait starts again, F1-F4 open
// theirs at once. Any other key takes the switcher away and then does what it always does (false).
bool ApplicationController::switcherKeys(const KeyEvents &events, uint32_t now) {
    if (!(events.shortPress | events.longPress | events.repeat)) return false; // A key going down: its tap or hold decides.
    constexpr uint32_t Tiles[] = {Keypad::F1, Keypad::F2, Keypad::F3, Keypad::F4};
    for (unsigned i = 0; i < ui::Switcher::Tiles; ++i)
        if (events.shortPress & Tiles[i]) { switcherPick_ = uint8_t(i); openSwitched(now); return true; }
    if (events.shortPress & Keypad::Mode) {
        switcherPick_ = uint8_t((switcherPick_ + 1) % ui::Switcher::Tiles); switcherAt_ = now;
        showSwitcher();
        return true;
    }
    switching_ = false;
    view_.dismissSwitcher();
    refreshSoftKeys();
    return false;
}
// The highlighted tile's instrument in front; Bode is the Scope's own panel, opened on the Scope.
void ApplicationController::openSwitched(uint32_t now) {
    switching_ = false;
    view_.dismissSwitcher();
    const bool bode = switcherPick_ == ui::Switcher::Bode;
    const auto change = selectMode(bode ? MeasurementMode::Oscilloscope : MeasurementMode(switcherPick_), now);
    if (change == ModeChange::Refused) view_.notify(Tooltip::Critical, tr(TextId::MsgCannotSwitchMeasurementHardware), now);
    else if (change == ModeChange::Selected && bode) openBode(now);
    refreshSoftKeys();
}
void ApplicationController::generatorLayoutKeys(uint32_t keys, uint32_t now) {
    if (!layoutKeys(keys, generatorLayout_, prefs_.generatorArrangement, now)) return;
    if (generatorLayoutFromSettings_) { // Back to its row in Settings / Display.
        panel_ = Panel::None; state_.settingsOpen = true;
        navigator_.reset(settingsMenu_.selected());
        showSettings();
        return;
    }
    beginGeneratorEditor(false); // Back to its row in PARAMETERS.
    openPanel(Panel::Generator, generatorEditor_);
    for (unsigned i = 0; i < generatorEditor_.count(); ++i)
        if (generatorEditor_.row(i) == ui::GeneratorEditor::Row::Layout) navigator_.reset(i);
    view_.properties(generatorEditor_, navigator_);
}
// The DMM's LAYOUT edits the order of the face shown when it opened (digital or analog).
void ApplicationController::openMeterLayout() {
    meterLayoutAnalog_ = prefs_.meter.analog();
    if (meterLayoutAnalog_) {
        analogLayout_ = ui::ArrangementProperties<AnalogBlock>(TextId::AnalogLayoutTitle, prefs_.meter.analogArrangement);
        openPanel(Panel::MeterLayout, analogLayout_);
    } else {
        digitalLayout_ = ui::ArrangementProperties<DigitalBlock>(TextId::DigitalLayoutTitle, prefs_.meter.digitalArrangement);
        openPanel(Panel::MeterLayout, digitalLayout_);
    }
}
void ApplicationController::meterLayoutKeys(uint32_t keys, uint32_t now) {
    const bool back = meterLayoutAnalog_ ? layoutKeys(keys, analogLayout_, prefs_.meter.analogArrangement, now)
                                         : layoutKeys(keys, digitalLayout_, prefs_.meter.digitalArrangement, now);
    if (!back) return;
    meterEditor_ = meterProperties();
    openPanel(Panel::Meter, meterEditor_, ui::MeterProperties::Layout);
}
// COLORS: a committed scheme, colour source, R/G/B edit (MENU) or reset is saved and repaints the
// Scope (view only); Element only selects what the rows below edit; F4 leaves a field unchanged.
void ApplicationController::scopeColorsKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    const auto outcome = navigator_.keys(keys, colorsEditor_);
    if (outcome == Outcome::Back) { openAnalyze(ui::ScopeActions::Colors); return; }
    if (outcome == Outcome::Activate) { // A reset may drop the R/G/B rows: the action keeps its selection at its new index.
        const auto action = colorsEditor_.at(navigator_.row());
        colorsEditor_.reset(action);
        navigator_.reset(colorsEditor_.index(action));
    }
    if (outcome == Outcome::Changed || outcome == Outcome::Activate) applyScopeColors(colorsEditor_.appearance(), now);
    view_.properties(colorsEditor_, navigator_);
}
// The Scope colours (COLORS' keys, ANAL:COL): a different appearance saved and repainted (view only).
void ApplicationController::applyScopeColors(const ScopeAppearance &appearance, uint32_t now) {
    if (appearance == prefs_.scope.appearance) return;
    prefs_.scope.appearance = appearance;
    changed(now); applyLooks();
}
} // namespace openosc
