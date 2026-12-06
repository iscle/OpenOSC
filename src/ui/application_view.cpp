#include "openosc/ui/application_view.hpp"
#include "openosc/ui/components/scope_styles.hpp"
#include "openosc/acquisition/trigger_level.hpp"
#include <cstdio>
#include <cstring>
#include "openosc/ui/scope/format.hpp"
#include "openosc/ui/scope/tag_digits.hpp"
#include "openosc/ui/components/status_bar_layout.hpp"
#include "openosc/ui/components/status_icons.hpp"
#include <algorithm>

namespace openosc {
namespace {
// The notice: two lines of IBM Plex 12 over the cards, grown upward to the status bar for a longer one.
constexpr int ToastX = 8, ToastWidth = 304, ToastHeight = 40, ToastPadding = 4, ToastBottom = 218;
constexpr int ToastTallest = ToastBottom - ui::StatusBarLayout::Height;
constexpr int AdjustmentWidth = 176, AdjustmentHeight = 54;
constexpr uint32_t AdjustmentDuration = 1250;
}
void ApplicationView::build(const Theme &theme) {
    const auto shell = host_.shell(); // A rebuild: the screen in front, restored below.
    host_.clear(); battery_.clear();
    if (menu_) lv_obj_delete(menu_);
    previewMenuIndex_ = -1;
    menuContent_.reset(); menuRetained_=false; draftPreviewObject_=nullptr; menuUptime_=nullptr; sessionTrendLive_=false;
    if (toast_) lv_obj_delete(toast_);
    keyHints_.clear(); hintsShown_ = {}; hintsAt_ = -1; // A rebuilt screen says its keys again.
    sidePanel_.clear();
    functionList_.clear(); leadNotice_.clear(); switcher_.clear();
    if (adjustment_) lv_obj_delete(adjustment_);
    adjustment_ = adjustmentTitle_ = adjustmentValue_ = nullptr;
    if (generatorIndicator_) lv_obj_delete(generatorIndicator_);
    if (usbIndicator_) lv_obj_delete(usbIndicator_);
    if (fps_) lv_obj_delete(fps_);
    if (trigger_) lv_obj_delete(trigger_);
    if (edge_) lv_obj_delete(edge_);
    if (info_) lv_obj_delete(info_);
    if (infoAlert_) lv_obj_delete(infoAlert_);
    infoAlert_ = nullptr; alertWidth_ = 0;
    if (titleInfo_) lv_obj_delete(titleInfo_);
    if (titleNote_) lv_obj_delete(titleNote_);
    titleInfo_ = titleNote_ = nullptr; titleInfoWidth_ = titleNoteWidth_ = 0;
    if (clock_) lv_obj_delete(clock_);
    bode_.clear();
    bodeHeader_ = false;
    clock_ = nullptr; clockInk_ = 0;
    levelWidth_ = counterWidth_ = infoWidth_ = chipWidth_ = overviewWidth_ = 0;
    channelTagChannel_ = NoTriggerChannel;
    overview_.clear();
    powerHold_.theme(theme);
    theme_ = &theme;
    notice_ = Notice::None;
    auto *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(theme.background), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(theme.foreground), 0);
    lv_obj_set_scrollable(screen, false);
    host_.build(screen, theme);
    applyScopeTheme(false); // The next measurement() activates with it.
    menu_ = lv_obj_create(screen);
    lv_obj_remove_style_all(menu_);
    lv_obj_set_size(menu_, 304, 218);
    lv_obj_set_style_bg_opa(menu_, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(menu_, lv_color_hex(theme.background), 0);
    lv_obj_set_style_border_color(menu_, lv_color_hex(theme.grid), 0);
    lv_obj_set_style_border_width(menu_, 1, 0);
    lv_obj_set_style_radius(menu_, 3, 0);
    lv_obj_set_scrollable(menu_, false);
    lv_obj_set_hidden(menu_, true);
    toast_ = label(screen, "", ToastX, ToastBottom - ToastHeight);
    lv_obj_set_size(toast_, ToastWidth, ToastHeight);
    ui::Elements::overlayPanel(toast_, shown());
    lv_obj_set_style_pad_all(toast_, ToastPadding, 0);
    lv_obj_set_hidden(toast_, true);
    using Layout = ui::StatusBarLayout;
    // The bar's parts (StatusBarLayout), each placed by refreshIndicators() from the texts as written.
    const auto line = [&](uint32_t color) {
        auto *text = label(screen, "", 0, Layout::TextY);
        lv_obj_set_size(text, 1, Layout::Line);
        lv_obj_set_style_text_font(text, font(11), 0);
        lv_obj_set_style_text_color(text, lv_color_hex(color), 0);
        lv_obj_set_hidden(text, true);
        return text;
    };
    generatorIndicator_ = lv_obj_create(screen); // The chip: an outline around a sine and "GEN 1k".
    lv_obj_remove_style_all(generatorIndicator_);
    lv_obj_set_scrollable(generatorIndicator_, false);
    lv_obj_set_pos(generatorIndicator_, 0, Layout::ChipY);
    lv_obj_set_size(generatorIndicator_, 52, Layout::ChipHeight);
    lv_obj_set_style_radius(generatorIndicator_, 2, 0);
    lv_obj_set_style_border_width(generatorIndicator_, 1, 0);
    lv_obj_set_hidden(generatorIndicator_, true);
    {
        static const lv_point_precise_t sine[] = {{0, 3}, {1, 1}, {2, 0}, {3, 0}, {4, 1}, {5, 3}, {6, 5}, {7, 6}, {8, 6}, {9, 5}, {10, 3}};
        auto *wave = lv_line_create(generatorIndicator_);
        lv_line_set_points(wave, sine, sizeof sine / sizeof *sine);
        lv_obj_set_pos(wave, Layout::ChipIconX - 1, 2); // Inside the outline: the chip's rows 3..9.
        lv_obj_set_style_line_width(wave, 1, 0);
        generatorText_ = label(generatorIndicator_, "GEN", Layout::ChipTextX - 1, Layout::TextY - Layout::ChipY - 1);
        lv_obj_set_style_text_font(generatorText_, font(11), 0);
    }
    generatorOn_ = false;
    usbIndicator_ = ui::StatusIcons::usb(screen, Layout::usb(false).x, Layout::IconY, theme.accent);
    lv_obj_set_hidden(usbIndicator_,true); usbConnected_ = false;
    overview_.create(screen, theme);
    overview_.visible(false);
    edge_ = lv_line_create(screen);
    lv_obj_set_pos(edge_, 0, Layout::EdgeY);
    lv_obj_set_style_line_color(edge_,lv_color_hex(theme.muted),0);
    lv_obj_set_style_line_width(edge_,1,0);
    lv_obj_set_hidden(edge_, true);
    clock_ = lv_obj_create(screen); // Nothing of its own but the glyph: no background, no border.
    lv_obj_remove_style_all(clock_);
    lv_obj_set_size(clock_, Layout::ClockWidth, Layout::ClockHeight);
    lv_obj_set_pos(clock_, 0, Layout::ClockY); // Placed by refreshIndicators().
    lv_obj_add_event_cb(clock_, drawClock, LV_EVENT_DRAW_MAIN, this);
    lv_obj_set_hidden(clock_, true);
    bode_.create(screen, theme); // Over the plot, under the toast (raised when shown).
    trigger_ = line(theme.foreground);
    fps_ = line(theme.foreground);
    fpsWanted_ = fpsVisible_ = false;
    info_ = line(theme.foreground);
    paintStatusIndicators();
    battery_.create(screen);
    host_.statusX(Layout::StatusX);
    statusRight_ = -1;
    // Rebuilt under a menu (a theme, a language): the shell in the new theme with the state pill as
    // it was, as measurement() leaves it; the screen itself activates when the menu closes.
    if (!shell.active) return;
    host_.restore(shell);
    paintShell();
    refreshIndicators();
}
void ApplicationView::capture(const scope::FrameView &frame, bool held, unsigned channel, DataStatus health) {
    scope_.update(frame, held, channel, health);
    if (!host_.overlayActive()) overview_.update(host_.waveform().model(), host_.channelView());
    refreshIndicators();
}
void ApplicationView::scopeContext(unsigned channel, plot::Focus focus, bool panReverse, bool math) {
    scope_.context(channel, focus, panReverse, math);
    screenHints();
}
// The hint line at the keys as they stand: redrawn only when its parts, its row or the language
// changed (every pass may give the same hints again). No row for it (Usage tips off, the decoder's
// own layout): hidden.
void ApplicationView::hints(const ui::KeyHints &hints) {
    const int y = host_.hintY();
    if (!menu_ || y < 0 || hints.empty() || !Tooltips::shown(tooltipsHidden_, Tooltip::Usage)) {
        keyHints_.hide(); hintsShown_ = {}; hintsAt_ = -1;
        return;
    }
    bool same = keyHints_.visible() && y == hintsAt_ && hintsRevision_ == i18n::revision() && hints.count == hintsShown_.count;
    for (unsigned i = 0; same && i < hints.count; ++i) {
        const auto &a = hints.parts[i], &b = hintsShown_.parts[i];
        same = a.key == b.key && a.name == b.name && a.action.id == b.action.id && a.action.raw == b.action.raw;
    }
    if (same) return;
    const bool created = !keyHints_.object();
    keyHints_.show(lv_obj_get_parent(menu_), y, hints, ui::KeyHintBar::Colors::of(shown()));
    // Its own row of the screen: under the menu box, the notices and every pop-up, as created.
    if (created && keyHints_.object()) lv_obj_move_to_index(keyHints_.object(), lv_obj_get_index(menu_));
    hintsShown_ = hints; hintsAt_ = y; hintsRevision_ = i18n::revision();
}
// The instrument's own keys: not under a menu, a panel or the Bode plot (they say their own), and
// not while F1-F4 belong to a context on the bare screen (the decoder's table, Remote).
void ApplicationView::screenHints() {
    if (!menu_ || host_.overlayActive() || host_.sidePanelShown() || bodeHeader_) return;
    ui::KeyHints none;
    if (switcher_.visible()) { // The switcher's keys: F1-F4, MODE, and what waiting does.
        ui::KeyHints keys;
        hints(keys.press("F1-F4", TextId::HintOpen).press("MODE", TextId::HintNextFunction).press(tr(TextId::HintWait), TextId::HintOpensHighlighted));
        return;
    }
    if (decoderBar_ && mode_ == MeasurementMode::Oscilloscope) { // The decoder's table: its frames, or one frame's Detail.
        ui::KeyHints keys;
        if (decoderDetail_) keys.upDown(TextId::DecodeDetailHint).leftRight(TextId::HintFrame).press("MENU", TextId::MsgTable);
        else keys.upDown(TextId::HintFrame).leftRight(TextId::HintErrorStep).press("MENU", TextId::HintFrameDetail);
        hints(keys);
        return;
    }
    if (host_.parameters().contextShown()) { hints(none); return; }
    if (mode_ == MeasurementMode::Multimeter && functionList_.visible()) { // The picker's keys (MeterPicker).
        static constexpr const char *names[] = {"F1", "F2", "F3", "F4"};
        const unsigned key = functionList_.key() % 4;
        ui::KeyHints picker;
        picker.press(names[key], TextId::HintNextFunction).upDown(TextId::HintChoose).press("MENU", TextId::HintTakeNow)
              .press(names[key == 3 ? 0 : 3], TextId::HintCancel);
        hints(picker);
        return;
    }
    switch (mode_) {
    case MeasurementMode::Oscilloscope: hints(scope_.keyHints(scopeKeys_)); break;
    case MeasurementMode::Multimeter: hints(meter_.hintsReady() ? meter_.keyHints() : none); break;
    case MeasurementMode::Generator: hints(generator_.keyHints()); break;
    default: break;
    }
}
// A list of rows (ui::PropertyNavigator): what the arrows and MENU do on the selected row now.
void ApplicationView::rowHints(const ui::PropertyList &list, const ui::PropertyNavigator &navigator, bool side) {
    using Mode = ui::PropertyNavigator::Mode;
    ui::KeyHints h;
    const unsigned row = navigator.row();
    const auto kind = row < list.count() ? list.kind(row) : ui::PropertyKind::Info;
    switch (navigator.mode()) {
    case Mode::Choice: h.upDown(TextId::HintOption).press("MENU", TextId::HintTake).press("F4", TextId::Cancel); break;
    case Mode::Number:
        if (row < list.count() && list.digits(row)) h.leftRight(TextId::HintDigit).upDown(TextId::HintValue).press("MENU", TextId::HintKeep);
        else h.leftRight(TextId::HintChange).press("MENU", TextId::HintKeep).press("F4", TextId::Cancel);
        break;
    case Mode::Browse:
        h.upDown(TextId::HintRow);
        if (kind == ui::PropertyKind::Page) h.leftRight(TextId::HintOpen);
        else if (kind == ui::PropertyKind::Toggle || (kind == ui::PropertyKind::Choice && (side || navigator.leftSteps())) ||
                 (kind == ui::PropertyKind::Number && side)) h.leftRight(TextId::HintChange);
        if (kind == ui::PropertyKind::Choice) h.press("MENU", TextId::HintFullList);
        else if (kind == ui::PropertyKind::Number) h.press("MENU", TextId::HintEdit);
        else if (kind == ui::PropertyKind::Action) h.press("MENU", TextId::HintRun);
        else if (kind == ui::PropertyKind::Page) h.press("MENU", TextId::HintOpen);
        break;
    }
    hints(h);
}
// Over the bottom of the screen in front, above the hint line (which says its keys) or, with no
// hint line, above the soft keys; the screen above it stays as it is, live and undimmed.
void ApplicationView::switcher(const ui::Switcher::Data &data) {
    if (!menu_ || !lv_obj_is_hidden(menu_) || host_.sidePanelShown()) return;
    const int below = host_.hintY() >= 0 ? host_.hintY() - 1 : host_.buttonsY();
    const int above = below - ui::Switcher::Height;
    switcher_.show(lv_obj_get_parent(menu_), above >= ui::ScreenLayout::Top ? above : host_.buttonsY() + ui::ScreenLayout::ButtonsHeight, data,
                   ui::Switcher::Colors::of(shown()));
    if (toastShowing()) lv_obj_move_foreground(toast_); // A notice stays in front.
    screenHints();
}
void ApplicationView::dismissSwitcher() {
    if (!switcher_.visible()) return;
    switcher_.hide();
    screenHints(); // The screen's own keys again.
}
// The bar's two flows (StatusBarLayout) from the texts as written: the right one first (it never
// gives way), then the left one after the pill, each part only where it fits whole and none after
// one that did not. LVGL is touched only where a place or a visibility changed.
void ApplicationView::refreshIndicators() {
    using Layout = ui::StatusBarLayout;
    if (!trigger_ || !fps_ || !edge_ || !clock_ || !info_ || !overview_.root()) return; // Not built yet.
    statusRight_ = host_.statusRight();
    overviewWidth_ = int16_t(overview_.width());
    const auto place = [&](lv_obj_t *object, int x, bool visible) {
        if (visible && lv_obj_get_x(object) != x) lv_obj_set_x(object, x);
        if (lv_obj_is_hidden(object) != visible) return;
        lv_obj_set_hidden(object, !visible);
        if (visible) raiseStatusIndicator(object);
    };
    // Under a menu's title the bar is the menu's: none of the screen's own parts.
    const bool titled = host_.titled();
    const bool scope = mode_ == MeasurementMode::Oscilloscope && !bodeHeader_ && !titled && !decoderBar_, textBattery = battery_.text();
    place(usbIndicator_, Layout::usb(textBattery).x, usbConnected_);
    int right = Layout::right(textBattery);
    const bool clock = clockEnabled_ && mode_ == MeasurementMode::Oscilloscope && !titled && ui::ProfileGlyph::shown(clockMode_);
    place(clock_, right - Layout::ClockWidth, clock);
    if (clock) right -= Layout::ClockWidth + Layout::ClockGap;
    place(generatorIndicator_, right - chipWidth_, generatorOn_);
    if (generatorOn_) right -= chipWidth_ + Layout::ChipGap;
    if (titleNote_) {
        const bool note = titled && titleNoteWidth_;
        place(titleNote_, right - titleNoteWidth_, note);
        if (note) right -= titleNoteWidth_ + Layout::RightGap;
    }
    int x = statusRight_ + Layout::PillGap;
    bool room = true;
    const auto take = [&](bool wanted, int width) {
        if (!wanted) return -1;
        if (!room || x + width > right) { room = false; return -1; }
        const int at = x;
        x += width + Layout::Gap;
        return at;
    };
    int at = take(scope && levelWidth_, Layout::EdgeWidth + Layout::EdgeGap + levelWidth_);
    place(edge_, at, at >= 0);
    place(trigger_, at + Layout::EdgeWidth + Layout::EdgeGap, at >= 0);
    at = take(fpsWanted_ && !bodeHeader_ && !titled && counterWidth_, counterWidth_);
    fpsVisible_ = at >= 0;
    place(fps_, at, at >= 0);
    at = take(scope, overviewWidth_);
    if (at >= 0) overview_.x(at);
    overview_.visible(at >= 0);
    // Any other screen: its one line, cut at the right flow.
    // Any other screen: its alert part first, whole or not at all, then its one line, cut at the right flow.
    if (infoAlert_) {
        at = take(!scope && !titled && alertWidth_, alertWidth_);
        place(infoAlert_, at, at >= 0);
    }
    if (titleInfo_) {
        const bool info = titled && titleInfoWidth_ && right - x >= 24;
        if (info) lv_obj_set_width(titleInfo_, std::min<int>(titleInfoWidth_, right - x));
        place(titleInfo_, x, info);
    }
    const bool info = !scope && !titled && infoWidth_ && room && right - x >= 24;
    if (info) lv_obj_set_width(info_, std::min<int>(infoWidth_, right - x));
    place(info_, x, info);
}
// The tick before "Saved": drawn, the fonts carry none.
void ApplicationView::drawBarNote(lv_event_t *event) {
    const auto &self = *static_cast<ApplicationView *>(lv_event_get_user_data(event));
    if (self.barNote_ != BarNote::Saved) return;
    lv_area_t area;
    lv_obj_get_coords(self.titleNote_, &area);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_obj_get_style_text_color(self.titleNote_, LV_PART_MAIN);
    line.width = 2;
    const auto stroke = [&](int x1, int y1, int x2, int y2) {
        line.p1.x = area.x1 + x1; line.p1.y = area.y1 + y1; line.p2.x = area.x1 + x2; line.p2.y = area.y1 + y2;
        lv_draw_line(lv_event_get_layer(event), &line);
    };
    stroke(1, 7, 3, 9);
    stroke(3, 9, 8, 4);
}
void ApplicationView::barTitle(ui::TextRef pill, const char *info, BarNote note) {
    using Layout = ui::StatusBarLayout;
    const auto line = [&](lv_obj_t *&label) {
        if (label) return;
        label = ui::Elements::label(lv_screen_active(), "", 0, Layout::TextY);
        lv_obj_set_style_text_font(label, ui::Elements::font(11), 0);
        lv_obj_set_size(label, 1, Layout::Line);
        lv_obj_set_hidden(label, true);
    };
    line(titleInfo_);
    host_.title(pill);
    if (ui::Elements::setText(titleInfo_, info ? info : "")) titleInfoWidth_ = int16_t(ui::Elements::textWidth(lv_label_get_text(titleInfo_), 11));
    if (note != BarNote::None && !titleNote_) {
        line(titleNote_);
        lv_obj_add_event_cb(titleNote_, drawBarNote, LV_EVENT_DRAW_POST, this);
    }
    if (titleNote_) {
        constexpr int Tick = 11; // The tick's room before "Saved".
        const char *text = note == BarNote::None ? "" : tr(note == BarNote::Saved ? TextId::SettingsSaved : TextId::SettingsUnsavedMark);
        ui::Elements::setText(titleNote_, text);
        const int pad = note == BarNote::Saved ? Tick : 0;
        lv_obj_set_style_pad_left(titleNote_, pad, 0);
        titleNoteWidth_ = int16_t(text[0] ? ui::Elements::textWidth(text, 11) + pad : 0);
        lv_obj_set_width(titleNote_, std::max<int>(1, titleNoteWidth_));
        ui::TextDiagnostics::drawn("StatusBar.note", text, ui::Elements::font(11), 90);
        if (note != barNote_) lv_obj_invalidate(titleNote_);
    }
    barNote_ = note;
    paintStatusIndicators();
    refreshIndicators();
}
void ApplicationView::barUntitle() {
    uptimeTitled_ = false;
    if (!host_.titled()) return;
    host_.untitle();
    refreshIndicators();
}
void ApplicationView::statusInfo(const char *text, const char *alert) {
    if (!info_) return;
    bool changed = ui::Elements::setText(info_, text ? text : "");
    if (alert && *alert && !infoAlert_) { // With the first alert part: most screens never have one.
        infoAlert_ = ui::Elements::label(lv_screen_active(), "", 0, ui::StatusBarLayout::TextY);
        lv_obj_set_style_text_font(infoAlert_, ui::Elements::font(11), 0);
        lv_obj_set_hidden(infoAlert_, true);
        paintStatusIndicators();
    }
    if (infoAlert_ && ui::Elements::setText(infoAlert_, alert ? alert : "")) {
        alertWidth_ = int16_t(ui::Elements::textWidth(lv_label_get_text(infoAlert_), 11));
        lv_obj_set_size(infoAlert_, std::max<int>(1, alertWidth_), ui::StatusBarLayout::Line);
        changed = true;
    }
    if (!changed) return;
    infoWidth_ = int16_t(ui::Elements::textWidth(lv_label_get_text(info_), 11));
    refreshIndicators();
}
void ApplicationView::raiseStatusIndicator(lv_obj_t *indicator) {
    if (previewMenuIndex_ < 0) lv_obj_move_foreground(indicator);
}
// Its ink on the bar as shown (the Scope's look, light or dark); invalidated only when it changes.
void ApplicationView::paintClock() {
    if (!clock_) return;
    const auto &t = shown();
    const uint32_t ink = ui::ProfileGlyph::color(clockMode_, t.background, t.muted);
    if (ink == clockInk_) return;
    clockInk_ = ink;
    lv_obj_invalidate(clock_);
}
void ApplicationView::clockProfile(bool enabled, uint32_t mode) {
    if (!ui::ProfileGlyph::shown(mode)) mode = RunModeCount;
    if (enabled == clockEnabled_ && mode == clockMode_) return; // Each display pass: nothing to do.
    const bool letter = mode != clockMode_;
    clockEnabled_ = enabled; clockMode_ = mode;
    if (letter && clock_) lv_obj_invalidate(clock_);
    paintClock();
    refreshIndicators();
}
void ApplicationView::drawClock(lv_event_t *event) {
    auto &self = *static_cast<ApplicationView *>(lv_event_get_user_data(event));
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(self.clock_, &area);
    lv_draw_rect_dsc_t ink;
    lv_draw_rect_dsc_init(&ink);
    ink.bg_color = lv_color_hex(self.clockInk_);
    using Glyph = ui::ProfileGlyph;
    for (int y = 0; y < Glyph::Height; ++y)
        for (int x = 0; x < Glyph::Width;) {
            if (!Glyph::ink(self.clockMode_, x, y)) { ++x; continue; }
            const int start = x;
            while (x < Glyph::Width && Glyph::ink(self.clockMode_, x, y)) ++x;
            lv_area_t run = {lv_coord_t(area.x1 + start), lv_coord_t(area.y1 + y), lv_coord_t(area.x1 + x - 1), lv_coord_t(area.y1 + y)};
            lv_draw_rect(layer, &ink, &run);
        }
}
void ApplicationView::decoder(bool shown, decoding::View view) {
    host_.decoder(shown, view); // The same state: nothing.
    const bool own = shown && view != decoding::View::Annotations && mode_ == MeasurementMode::Oscilloscope;
    if (own != decoderBar_) {
        decoderBar_ = own;
        if (!own) statusInfo("");
        refreshIndicators();
    }
    screenHints();
}
void ApplicationView::decoderResults(const ui::DecodeTable::Content &table, const char *info, const decoding::ResultSet *traced) {
    auto &t = host_.decodeTable();
    if (t.visible()) t.show(table);
    if (decoderBar_) statusInfo(info);
    if (decoderBar_ && table.detail != decoderDetail_) { decoderDetail_ = table.detail; screenHints(); }
    auto &strip = host_.decodeStrip();
    if (strip.visible()) strip.show(traced, table.sets, table.revision, host_.waveform().model().viewport());
}
void ApplicationView::batteryDisplay(uint32_t mode) {
    battery_.display(mode);
    refreshIndicators();
}
// The trigger's edge glyph and level in its source's colour (the Scope look's Trigger role).
void ApplicationView::refreshTriggerColors(unsigned channel) {
    if (!trigger_ || !edge_ || channel >= NoTriggerChannel) return;
    const uint32_t color = scopeLook_.trigger(host_.channelView().slot(channel) ? scopeTheme_.channel2 : scopeTheme_.channel1);
    channelTagChannel_ = channel;
    ui::Elements::textColor(trigger_, color);
    lv_obj_set_style_line_color(edge_, lv_color_hex(color), 0);
}
void ApplicationView::scopeTrigger(const scope::TriggerSettings &trigger, const scope::ChannelMetadata &channel) {
    const auto threshold = trigger.comparatorLevel();
    char level[24];
    if (!channel.calibrated || !channel.probeDenominator ||
        !plot::Format::quantity(scope::TriggerLevel::shownVolts(threshold, channel), "V", level, sizeof level, 3))
        std::snprintf(level, sizeof level, "%d", threshold);
    if (!trigger_ || !edge_) return;
    scope_.triggerType(trigger.type);
    refreshTriggerColors(unsigned(trigger.channel));
    static const lv_point_precise_t rising[] = {{0, 8}, {4, 8}, {4, 1}, {8, 1}}, falling[] = {{0, 1}, {4, 1}, {4, 8}, {8, 8}};
    const auto *points = trigger.comparatorEdge() == scope::Edge::Rising ? rising : falling;
    if (lv_line_get_points(edge_) != points) lv_line_set_points(edge_, points, 4);
    if (!ui::Elements::setText(trigger_, level)) return;
    levelWidth_ = int16_t(ui::Elements::textWidth(level, 11));
    lv_obj_set_width(trigger_, levelWidth_);
    refreshIndicators();
}
void ApplicationView::fps(bool visible, uint32_t value) {
    char text[20]; std::snprintf(text,sizeof text,"%lu fps",static_cast<unsigned long>(value));
    counter(visible, text);
}
void ApplicationView::counter(bool visible, const char *text) {
    const bool changed = fps_ && visible && ui::Elements::setText(fps_, text);
    if (changed) { counterWidth_ = int16_t(ui::Elements::textWidth(text, 11)); lv_obj_set_width(fps_, counterWidth_); }
    if (!changed && visible == fpsWanted_) return;
    fpsWanted_ = visible;
    refreshIndicators(); // Its width or its being there changed: the flow after it moves.
}
void ApplicationView::multimeter(const dmm::Result &result, bool held, DataStatus status, const ui::MeterContext &context) {
    const auto previous = meter_.paletteScheme();
    meter_.update(result, held, status, context);
    if (meter_.paletteScheme() != previous) paintStatusIndicators();
    meterInfo();
    screenHints(); // What its keys do may have changed (the display, a manual range).
}
// After the DMM's pill: while a log records "REC 00:12:41" in the alert colour and "1 s, 761 rows"
// (the per-reading CSV alone: "REC"), else the readings a second.
void ApplicationView::meterInfo() {
    char text[48] = "", alert[32] = "";
    const auto &log = meter_.log();
    if (meter_.recording() && log.session) {
        char time[16], rows[12], interval[12];
        std::snprintf(time, sizeof time, "%02u:%02u:%02u", unsigned(log.seconds / 3600), unsigned(log.seconds / 60 % 60), unsigned(log.seconds % 60));
        i18n::format<TextId::TrendRecording>(alert, sizeof alert, time);
        std::snprintf(rows, sizeof rows, "%u", unsigned(log.rows));
        if (log.intervalS) {
            ui::MeterTrend::spanText(log.intervalS, interval, sizeof interval); // "-1 s": its sign is not the interval's.
            i18n::format<TextId::TrendLogRows>(text, sizeof text, interval + 1, rows);
        } else i18n::format<TextId::TrendLogEvents>(text, sizeof text, rows);
    } else {
        if (meter_.recording()) std::snprintf(alert, sizeof alert, "REC");
        if (meter_.rate()) i18n::format<TextId::MeterRate>(text, sizeof text, i18n::Integer(long(meter_.rate())));
    }
    statusInfo(text, alert);
}
void ApplicationView::generatorFrequency(const ui::FrequencyEditor &editor) {
    const bool samples = generator_.frequency().samples();
    generator_.frequency(editor);
    if (samples != editor.samples() && mode_ == MeasurementMode::Generator) screenHints(); // F2's units.
}
void ApplicationView::generator(const generator::Snapshot &snapshot) {
    generator_.update(snapshot);
    screenHints();
}
void ApplicationView::scopeAppearance(const ScopeAppearance &appearance) {
    if (!appearance.valid() || appearance == scopeAppearance_) return;
    dismissAdjustment();
    scopeAppearance_ = appearance;
    if (!theme_) return;
    applyScopeTheme(true);
    paintShell();
}
void ApplicationView::paintShell() {
    const auto &t = shown();
    auto *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(t.background), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(t.foreground), 0);
    lv_obj_set_style_bg_color(menu_, lv_color_hex(t.background), 0);
    lv_obj_set_style_border_color(menu_, lv_color_hex(t.grid), 0);
    ui::Elements::overlayPanel(toast_, t);
    paintStatusIndicators();
    refreshTriggerColors(channelTagChannel_);
    overview_.palette(t);
    bode_.colors(t);
    keyHints_.colors(ui::KeyHintBar::Colors::of(t));
    if (auto *note = host_.panelNote()) ui::Elements::textColor(note, t.muted);
    paintClock();
}
void ApplicationView::paintStatusIndicators() {
    const auto &theme = shown();
    uint32_t muted = theme.foreground, usb = theme.accent, generator = theme.generator;
    uint32_t alert = 0xef4444, bar = theme.panel, ink = theme.foreground; // The alert pill's red, as a text.
    if (mode_ == MeasurementMode::Multimeter && ui::MeterStyles::colorsShell(meter_.paletteScheme())) {
        const auto &palette = meter_.look().palette;
        alert = palette.alert; bar = palette.background; ink = palette.ink;
        host_.chromeBackground(palette.background);
        muted = palette.muted;
        usb = palette.accent;
        generator = palette.needle;
        battery_.colors(palette.muted, palette.accent, palette.alert);
    } else {
        if (mode_ == MeasurementMode::Multimeter) host_.chromeBackground(theme.panel);
        battery_.colors();
    }
    lv_obj_set_style_image_recolor(usbIndicator_, lv_color_hex(usb), 0);
    lv_obj_set_style_border_color(generatorIndicator_, lv_color_hex(generator), 0);
    lv_obj_set_style_line_color(lv_obj_get_child(generatorIndicator_, 0), lv_color_hex(generator), 0);
    ui::Elements::textColor(generatorText_, generator);
    ui::Elements::textColor(fps_, muted);
    ui::Elements::textColor(info_, muted);
    // A text of the bar in a state's colour: towards the ink until it reads there (4.5:1), keeping its hue.
    const auto readable = [&](uint32_t color) {
        uint32_t shown = color;
        for (unsigned step = 1; step <= 8 && ui::ParameterBar::contrast(shown, bar) < 4.5f; ++step)
            shown = lv_color_to_u32(lv_color_mix(lv_color_hex(ink), lv_color_hex(color), uint8_t(step * 255 / 8))) & 0xffffff;
        return shown;
    };
    if (titleInfo_) ui::Elements::textColor(titleInfo_, muted);
    if (titleNote_) ui::Elements::textColor(titleNote_, readable(barNote_ == BarNote::Saved ? 0x22c55e : barNote_ == BarNote::Problem ? alert : 0xfbbf24));
    if (infoAlert_) { // Towards the ink until it reads on the bar (4.5:1), keeping its hue.
        uint32_t shown = alert;
        for (unsigned step = 1; step <= 8 && ui::ParameterBar::contrast(shown, bar) < 4.5f; ++step)
            shown = lv_color_to_u32(lv_color_mix(lv_color_hex(ink), lv_color_hex(alert), uint8_t(step * 255 / 8))) & 0xffffff;
        ui::Elements::textColor(infoAlert_, shown);
    }
}
// The Scope's theme: the base theme under the appearance's look (ScopeStyles); the host repaints the
// Scope with it when it shows, nothing is rebuilt.
void ApplicationView::applyScopeTheme(bool apply) {
    scopeLook_ = ui::ScopeStyles::look(*theme_, scopeAppearance_);
    ui::ScopeStyles::effective(*theme_, scopeLook_, scopeTheme_);
    host_.scopeTheme(&scopeTheme_, &scopeLook_, apply);
}
void ApplicationView::measurement(const ApplicationState &state) {
    if (unsigned(state.mode) >= InstrumentModeCount) return;
    dismissAdjustment();
    functionList_.hide(); host_.meterCards().none(); // The picker is its screen's alone.
    dismissSwitcher(); // Whoever changed the screen shows it again after this.
    dismissLeadNotice();
    sidePanel_.hide();
    barUntitle();
    if (state.mode != mode_) { statusInfo(""); decoderBar_ = false; } // Another instrument says its own.
    numberRow_ = -1; // No edit outlives its menu.
    mode_ = state.mode;
    menuUptime_ = nullptr;
    restoreMenuOrder();
    lv_obj_set_hidden(menu_, true);
    bode_.hide();
    bodeHeader_ = false;
    host_.activate(state.mode);
    paintShell(); // The Scope's appearance or the base theme, by the screen in front.
    ui::InstrumentScreen *screens[] = {&scope_, &meter_, &generator_};
    screens[unsigned(state.mode)]->activate(state);
    // The generator says which output it drives; the DMM and the others set their own line later.
    if (state.mode == MeasurementMode::Generator) statusInfo(tr(OPENOSC_BOARD == 706 ? TextId::GeneratorInfoModule : TextId::GeneratorInfoDac));
    refreshIndicators();
    screenHints(); // This screen's keys again (another screen, or back from a panel).
}
void ApplicationView::bodePlot(const ui::BodeViewData &data) {
    dismissAdjustment();
    keyHints_.hide(); // The plot's keys are its cards'.
    sidePanel_.hide();
    host_.overlay(true);
    barUntitle();
    menuUptime_ = nullptr;
    restoreMenuOrder();
    lv_obj_set_hidden(menu_, true);
    if (!bodeHeader_) {
        bodeHeader_ = true;
        host_.status("BODE", ui::StatusTone::Neutral);
        refreshIndicators();
    }
    bode_.show(data);
    if (toastShowing()) lv_obj_move_foreground(toast_); // A notice stays over the plot.
}
void ApplicationView::generatorActive(bool enabled, double hertz) {
    // "GEN 1k": three significant digits at most, as the chip has room for.
    char text[16] = "GEN";
    if (enabled && hertz > 0) {
        const char *unit = hertz >= 1e6 ? "M" : hertz >= 1e3 ? "k" : "";
        const double scaled = hertz >= 1e6 ? hertz / 1e6 : hertz >= 1e3 ? hertz / 1e3 : hertz;
        std::snprintf(text, sizeof text, "GEN %.3g%s", scaled, unit);
    }
    const bool renamed = enabled && generatorText_ && ui::Elements::setText(generatorText_, text);
    if (renamed || !chipWidth_) {
        chipWidth_ = int16_t(ui::StatusBarLayout::ChipTextX + ui::Elements::textWidth(text, 11) + ui::StatusBarLayout::ChipPadding);
        lv_obj_set_width(generatorIndicator_, chipWidth_);
    }
    if (generatorOn_ == enabled && !renamed) return;
    generatorOn_ = enabled;
    refreshIndicators();
}
void ApplicationView::usbConnected(bool connected) {
    if (usbConnected_ == connected) return;
    usbConnected_ = connected;
    refreshIndicators();
}
void ApplicationView::notify(Tooltip kind, const char *text, uint32_t now, Notice notice) {
    if (!Tooltips::shown(tooltipsHidden_, kind)) return; // Before LVGL: a hidden kind costs nothing.
    const uint32_t current=lv_tick_get();
    if (int32_t(current-now)>0) now=current; // A file operation may have outlived the caller's tick.
    { // Two lines wrapped in IBM Plex 12, else in the condensed 11; a longer message grows the notice
        // upward to the status bar (12, then 11). A message is never cut; one taller still is reported.
        const int inset = ToastPadding + lv_obj_get_style_border_width(toast_, LV_PART_MAIN); // Each side of the text.
        const int Width = ToastWidth - 2 * inset;
        const auto candidates = ui::TextCandidates::of(text);
        auto policy = ui::TextPolicy::faces(font(12), font(11));
        policy.wrap = policy.critical = true;
        int box = ToastHeight - 2 * inset;
        auto choice = ui::TextFit::choose(candidates, policy, Width, box);
        if (!choice.fits()) choice = ui::TextFit::choose(candidates, policy, Width, box = ToastTallest - 2 * inset);
        ui::TextDiagnostics::report("Notice", candidates, policy, choice, Width, box);
        ui::TextFit::apply(toast_, choice);
        const int height = std::max(ToastHeight, std::min(ToastTallest, choice.height + 2 * inset));
        lv_obj_set_size(toast_, ToastWidth, height);
        lv_obj_set_pos(toast_, ToastX, ToastBottom - height);
    }
    lv_obj_set_hidden(toast_, false);
    lv_obj_move_foreground(toast_);
    toastUntil_ = now + 3000;
    notice_ = notice;
    noticeKind_ = kind;
}
void ApplicationView::channelView(const plot::ChannelView &view) {
    if (view == host_.channelView()) return;
    if (!menu_ || mode_ != MeasurementMode::Oscilloscope) {
        host_.channelView(view);
        return;
    }
    scope_.channelView(view);
    refreshTriggerColors(channelTagChannel_);
    if (!host_.overlayActive()) overview_.update(host_.waveform().model(), view);
}
void ApplicationView::tooltips(uint8_t hidden) {
    tooltipsHidden_ = hidden;
    if (!Tooltips::shown(hidden, Tooltip::Advisory)) dismissLeadNotice();
    // Usage tips: the hint line's row is reserved, or the screens take its rows back.
    const bool row = Tooltips::shown(hidden, Tooltip::Usage);
    if (row != host_.hintRow()) {
        host_.hintRow(row);
        if (menu_ && mode_ == MeasurementMode::Multimeter && !host_.overlayActive()) meter_.arrangement(meter_.digitalArrangement(), meter_.analogArrangement(), true);
        hintsAt_ = -1;
        screenHints();
    }
    if (toastShowing() && !Tooltips::shown(hidden, noticeKind_)) dismissNotice(notice_);
}
void ApplicationView::dismissNotice(Notice kind) {
    if (!toastShowing() || notice_ != kind) return;
    lv_obj_set_hidden(toast_, true);
    notice_ = Notice::None;
}
bool ApplicationView::showAdjustment(const char *title, const char *value, uint32_t now, bool editor) {
    if (!menu_) return false;
    lv_area_t area;
    if (editor && host_.sidePanelShown()) area = host_.waveform().plotArea(); // Over the live trace, beside the panel.
    else if (editor) {
        if (mode_ != MeasurementMode::Oscilloscope || lv_obj_is_hidden(menu_)) return false;
        area = {8, MenuTop, 311, MenuTop + MenuHeight - 1};
    } else if (mode_ == MeasurementMode::Oscilloscope) {
        if (!host_.traceDrawn()) return false;
        area = host_.waveform().plotArea();
    } else if (mode_ == MeasurementMode::Multimeter && !host_.overlayActive()) {
        using Layout = ui::ScreenLayout;
        area = {Layout::ButtonsX, Layout::Top, Layout::ButtonsX + Layout::ButtonsWidth - 1, Layout::MenuKeysY - 1};
    } else return false;
    const int narrowest = editor && host_.sidePanelShown() ? 120 : AdjustmentWidth; // The plot beside a side panel.
    if (lv_area_get_width(&area) < narrowest || lv_area_get_height(&area) < AdjustmentHeight) return false;
    dismissMeterPicker(); // One pop-up at a time.
    if (!adjustment_) {
        adjustment_ = lv_obj_create(lv_obj_get_parent(menu_));
        lv_obj_remove_style_all(adjustment_);
        lv_obj_set_clickable(adjustment_, false);
        lv_obj_set_scrollable(adjustment_, false);
        lv_obj_set_hidden(adjustment_, true);
        adjustmentTitle_ = label(adjustment_, "", 6, 3);
        adjustmentValue_ = label(adjustment_, "", 6, 18);
        lv_obj_set_style_text_align(adjustmentTitle_, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_align(adjustmentValue_, LV_TEXT_ALIGN_CENTER, 0);
    }
    if (lv_obj_is_hidden(adjustment_)) {
        ui::Elements::overlayPanel(adjustment_, shown());
        lv_obj_set_style_bg_opa(adjustment_, LV_OPA_80, 0);
        lv_obj_set_style_radius(adjustment_, 5, 0);
        ui::Elements::textColor(adjustmentTitle_, shown().accent);
        ui::Elements::textColor(adjustmentValue_, shown().foreground);
    }
    constexpr int Padding = 14;
    const int titleWidth = ui::Elements::textWidth(title, 12), valueWidth = ui::Elements::textWidth(value, 24);
    const int widest = std::min<int>(lv_area_get_width(&area), 236);
    const int width = std::clamp(std::max(titleWidth, valueWidth) + Padding, std::min(AdjustmentWidth, widest), widest);
    lv_obj_set_size(adjustment_, width, AdjustmentHeight);
    lv_obj_set_width(adjustmentTitle_, width - Padding);
    lv_obj_set_width(adjustmentValue_, width - Padding);
    unsigned valueSize = 24;
    if (valueWidth > width - Padding) valueSize = ui::Elements::textWidth(value, 14) > width - Padding ? 12 : 14;
    const auto *face = font(valueSize);
    if (lv_obj_get_style_text_font(adjustmentValue_, LV_PART_MAIN) != face)
        lv_obj_set_style_text_font(adjustmentValue_, face, 0);
    lv_obj_set_pos(adjustment_, (area.x1 + area.x2 + 1 - width) / 2,
                   (area.y1 + area.y2 + 1 - AdjustmentHeight) / 2);
    ui::Elements::setText(adjustmentTitle_, title);
    ui::Elements::setText(adjustmentValue_, value);
    lv_obj_set_hidden(adjustment_, false);
    lv_obj_move_foreground(adjustment_);
    adjustmentEditor_ = editor;
    adjustmentUntil_ = now + AdjustmentDuration;
    return true;
}
void ApplicationView::dismissAdjustment() {
    if (adjustment_) lv_obj_set_hidden(adjustment_, true);
}
bool ApplicationView::meterPicker(unsigned key, unsigned selected, bool currentInput, bool fahrenheit, uint32_t since, uint32_t takeMs) {
    if (!menu_ || mode_ != MeasurementMode::Multimeter || host_.overlayActive() || host_.parameters().contextShown() || !lv_obj_is_hidden(menu_)) {
        dismissMeterPicker();
        return false;
    }
    auto *card = host_.parameters().card(key);
    if (!card) return false;
    lv_obj_update_layout(card);
    lv_area_t area;
    lv_obj_get_coords(card, &area);
    // The card as the keys' bar shows it (on the bottom edge it reaches past the screen); the list
    // ends above the hint line, which names its keys.
    area.y1 = lv_coord_t(host_.buttonsY()); area.y2 = lv_coord_t(area.y1 + ui::ScreenLayout::ButtonsHeight - 1);
    const int hintY = host_.hintY(), above = hintY >= 0 && hintY < area.y1 ? hintY - 1 : area.y1;
    if (!functionList_.show(lv_obj_get_parent(menu_), area, ui::ScreenLayout::Top, above, ui::ScreenLayout::Bottom, meterDigits(), key, selected, currentInput, fahrenheit,
                            ui::FunctionList::Colors::of(shown()))) {
        dismissMeterPicker();
        return false;
    }
    dismissAdjustment(); // One pop-up at a time.
    dismissLeadNotice();
    pickerSince_ = since; pickerTakeMs_ = takeMs ? takeMs : 1;
    functionList_.remaining(1000);
    host_.meterCards().candidate(key, functionList_.entry(selected));
    screenHints(); // The picker's keys.
    if (toastShowing()) lv_obj_move_foreground(toast_); // A notice stays in front.
    return true;
}
lv_area_t ApplicationView::meterDigits() {
    auto *reading = host_.elements().get(ElementId::Reading);
    lv_area_t box{0, 0, -1, -1};
    if (mode_ != MeasurementMode::Multimeter || lv_obj_is_hidden(reading)) return box;
    lv_obj_update_layout(reading);
    lv_obj_get_coords(reading, &box);
    const auto *face = lv_obj_get_style_text_font(reading, LV_PART_MAIN);
    const int width = ui::TextFit::width(lv_label_get_text(reading), face);
    const auto align = lv_obj_get_style_text_align(reading, LV_PART_MAIN);
    if (align == LV_TEXT_ALIGN_RIGHT) box.x1 = lv_coord_t(box.x2 - width + 1);
    else if (align == LV_TEXT_ALIGN_CENTER) { box.x1 = lv_coord_t(box.x1 + (lv_area_get_width(&box) - width) / 2); box.x2 = lv_coord_t(box.x1 + width - 1); }
    else box.x2 = lv_coord_t(box.x1 + width - 1);
    box.y2 = lv_coord_t(std::min<int>(box.y2, box.y1 + lv_font_get_line_height(face) - face->base_line - 1));
    return box;
}
void ApplicationView::dismissMeterPicker() {
    if (!functionList_.visible() && !host_.meterCards().candidateShown()) return;
    functionList_.hide();
    host_.meterCards().none();
    screenHints();
}
bool ApplicationView::leadNotice(dmm::Function from, dmm::Function to, uint32_t now) {
    if (!menu_ || !Tooltips::shown(tooltipsHidden_, Tooltip::Advisory) || mode_ != MeasurementMode::Multimeter ||
        host_.overlayActive() || host_.parameters().contextShown() || !ui::LeadNotice::needed(from, to)) return false;
    const uint32_t current = lv_tick_get();
    if (int32_t(current - now) > 0) now = current; // As notify(): the caller's tick may be old.
    // Between the status bar and the keys, wherever they stand, and clear of the function sign.
    using Layout = ui::ScreenLayout;
    const int keys = host_.buttonsY();
    const bool below = keys - Layout::Top < Layout::Bottom - (keys + Layout::ButtonsHeight); // The keys at the top: under them.
    const int top = below ? keys + Layout::ButtonsHeight + 2 : Layout::Top + 1, bottom = below ? Layout::Bottom - 1 : keys - 2;
    lv_area_t sign{0, 0, -1, -1};
    if (auto *icon = host_.functionIcon().object()) { lv_obj_update_layout(icon); lv_obj_get_coords(icon, &sign); }
    // Above the hint line too: the keys' own row is never covered.
    const int hintY = host_.hintY(), under = !below && hintY >= 0 && hintY < keys ? hintY - 1 : bottom;
    if (!leadNotice_.show(lv_obj_get_parent(menu_), from, to, shown(), meter_.look().palette.alert, top, under, sign)) return false;
    dismissAdjustment(); dismissMeterPicker(); // The notice takes the list's place (and its rows).
    leadNoticeUntil_ = now + LeadNoticeMs;
    if (toastShowing()) lv_obj_move_foreground(toast_); // A notice of another kind stays in front.
    return true;
}
void ApplicationView::service(uint32_t now) {
    host_.waveform().service(now);
    // The overview follows the projection itself, so HOLD pan and zoom move it without a new frame.
    if (mode_ == MeasurementMode::Oscilloscope && !host_.overlayActive()) overview_.update(host_.waveform().model(), host_.channelView());
    // Also catches states set by the screens, and a record of another depth.
    if (statusRight_ != host_.statusRight() || overviewWidth_ != overview_.width()) refreshIndicators();
    screenHints(); // They follow whatever the screen's keys do now (compared, redrawn only on a change).
    if (adjustment_ && !lv_obj_is_hidden(adjustment_)) {
        const bool covered = adjustmentEditor_ ? lv_obj_is_hidden(menu_) && !host_.sidePanelShown() :
            mode_ == MeasurementMode::Oscilloscope ? !host_.traceDrawn() : host_.overlayActive();
        if (covered || int32_t(now - adjustmentUntil_) >= 0) dismissAdjustment();
    }
    // The picker: gone under a menu, a context's keys or another screen; else its countdown runs out.
    if (functionList_.visible() || host_.meterCards().candidateShown()) {
        if (mode_ != MeasurementMode::Multimeter || host_.overlayActive() || host_.parameters().contextShown()) dismissMeterPicker();
        else {
            const uint32_t elapsed = uint32_t(now - pickerSince_);
            functionList_.remaining(int32_t(elapsed) <= 0 ? 1000 : elapsed >= pickerTakeMs_ ? 0 : 1000 - elapsed * 1000 / pickerTakeMs_);
        }
    }
    // The lead notice goes after its time, under a menu or a context's keys, or when the keys moved.
    if (leadNotice_.visible() && (int32_t(now - leadNoticeUntil_) >= 0 || mode_ != MeasurementMode::Multimeter ||
                                  host_.overlayActive() || host_.parameters().contextShown())) dismissLeadNotice();
    if (switcher_.visible() && (!lv_obj_is_hidden(menu_) || host_.sidePanelShown())) dismissSwitcher();
    // Panels that refresh themselves must not bury a message the user has yet to read.
    if (toastShowing() && lv_obj_get_index(toast_)+1!=int32_t(lv_obj_get_child_count(lv_obj_get_parent(toast_))))
        lv_obj_move_foreground(toast_);
    if (toastShowing() && int32_t(now - toastUntil_) >= 0) dismissNotice(notice_);
}
} // namespace openosc
