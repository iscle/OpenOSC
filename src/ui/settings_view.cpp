#include "openosc/ui/application_view.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include <cstdio>
#include <cstring>

namespace openosc {
namespace {
constexpr uint32_t MicrosecondsPerSecond = 1000000;
constexpr int UptimeWidth = 86, UptimeHeight = 20; // Its column, right of a framed menu's title.
void uptimeText(uint32_t seconds, i18n::Variant variant, char *output, size_t capacity) {
    char time[16];
    std::snprintf(time, sizeof time, "%02lu:%02lu:%02lu", static_cast<unsigned long>(seconds / 3600),
                  static_cast<unsigned long>((seconds / 60) % 60), static_cast<unsigned long>(seconds % 60));
    i18n::format<TextId::Uptime>(output, capacity, variant, time);
}
// The uptime in its column right of the title: "Up 12:34:56", else its Compact version (the time
// alone), else in the condensed face; a time is never cut.
void fitUptime(lv_obj_t *label, uint32_t seconds) {
    char full[48], compact[48];
    uptimeText(seconds, i18n::Variant::Full, full, sizeof full);
    uptimeText(seconds, i18n::Variant::Compact, compact, sizeof compact);
    ui::TextCandidates candidates;
    candidates.id = TextId::Uptime;
    candidates.text[candidates.count] = full; candidates.variant[candidates.count++] = uint8_t(i18n::Variant::Full);
    if (std::strcmp(full, compact)) { candidates.text[candidates.count] = compact; candidates.variant[candidates.count++] = uint8_t(i18n::Variant::Compact); }
    auto policy = ui::TextPolicy::faces(ui::Elements::font(12), ui::Elements::font(11));
    policy.critical = true;
    const auto choice = ui::TextFit::choose(candidates, policy, UptimeWidth, UptimeHeight);
    ui::TextDiagnostics::report("Settings.uptime", candidates, policy, choice, UptimeWidth, UptimeHeight);
    ui::TextFit::apply(label, choice);
}
} // namespace

void ApplicationView::uptime(uint64_t elapsedUs) {
    if (elapsedUs < (uint64_t(uptimeSeconds_) + 1) * MicrosecondsPerSecond) return;
    uptimeSeconds_ = static_cast<uint32_t>(elapsedUs / MicrosecondsPerSecond);
    if (menuUptime_) fitUptime(menuUptime_, uptimeSeconds_);
    if (uptimeTitled_ && titleInfo_ && host_.titled()) { // Settings' home: the bar's line.
        char text[48];
        uptimeText(uptimeSeconds_, i18n::Variant::Full, text, sizeof text);
        if (ui::Elements::setText(titleInfo_, text)) { titleInfoWidth_ = int16_t(ui::Elements::textWidth(text, 11)); refreshIndicators(); }
    }
}
// Every menu sits above the keys' cards (ScreenLayout::MenuKeysY, over the physical keys; their
// captions: ui::SoftKeys), the same frame for the instruments' panels, Settings and the image list;
// `instrument` only picks the accent. Its palette (Menu contrast, ui::MenuPalette) is resolved here
// once for everything the menu then draws; texts with no colour of their own take its text colour.
void ApplicationView::menuFrame(ui::TextRef title, bool instrument, bool retained, bool showUptime, bool hinted, bool bar) {
    dismissAdjustment();
    keyHints_.hide(); hintsAt_ = -1; // The screen's keys are not the menu's (a list of rows says its own: rowHints).
    sidePanel_.hide();
    dismissSwitcher();
    restoreMenuOrder();
    menuUptime_ = nullptr;
    if (!bar) barUntitle(); // A framed menu has its own title: the bar is the screen's again.
    host_.overlay(true);
    const uint32_t accent = instrument ? shown().elements[unsigned(mode_)][unsigned(ElementId::Parameters)].color : shown().accent;
    menuPalette_ = ui::MenuPalette::of(shown(), accent, menuContrast_);
    // A list of rows that says its keys ends above the hint line; every other menu keeps its rows.
    // Under a title in the bar: the whole width from the bar down, no frame.
    constexpr int BarTop = MenuTop - 2;
    const int width = bar ? 320 : 304;
    const int height = (hinted ? ui::ScreenLayout::menuHeight(host_.hintRow()) : MenuHeight) + (bar ? MenuTop - BarTop + 1 : 0);
    lv_obj_set_pos(menu_, bar ? 0 : 8, bar ? BarTop : MenuTop);
    lv_obj_set_size(menu_, width, height);
    // A new menu (a rebuilt view) or one the image list resized: its frame before the rows read it
    // (PropertyRows' scrollbar, ChoicePopup's room).
    if (lv_obj_get_height(menu_) != height || lv_obj_get_width(menu_) != width) lv_obj_update_layout(menu_);
    lv_obj_set_style_bg_color(menu_, lv_color_hex(menuPalette_.surface), 0);
    lv_obj_set_style_border_color(menu_, lv_color_hex(menuPalette_.frame), 0);
    lv_obj_set_style_text_color(menu_, lv_color_hex(menuPalette_.text), 0);
    lv_obj_set_hidden(menu_, false);
    lv_obj_set_style_border_width(menu_, bar ? 0 : 1, 0);
    lv_obj_set_style_radius(menu_, bar ? 0 : 3, 0);
    if (!retained || !menuRetained_) {
        lv_obj_clean(menu_); menuContent_.reset(); choicePopup_.reset(); numberBox_.reset(); keyGuide_.reset(); draftPreviewObject_=nullptr; sessionTrendLive_=false;
    }
    menuRetained_=retained;
    menuContent_.begin();
    numberBox_.hide(); numberCursor_ = {}; // A list that edits a Number shows it again after its rows (numberBox).
    keyGuide_.hide();
    if (draftPreviewObject_) lv_obj_set_hidden(draftPreviewObject_,true);
    if (bar) return;
    auto *heading = retained ? menuContent_.text(menu_,title.text(),10,4) : label(menu_, title.text(), 10, 4);
    const int headingWidth = showUptime ? 148 : 238;
    lv_obj_set_size(heading, headingWidth, 22);
    { // Full, Short and Compact in IBM Plex 14, else 12, then an ellipsis: a title never runs under the uptime.
        const auto candidates = ui::TextCandidates::of(title);
        const auto policy = ui::TextPolicy::faces(font(14), font(12), true);
        const auto choice = ui::TextFit::choose(candidates, policy, headingWidth, 22);
        ui::TextDiagnostics::report("Menu.title", candidates, policy, choice, headingWidth, 22);
        ui::TextFit::apply(heading, choice);
    }
    lv_obj_set_style_text_color(heading, lv_color_hex(menuPalette_.accent), 0);
    if (showUptime) {
        menuUptime_ = retained ? menuContent_.text(menu_, "", 160, 7) : label(menu_, "", 160, 7);
        lv_obj_set_size(menuUptime_, UptimeWidth, UptimeHeight);
        lv_obj_set_style_text_font(menuUptime_, font(12), 0);
        lv_obj_set_style_text_color(menuUptime_, lv_color_hex(menuPalette_.secondary), 0);
        lv_obj_set_style_text_align(menuUptime_, LV_TEXT_ALIGN_RIGHT, 0);
        fitUptime(menuUptime_, uptimeSeconds_);
    }
}
void ApplicationView::settings(const ui::SettingsMenu &menu, const ui::SettingsProperties &rows, const ui::PropertyNavigator &navigator,
                               const char *persistence, BarNote note) {
    menuFrame(menu.titleId(), false, true, false, true, true);
    const bool home = menu.page() == ui::SettingsPage::Root;
    char info[160];
    if (home) uptimeText(uptimeSeconds_, i18n::Variant::Full, info, sizeof info);
    else // The whole path where the bar has room for it, else its nearest parts after an ellipsis.
        for (unsigned depth = menu.path(info, sizeof info, 8, true); depth > 1 && ui::Elements::textWidth(info, 11) > 150;)
            depth = menu.path(info, sizeof info, depth - 1, true);
    barTitle(TextId::PageSettings, info, note);
    uptimeTitled_ = home;
    const int top = ui::SettingsView(menu_, menuPalette_, &menuContent_).menu(menu, rows, navigator, persistence);
    numberBox(rows, navigator, ui::SettingsView::page(ui::SettingsView::Top));
    choice(rows, navigator, top);
    // The home page's brightness: Left and Right change it there, at once (the caller's keys).
    using Mode = ui::PropertyNavigator::Mode;
    if (home && navigator.mode() == Mode::Browse && menu.entry(navigator.row()).action == ui::SettingsAction::Brightness) {
        ui::KeyHints h;
        hints(h.leftRight(TextId::HintAdjustNow).upDown(TextId::HintRow).press("MENU", TextId::HintOpen));
    } else rowHints(rows, navigator, false);
}
void ApplicationView::keyGuide(const ui::KeyGuide::Model &model) {
    menuFrame(TextId::KeyGuideTitle, false, true, false, true, true);
    char info[96];
    ui::KeyGuide::title(model, info, sizeof info);
    barTitle(TextId::KeyGuideTitle, info);
    keyGuide_.show(menu_, model, menuPalette_);
    ui::KeyHints h;
    h.upDown(TextId::HintKey);
    if (ui::KeyGuide::configurable(model, model.selected)) h.press("MENU", TextId::HintChangeShortcut);
    hints(h);
}
void ApplicationView::information(const ui::SettingsMenu &menu, const DeviceInfo &info) {
    menuFrame(menu.titleId(), false, false, false, false, true);
    char path[160];
    menu.path(path, sizeof path, 8, true);
    barTitle(TextId::PageSettings, path);
    ui::SettingsView(menu_, menuPalette_).information(menu, info);
}
const ui::MenuPalette *ApplicationView::menuKeys() const {
    return menuContrast_ == MenuContrast::High && menu_ && !lv_obj_is_hidden(menu_) ? &menuPalette_ : nullptr;
}
} // namespace openosc
