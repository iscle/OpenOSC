#include "openosc/application/controller.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/generator/capabilities.hpp"
#include <cstdio>
#include "openosc/platform/input.hpp"
#include "openosc/ui/scope/trace_move.hpp"
#include "openosc/generator/frequency.hpp"

namespace openosc {
void ApplicationController::openPanel(Panel panel, const ui::PropertyList &list, unsigned row) {
    panel_ = panel;
    navigator_.reset(row);
    // A Scope side panel changes its rows in place with Left and Right (ui::SidePanel's carets).
    navigator_.direct(list.side() && state_.mode == MeasurementMode::Oscilloscope);
    view_.properties(list, navigator_);
}
ui::SoftKeys ApplicationController::sidePanelSoftKeys(bool editing) {
    auto keys = ui::SoftKeys::list(editing);
    if (editing) return keys; // An open list or a number edit: F4 cancels it, nothing else acts.
    keys.keys[3] = {TextId::KeyClose, TextId::Back, true};
    if (panel_ == Panel::Channel) {
        char name[8];
        std::snprintf(name, sizeof name, "CH%u", view_.channelView().slot(channelEditor_.channel() ^ 1U) + 1U);
        i18n::format<TextId::KeyGoTo>(sideTarget_, sizeof sideTarget_, name);
        keys.keys[0] = {TextId::Channel, sideTarget_, true};
    } else if (panel_ == Panel::Trigger) keys.keys[0] = {TextId::Level, "50%", true};
    const bool defaults = panel_ == Panel::Channel || panel_ == Panel::Acquisition || panel_ == Panel::Trigger;
    keys.keys[1] = {TextId::KeyThisRow, TextId::KeyDefault, defaults};
    keys.keys[2] = {TextId::KeyHelp, TextId::KeyKeys, true};
    return keys;
}
// The selected row as a new instrument has it: the same list in its default state names the value,
// the panel's own commit applies it (one field, as if the keys had set it).
[[gnu::noinline]] void ApplicationController::sidePanelDefault(uint32_t now) {
    using Outcome = ui::PropertyNavigator::Outcome;
    Outcome outcome = Outcome::None;
    const char *notice = nullptr;
    if (panel_ == Panel::Trigger) {
        ui::TriggerEditor fresh;
        fresh.begin(scope::TriggerSettings{});
        outcome = navigator_.restoreDefault(triggerEditor_, fresh);
        if (outcome == Outcome::Changed) { commitTrigger(now, triggerEditor_.keysLevel(navigator_.row())); return; }
        notice = triggerEditor_.notice();
    } else if (panel_ == Panel::Channel || panel_ == Panel::Acquisition) {
        ui::ScopeEditor &editor = panel_ == Panel::Channel ? static_cast<ui::ScopeEditor &>(channelEditor_) : acquisitionEditor_;
        const ScopeRequest request{};
        const plot::Options plot{};
        if (panel_ == Panel::Channel) {
            ui::ChannelEditor fresh;
            fresh.begin(request, plot, editor.channel());
            outcome = navigator_.restoreDefault(editor, fresh);
        } else {
            ui::AcquisitionEditor fresh;
            fresh.begin(request, plot, editor.channel());
            outcome = navigator_.restoreDefault(editor, fresh);
        }
        if (outcome == Outcome::Changed) { commitScopeEditor(editor, now); return; }
        notice = editor.notice();
    }
    if (outcome == Outcome::Refused && notice) view_.notify(Tooltip::Unavailable, notice, now);
}
bool ApplicationController::sidePanelKeys(uint32_t keys, uint32_t now) {
    if (navigator_.mode() != ui::PropertyNavigator::Mode::Browse || !(keys & (Keypad::F1 | Keypad::F2 | Keypad::F3))) return false;
    if (keys & Keypad::F3) { openKeyGuide(true); return true; }
    if (keys & Keypad::F2) { sidePanelDefault(now); return true; }
    if (panel_ == Panel::Channel) { // The other channel: the Channel row's next option, through the panel's own keys.
        const unsigned row = navigator_.row();
        navigator_.reset(ui::ChannelEditor::Channel);
        scopeEditorKeys(Keypad::Right, now);
        if (panel_ != Panel::Channel) return true;
        navigator_.reset(std::min(row, channelEditor_.count() - 1));
        view_.properties(channelEditor_, navigator_);
    } else if (panel_ == Panel::Trigger) {
        triggerMidpoint(now);
        triggerEditor_.begin(data_.scopeRequest().trigger);
        markTriggerEditor();
        view_.properties(triggerEditor_, navigator_);
    }
    return true;
}
void ApplicationController::backPanel() {
    if (panel_ == Panel::Display && !plotControls_.listing && !sectionDirect_) { // A section: back to the list, on its row.
        plotControls_.listing = true;
        openPanel(Panel::Display, ui::DisplayProperties(plotControls_), unsigned(plotControls_.group));
        return;
    }
    const bool child = panel_ == Panel::Display || panel_ == Panel::Measurements || panel_ == Panel::Acquisition ||
                       panel_ == Panel::Decoder;
    if (child && analyzeRow_ != ~0U) { openAnalyze(analyzeRow_); return; }
    // The F4 hold's cursor settings (openShortcut: the section alone, no Analyze under it).
    const bool cursorShortcut = panel_ == Panel::Display && sectionDirect_ && plotControls_.group == plot::Controls::Group::Cursors;
    closePanel();
    if (cursorShortcut) focusCursors();
}
// Back on the waveform from the cursor settings (GitHub #125): the Cursor card selected on the first line
// drawn (Time A, or Level A with Voltage only), so the arrows move it at once; the lines and channel are
// those the settings left. No line to move (both off, X-Y): the focus stays where it was, or leaves a
// Cursor card that has nothing to move (syncCursorFocus).
void ApplicationController::focusCursors() {
    const auto &options = view_.waveform().options();
    if (!plot::CursorControl::available(options)) { syncCursorFocus(); return; }
    cursors_.enter(options.cursors);
    setScopeFocus(plot::Focus::Cursor);
}
void ApplicationController::closePanel() {
    analyzeRow_ = ~0U;
    panel_ = Panel::None;
    dataRefresh_ = true;
    view_.measurement(state_);
}
// One field at a time (PropertyNavigator): a Choice taken, a Toggle switched or a Number finished
// with MENU is Committed for the caller to apply, the panel staying open; a refused choice says why.
ApplicationController::FieldKey ApplicationController::fieldKeys(uint32_t keys, ui::PropertyList &list, uint32_t now) {
    if (!keys) return FieldKey::None;
    using Outcome = ui::PropertyNavigator::Outcome;
    const auto outcome = navigator_.keys(keys, list);
    if (outcome == Outcome::Refused && list.notice()) view_.notify(Tooltip::Unavailable, list.notice(), now);
    if (outcome == Outcome::Back) { backPanel(); return FieldKey::Closed; }
    if (outcome == Outcome::Changed) return FieldKey::Committed;
    if (outcome == Outcome::Activate) return FieldKey::Action;
    view_.properties(list, navigator_);
    return FieldKey::None;
}
// The trigger panel's committed field. Refused (a host holds the record), it shows the trigger in force.
// Its level (a step, 50 %) is set on purpose: the anchor of the following, also as the same code.
void ApplicationController::commitTrigger(uint32_t now, bool level) {
    auto request = data_.scopeRequest();
    const auto previousMode = request.trigger.mode;
    const auto previousEdge = request.trigger.edge;
    request.trigger = triggerEditor_.settings();
    if (request.same(data_.scopeRequest())) { if (level) triggerFollow_.forget(); } // Nothing to apply: set as it is.
    else if (!applyEdited(request, now, level ? LevelIntent::Set : LevelIntent::Follow)) view_.notify(Tooltip::Unavailable, tr(TextId::MsgFinishDataTransferFirst), now);
    const auto &active = data_.scopeRequest().trigger;
    triggerEditor_.begin(active);
    markTriggerEditor();
    view_.properties(triggerEditor_, navigator_);
    if (!prefs_.scopeAdjustmentPopups) return;
    const unsigned row = navigator_.row();
    const auto field = triggerEditor_.field(row);
    if ((field == ui::TriggerEditor::Mode && active.mode != previousMode) ||
        (field == ui::TriggerEditor::Slope && active.edge != previousEdge)) scopeTriggerChoiceAdjustment(row, now);
}
// Its own frame, never panelKeys' (the dispatcher under every panel key).
[[gnu::noinline]] void ApplicationController::triggerKeys(uint32_t keys, uint32_t now, bool fine) {
    auto request = data_.scopeRequest();
    request.trigger = triggerEditor_.settings();
    const auto bounds = triggerBounds(request);
    const bool editing = triggerEditor_.levelRow(navigator_.row()) && navigator_.mode() == ui::PropertyNavigator::Mode::Number;
    const int vertical = (keys & Keypad::Up ? 1 : 0) - (keys & Keypad::Down ? 1 : 0);
    triggerEditor_.levelEdit(bounds, editing && vertical ? std::abs(triggerStep(vertical, fine)) : 1);
    const auto key = fieldKeys(keys, triggerEditor_, now);
    if (key == FieldKey::Action) {
        if (triggerEditor_.field(navigator_.row()) == ui::TriggerEditor::Center) centerTrigger(now);
        else triggerMidpoint(now);
        triggerEditor_.begin(data_.scopeRequest().trigger);
        view_.properties(triggerEditor_, navigator_);
    } else if (key == FieldKey::Committed) {
        commitTrigger(now, triggerEditor_.keysLevel(navigator_.row()));
        return;
    }
    // The draft, a new source or a committed level at either end: the Level row's mark follows.
    if (panel_ == Panel::Trigger && markTriggerEditor()) view_.properties(triggerEditor_, navigator_);
}
// Each short F3 (plan S01): the trigger focus and the next mode, Auto, Normal, Single, Auto; the source
// is in the Trigger menu. In RUN, Single arms one record (as Analyze's Arm Single). Held (HOLD or a
// finished Single), the change is staged for the next capture and the held record stays: only an
// explicit RUN (or Rearm Single) starts it. The level is not touched (LevelIntent::Follow, #26).
void ApplicationController::triggerModeStep(uint32_t now) {
    auto request = data_.scopeRequest();
    const auto previous = request.trigger.mode;
    request.trigger.mode = scope::TriggerMode((unsigned(previous) + 1) % 3);
    plot::XyMode::constrain(view_.waveform().options(), request);
    const ScopeApply mode = data_.scopeHeld() ? ScopeApply::StageIfHeld
                          : request.trigger.mode == scope::TriggerMode::Single ? ScopeApply::Resume : ScopeApply::Configure;
    if (!applyFollowing(request, now, mode)) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgFinishDataTransferFirst), now); return; }
    dataRefresh_ = true;
    const auto active = data_.scopeRequest().trigger.mode;
    if (active != previous && scopeAdjustmentsEnabled())
        scopeChoiceAdjustment(tr(TextId::CardTrigger), tr(ui::TriggerEditor::modeName(active)), now);
}
} // namespace openosc
