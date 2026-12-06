#include "openosc/application/controller.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/generator/capabilities.hpp"
#include "openosc/generator/frequency.hpp"
#include "openosc/platform/input.hpp"

namespace openosc {
// A committed WAVEFORM/PARAMETERS field: shape, frequency, level, codes and amplitude as the
// editor normalised them, together; refused, the editor shows the generator in force. The output
// switch stays its own action. F1/F2/F3 go to the other panels (switchGeneratorPanel).
void ApplicationController::generatorEditorKeys(uint32_t keys, uint32_t now) {
    generatorPanelKeys(keys, now);
    refreshSoftKeys();
}
void ApplicationController::generatorPanelKeys(uint32_t keys, uint32_t now) {
    // A number under its digit cursor: F1 and F2 are the cursor's (the navigator's), F3 sets the
    // value a new instrument has (a draft like any step); the panels' keys wait for the edit's end.
    const bool cursor = navigator_.mode() == ui::PropertyNavigator::Mode::Number && view_.numberCursor().active;
    if (cursor && (keys & Keypad::F3)) {
        ui::GeneratorEditor fresh;
        fresh.begin(generator::Settings{}, generatorEditor_.wave());
        navigator_.restoreDefault(generatorEditor_, fresh);
        view_.properties(generatorEditor_, navigator_);
        return;
    }
    if (!cursor && switchGeneratorPanel(keys, now)) return;
    const auto key = fieldKeys(keys, generatorEditor_, now);
    if (key == FieldKey::Action && generatorEditor_.row(navigator_.row()) == ui::GeneratorEditor::Row::Layout) {
        openGeneratorLayout(false); return;
    }
    if (key == FieldKey::Action && generatorEditor_.row(navigator_.row()) == ui::GeneratorEditor::Row::File) {
        openAwgFiles(now); return;
    }
    if (key != FieldKey::Committed) return;
    if (!applyGenerator(generatorEditor_.settings(), now)) view_.notify(Tooltip::Unavailable, tr(TextId::MsgUnsupportedWaveformFrequencyDuty), now);
    beginGeneratorEditor(generatorEditor_.wave());
    view_.properties(generatorEditor_, navigator_);
}
void ApplicationController::openGeneratorEditor(bool wave) {
    view_.focusParameter(wave ? 0 : 2);
    beginGeneratorEditor(wave);
    openPanel(Panel::Generator, generatorEditor_);
    refreshSoftKeys();
}
// The field in progress is applied as on leaving it (MENU): a number's draft, the option a list
// shows. Refused, nothing changes, the draft stays on show and the panel
// stays open with a notice: nothing is dropped or applied silently.
bool ApplicationController::finishGeneratorField(uint32_t now) {
    // The field still open is finished on copies: only an accepted result changes anything. Refused,
    // the panel keeps its list, its open field (Choice cursor or Number draft, F4 still cancels it)
    // and draft exactly as they were, so the same switch can be tried again.
    auto editor = generatorEditor_;
    auto navigator = navigator_;
    if (navigator.mode() != ui::PropertyNavigator::Mode::Browse &&
        navigator.keys(Keypad::Menu, editor) == ui::PropertyNavigator::Outcome::Refused) {
        view_.notify(Tooltip::Unavailable, editor.notice() ? editor.notice() : tr(TextId::MsgNotApplied), now);
        return false;
    }
    if (editor.settings().same(data_.generator().settings()) || applyGenerator(editor.settings(), now)) return true;
    view_.notify(Tooltip::Unavailable, tr(TextId::MsgNotAppliedUnsupportedWaveformFrequencyDuty), now);
    return false;
}
// F1 Wave and F3 Params open the other panel; F2 Frequency goes back to the generator's screen,
// where the frequency's digits are edited.
bool ApplicationController::switchGeneratorPanel(uint32_t keys, uint32_t now) {
    const uint32_t switches = keys & (Keypad::F1 | Keypad::F2 | Keypad::F3);
    if (!switches) return false;
    const bool frequency = switches & Keypad::F2, wave = !frequency && (switches & Keypad::F1);
    const bool there = !frequency && panel_ == Panel::Generator && generatorEditor_.wave() == wave;
    if (there || !finishGeneratorField(now)) return true; // Already there, or refused: stays.
    if (frequency) closePanel();
    else openGeneratorEditor(wave);
    return true;
}
} // namespace openosc
