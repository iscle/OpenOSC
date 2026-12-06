#include "openosc/ui/application_view.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/components/property_rows.hpp"
#include "openosc/ui/scope/format.hpp"
#include "openosc/ui/components/menu_row.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace openosc {
void ApplicationView::properties(const ui::PropertyList &properties, unsigned selected) {
    ui::PropertyNavigator browse;
    browse.reset(selected);
    this->properties(properties, browse);
}
void ApplicationView::properties(const ui::PropertyList &properties, const ui::PropertyNavigator &navigator) {
    const int key = properties.softKey();
    if (properties.side() && mode_ == MeasurementMode::Oscilloscope) { // Beside the live trace (ui::SidePanel).
        dismissSwitcher();
        if (!host_.sidePanelShown()) dismissAdjustment();
        restoreMenuOrder();
        menuUptime_ = nullptr;
        lv_obj_set_hidden(menu_, true);
        numberBox_.hide(); numberRow_ = -1; numberCursor_ = {}; choicePopup_.hide();
        // The theme's accent, as the hint line's keys: the channels' colours stay the traces' and the tabs'.
        menuPalette_ = ui::MenuPalette::of(shown(), shown().accent, menuContrast_);
        // What of the trace is on show: the centre columns of the plot's ten divisions.
        char note[64], shownDivisions[8];
        std::snprintf(shownDivisions, sizeof shownDivisions, "%d", ui::ScreenLayout::PanelPlot * 10 / plot::PlotFrame::plotWidth(shown().elements[unsigned(mode_)][unsigned(ElementId::Waveform)].width));
        i18n::format<TextId::PanelLiveNote>(note, sizeof note, shownDivisions, "10");
        host_.sidePanel(note);
        host_.parameters().select(key >= 0 ? unsigned(key) : 3);
        ui::SidePanel::Colors colors;
        colors.menu = menuPalette_;
        const auto &view = host_.channelView();
        for (unsigned c = 0; c < 2; ++c) colors.tabs[c] = view.slot(c) ? shown().channel2 : shown().channel1;
        colors.tabInk = shown().background;
        sidePanel_.show(lv_obj_get_parent(menu_), properties, navigator, colors);
        if (adjustment_ && !lv_obj_is_hidden(adjustment_)) lv_obj_move_foreground(adjustment_);
        if (toastShowing()) lv_obj_move_foreground(toast_);
        refreshIndicators();
        rowHints(properties, navigator, true);
        return;
    }
    menuFrame(properties.title(), true, true, false, true);
    rowHints(properties, navigator, false);
    // The panel's own card (its role, whatever its title says in the language in force), else F4
    // (Analyze) on the Scope and F3 (Params) on the generator.
    if (mode_ == MeasurementMode::Oscilloscope) host_.parameters().select(key >= 0 ? unsigned(key) : 3);
    else if (mode_ == MeasurementMode::Generator) host_.parameters().select(key >= 0 ? unsigned(key) : 2);
    // The panel's notice over its rows: one line in IBM Plex 12, else the condensed 11, else up to three
    // lines (the rows move down and show one fewer). Never cut; one longer still is reported.
    int noticeHeight = 0;
    if (properties.notice()) {
        constexpr int Width = 282, Line = 16;
        auto *notice = menuContent_.text(menu_, "", 10, 29);
        const auto candidates = ui::TextCandidates::of(properties.notice());
        auto policy = ui::TextPolicy::faces(font(12), font(11));
        policy.wrap = policy.critical = true;
        auto choice = ui::TextFit::choose(candidates, policy, Width, Line);
        if (!choice.fits()) choice = ui::TextFit::choose(candidates, policy, Width, 3 * Line);
        ui::TextDiagnostics::report("Panel.notice", candidates, policy, choice, Width, 3 * Line);
        ui::TextFit::apply(notice, choice);
        noticeHeight = std::max(Line, std::min(3 * Line, choice.height));
        lv_obj_set_size(notice, Width, noticeHeight);
        lv_obj_set_style_text_color(notice,lv_color_hex(menuPalette_.secondary),0);
    }
    const unsigned visible = properties.preview() ? 3 : noticeHeight > 16 ? 3 : noticeHeight ? 4 : 5;
    const ui::PropertyRows rows{noticeHeight ? 34 + noticeHeight : 30, 26, 25, visible};
    rows.draw(menuContent_, menu_, properties, navigator, menuPalette_);
    numberBox(properties, navigator, rows);
    if (const auto *draft=properties.preview()) {
        if (!draftPreviewObject_) draftPreviewObject_=draftPreview_.create(menu_);
        lv_obj_set_pos(draftPreviewObject_,10,130); lv_obj_set_size(draftPreviewObject_,284,36);
        lv_obj_set_hidden(draftPreviewObject_,false);
        unsigned points; uint32_t revision;
        const uint16_t *samples=properties.previewSamples(points,revision);
        draftPreview_.update(*draft,shown().generator,samples,points,revision);
    }
    choice(properties, navigator, 24);
}
void ApplicationView::numberBox(const ui::PropertyList &list, const ui::PropertyNavigator &navigator, const ui::PropertyRows &rows) {
    const unsigned row = navigator.row();
    uint32_t rgb = 0;
    // Not a colour's R, G or B: their row shows the colour they make and its slider.
    numberCursor_ = {};
    if (navigator.mode() != ui::PropertyNavigator::Mode::Number || row >= list.count() || list.valueSwatch(row, rgb)) {
        numberBox_.hide(); numberRow_ = -1;
        return;
    }
    char name[96], value[sizeof numberWas_], was[80] = "", step[24], stepped[64] = "";
    list.name(row, name, sizeof name);
    list.value(row, value, sizeof value);
    if (numberRow_ != int(row)) { numberRow_ = int16_t(row); std::memcpy(numberWas_, value, sizeof value); }
    if (std::strcmp(value, numberWas_)) i18n::format<TextId::NumberWas>(was, sizeof was, numberWas_);
    const bool digits = list.digits(row);
    list.step(row, digits ? navigator.scale() : 1, step, sizeof step);
    if (step[0]) i18n::format<TextId::NumberStep>(stepped, sizeof stepped, step);
    const int bottom = rows.top + int(rows.visible - 1) * rows.pitch + rows.height;
    if (!digits) { // Over its row and the one after it; the page's last row: over the one before.
        const int height = rows.pitch + rows.height;
        const int y = std::min(rows.top + int(row - rows.first(row)) * rows.pitch, bottom - height);
        ui::NumberBox::Content plain;
        plain.name = name; plain.value = value; plain.was = was; plain.step = stepped; plain.coarse = list.coarseStep(row);
        numberBox_.show(menu_, ui::MenuRow::X, y, 290, height, plain, menuPalette_);
        return;
    }
    // The digit cursor's box over all the rows, with as many of the rows around it (two each side at
    // most) as the page has room for: the rows after it give way first.
    numberCursor_ = {true, navigator.scale() > 1, navigator.canCoarsen(list)};
    using Box = ui::NumberBox;
    Box::Content content;
    content.name = name; content.value = value; content.was = was; content.step = stepped; content.digit = int(navigator.digit());
    char note[96], names[4][64], values[4][48];
    list.editNote(row, note, sizeof note);
    content.note = note;
    const int room = bottom - rows.top - (note[0] && bottom - rows.top >= Box::BoxHeight ? Box::BoxHeight : Box::ShortHeight) - 2;
    unsigned above = std::min(2u, row), below = std::min(2u, list.count() - 1 - row);
    while (above + below && int(above + below) * Box::ContextPitch + (above && below ? 2 : 0) > room) (below >= above && below ? below : above)--;
    const auto fill = [&](Box::Row &slot, unsigned index, unsigned buffer) {
        list.name(index, names[buffer], sizeof names[buffer]);
        list.value(index, values[buffer], sizeof values[buffer]);
        slot = {names[buffer], values[buffer]};
    };
    for (unsigned i = 0; i < above; ++i) fill(content.above[i], row - above + i, i);
    for (unsigned i = 0; i < below; ++i) fill(content.below[i], row + 1 + i, 2 + i);
    content.aboveCount = above; content.belowCount = below;
    numberBox_.show(menu_, rows.x, rows.top, lv_obj_get_width(menu_) - 2 * rows.x, bottom - rows.top, content, menuPalette_);
}
void ApplicationView::choice(const ui::PropertyList &list, const ui::PropertyNavigator &navigator, int top) {
    if (navigator.mode() == ui::PropertyNavigator::Mode::Choice)
        choicePopup_.show(menu_, top, list, navigator.row(), navigator.draft(), menuPalette_);
    else choicePopup_.hide();
}
} // namespace openosc
