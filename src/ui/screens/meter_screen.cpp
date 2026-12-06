#include "openosc/ui/screens/meter_screen.hpp"
#include "openosc/i18n/text.hpp"
#include <algorithm>
#include <cstdio>
#include "openosc/ui/format/meter.hpp"
#include "openosc/ui/components/meter_reading.hpp"
#include "openosc/ui/components/function_icon.hpp"
#include "openosc/ui/components/meter_bar.hpp"
#include "openosc/ui/components/meter_summary.hpp"
#include "openosc/ui/components/meter_style.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include "openosc/data/decimal.hpp"
#include "openosc/measurement/dmm/terminals.hpp"
#include "openosc/measurement/dmm/resolution.hpp"
#include <cstring>
#include <initializer_list>

namespace openosc::ui {
namespace {
constexpr unsigned Mode = unsigned(MeasurementMode::Multimeter);
// Rows from a line's top to its baseline, and to the top of its capitals.
int baseline(const lv_font_t *font) { return font->line_height - font->base_line; }
int capTop(const lv_font_t *font) {
    lv_font_glyph_dsc_t glyph;
    if (!lv_font_get_glyph_dsc(font, &glyph, 'H', 0)) return 0;
    return baseline(font) - (glyph.box_h + glyph.ofs_y);
}
// The function sign's DC/AC letters (FunctionSymbols: the 24 px UI font, its line centred in the sign).
const lv_font_t *signFont() { return Elements::font(24); }
int signLine() { return (FunctionIcon::Height - signFont()->line_height) / 2; }
}
void MeterScreen::activate(const ApplicationState &) {
    temperatureAxis_.reset();
    host_.meterCards().show(dmm::Function::Unknown, false, false); // The groups; no card selected.
    waiting_ = true; rms_ = vfc_ = ranged_ = manual_ = false;
    jackFunction_ = dmm::Function::Unknown;
    host_.status(TextId::NoData, StatusTone::Warning);
    styled_ = false; // The theme was applied again: so are the DMM colours.
    style(face_, palette_, appearance_);
    layout(analog_);
    host_.functionIcon().show(dmm::Function::Unknown, false, look_.color(MeterRole::Function));
    host_.functionIcon().warning(false); // As the digits: style() gave them their own colour back.
    host_.elements().text(ElementId::Unit, "");
    reading("----.--", DataStatus::NoData);
    host_.elements().text(ElementId::Details, tr(TextId::MeterWaiting));
    host_.elements().text(ElementId::Measurements, "");
    host_.meterSummary().update({}, nullptr, look_.color(MeterRole::Mode));
    feed({}, DataStatus::NoData, nullptr);
}
// The DMM's reading, components and cards follow the selected palette and appearance overrides.
void MeterScreen::style(unsigned face, unsigned palette, const MeterAppearance &appearance) {
    if (styled_ && face == face_ && palette == palette_ && appearance == appearance_) return;
    face_ = face; palette_ = palette; appearance_ = appearance; styled_ = true;
    const auto &theme = host_.theme();
    auto parameters = theme.elements[Mode][unsigned(ElementId::Parameters)];
    look_ = MeterStyles::look(palette, face, appearance, theme, parameters.color);
    auto &elements = host_.elements();
    auto *panel = host_.meterPanel();
    lv_obj_set_style_bg_color(panel, lv_color_hex(look_.color(MeterRole::Background)), 0);
    lv_obj_set_pos(panel, 0, ScreenLayout::Top); // The whole body: the soft keys draw their own cards over it.
    lv_obj_set_size(panel, 320, ScreenLayout::Body);
    lv_obj_set_hidden(panel, false);
    Elements::textColor(elements.get(ElementId::Reading), look_.color(MeterRole::Reading));
    auto *unit = elements.get(ElementId::Unit);
    Elements::textColor(unit, look_.color(MeterRole::Unit));
    // The unit in its role's typeface at the theme's size (24: IBM Plex Sans or Noto Sans Mono 24).
    // The trend's compact reading: the 14 px face beside its 32 px digits.
    const auto *unitFont = look_.text(MeterRole::Unit, trend_ ? TrendUnitFont : theme.elements[Mode][unsigned(ElementId::Unit)].font);
    if (lv_obj_get_style_text_font(unit, LV_PART_MAIN) != unitFont) lv_obj_set_style_text_font(unit, unitFont, 0);
    Elements::textColor(elements.get(ElementId::Details), look_.color(MeterRole::Details));
    Elements::textColor(elements.get(ElementId::Measurements), look_.palette.ink);
    host_.meterSummary().palette(look_);
    host_.meterTrend().palette(look_);
    host_.dial().palette(look_);
    parameters.color = look_.color(MeterRole::CardSelection);
    const auto &colors = look_.palette;
    host_.parameters().palette(theme, parameters, {colors.panel, colors.line, look_.color(MeterRole::CardInactive)});
    // An explicit Card text colours the selected card's text too (Card frame: only its frame);
    // Default keeps the theme's behaviour: the selected text in the frame's colour.
    host_.parameters().text(look_.text(MeterRole::CardText, parameters.font), look_.color(MeterRole::CardText),
                            appearance[MeterRole::CardText].color != MeterRoleStyle::Inherit);
    // The cards' titles (the keys' groups): Card titles on the idle cards (the palette's muted colour
    // unless set, as passed above); Card title lit on the selected one when the user set it.
    if (appearance[MeterRole::CardActive].color != MeterRoleStyle::Inherit) host_.parameters().selectedTitle(look_.color(MeterRole::CardActive));
    // The info line's font at the layout's size; nothing is shown or hidden here (a menu may be open).
    const unsigned details = analog_ ? MeterSummary::CompactFont : theme.elements[Mode][unsigned(ElementId::Details)].font;
    auto *line = elements.get(ElementId::Details);
    if (lv_obj_get_style_text_font(line, LV_PART_MAIN) != look_.text(MeterRole::Details, details))
        lv_obj_set_style_text_font(line, look_.text(MeterRole::Details, details), 0);
}
// Digital (ScreenLayout::digital): the reading block is the sign row (function sign, jacks) over
// the 64..80 px digits with their unit beside or above them at the right edge, the measurements block
// the summary (MIN/MAX/AVG, bar; its meta group at the sign row's right) or the trend. Analog (ScreenLayout::analog): the dial
// block is the sign and the meta row (range mode, range, AC frequency) over the 92 px dial with RMS
// and the jacks as its marking; the measurements block MIN/MAX/AVG on one row; the reading block
// the 64 px digits with their unit, centred. Both reading rows are MeterReading::showRow's (GitHub
// #185). The soft keys are the order's Buttons block. The theme's x, widths and fonts stay; its y
// inside a block are taken relative to its default body top.
void MeterScreen::layout(bool analog) {
    analog_ = analog;
    const auto *t = host_.theme().elements[Mode];
    const auto &reading = t[unsigned(ElementId::Reading)], &unit = t[unsigned(ElementId::Unit)];
    const auto &details = t[unsigned(ElementId::Details)], &rows = t[unsigned(ElementId::Measurements)];
    auto &elements = host_.elements();
    auto *summary = elements.get(ElementId::Measurements), *line = elements.get(ElementId::Details);
    auto *value = elements.get(ElementId::Reading);
    const auto place = [](lv_obj_t *object, int x, int y, int w, int h) { lv_obj_set_pos(object, x, y); lv_obj_set_size(object, w, h); };
    const bool trend = trend_ && !analog; // The trend's own page: no sign row, no jacks, no summary.
    host_.functionIcon().visible(!trend);
    host_.meterSummary().bar(!analog && bar_);
    MeterReading::release(line);
    Elements::textColor(line, look_.color(MeterRole::Details));
    lv_obj_set_hidden(line, trend);
    {
        auto *unitLabel = elements.get(ElementId::Unit);
        const auto *unitFont = look_.text(MeterRole::Unit, trend ? TrendUnitFont : unit.font);
        if (lv_obj_get_style_text_font(unitLabel, LV_PART_MAIN) != unitFont) lv_obj_set_style_text_font(unitLabel, unitFont, 0);
    }
    // The hint line's rows belong to the keys' block (ScreenLayout::keys): the content ends above it.
    const bool hints = host_.hintRow();
    const int keysRows = ScreenLayout::keys(hints), dialOffset = ScreenLayout::analogDialOffset(hints);
    if (analog) {
        ScreenLayout::analog(analogOrder_, statistics_, hints, analogSpans_);
        const auto &dial = analogSpans_[unsigned(AnalogBlock::Dial)], &stats = analogSpans_[unsigned(AnalogBlock::Measurements)];
        // The summary spans the body: its meta row goes with the dial, its statistics row stands alone.
        place(summary, rows.x, ScreenLayout::Top, rows.width, ScreenLayout::Body);
        host_.meterSummary().origin(rows.x); // The panel's x of the block (the meta group lives on the panel).
        host_.meterSummary().compact(true, dial.y - ScreenLayout::Top, stats.shown ? stats.y - ScreenLayout::Top - AnalogStatsLift : -1);
        host_.meterSummary().statisticsRows(true);
        host_.functionIcon().place(reading.x, dial.y + 1);
        host_.dial().place(reading.x, dial.y + dialOffset, reading.width, ScreenLayout::DialHeight);
        const auto &row = analogSpans_[unsigned(AnalogBlock::Reading)];
        readingBox_ = {reading.x, row.y, reading.x + reading.width - 1, row.y + row.height - 1};
        // The jacks (RMS, VFC) at the top right, their capitals' top on the sign's; the dial's marking
        // (the AC frequency) right under them.
        const auto *jacksFont = look_.text(MeterRole::Details, MeterSummary::CompactFont);
        const int jacks = rows.x + rows.width / 2, signTop = dial.y + 1;
        const int jacksY = signTop + signLine() + capTop(signFont()) - capTop(jacksFont);
        place(line, jacks, jacksY, rows.x + rows.width - jacks, MeterSummary::CompactRow);
        jacksY_ = jacksY;
        lv_obj_set_style_text_font(line, jacksFont, 0);
        lv_obj_set_style_text_align(line, LV_TEXT_ALIGN_RIGHT, 0);
        host_.dial().markingRow(jacksY + MeterSummary::CompactRow - (dial.y + dialOffset));
        // HOLD right of the sign (update() places it after the sign's ink), its capitals' top on the sign's.
        holdY_ = signTop + signLine() + capTop(signFont()) - capTop(Elements::font(AnalogDial::HoldFont));
        lv_obj_set_hidden(value, false);
        host_.buttons(ScreenLayout::buttonsY(analogSpans_[unsigned(AnalogBlock::Buttons)], hints), hints);
    } else if (trend) {
        // One block over the keys (or under them, where the order has the keys first): the trend's
        // object draws the function, the range, the plot and its axes; the compact reading is the
        // screen's own labels at its top right, the unit beside the digits.
        const int heights[] = {ScreenLayout::Body - keysRows, 0, keysRows};
        ScreenLayout::stack(digital_, heights, digitalSpans_);
        const auto &body = digitalSpans_[unsigned(DigitalBlock::Reading)];
        place(summary, TrendX, body.y, TrendWidth, body.height);
        host_.meterSummary().compact(false);
        host_.meterTrend().rows(body.height);
        readingBox_ = {TrendX + MeterTrend::HeaderWidth + TrendReadingGap, body.y + TrendReadingY, TrendX + TrendWidth - 1,
                       body.y + TrendReadingY + Elements::font(TrendDigits)->line_height - 1};
        lv_obj_set_hidden(value, false);
        host_.buttons(ScreenLayout::buttonsY(digitalSpans_[unsigned(DigitalBlock::Buttons)], hints), hints);
    } else {
        // With MIN/MAX/AVG and the bar (or the trend) the blocks keep their fixed rows. Otherwise the
        // measurements block holds only what is shown and the free rows are equal gaps: above the
        // sign row, between the digits and the measurements, below them (two when nothing is shown).
        const bool full = statistics_ && (bar_ || trend_);
        int top = -1, digits = 0; // The reading's top inside its block (-1: centred) and its digit size.
        int centred = 0; // Nothing below the reading: centre() uses only these rows of its block (0: all).
        if (full) ScreenLayout::digital(digital_, statistics_, bar_, hints, digitalSpans_);
        else {
            using L = ScreenLayout;
            const int content = statistics_ ? MeterSummary::StatisticsRows : bar_ ? MeterBar::Rows : 0;
            // The block's rows above its content (MIN/MAX/AVG still Lowered within the gap).
            const int lead = statistics_ ? MeterSummary::NameY - MeterSummary::Lowered : 0;
            // The reading's rows: the sign row, the digits, the AC frequency's row under them.
            const int extra = L::SignRow + L::SecondaryRow;
            const int gaps = content ? 3 : 2, room = L::Body - keysRows - content;
            digits = L::Digits;
            for (int size : {L::LargeDigits, 72})
                if (room - extra - size >= gaps * MinGap) { digits = size; break; }
            const int gap = std::max(0, (room - extra - digits) / gaps);
            const int readingRows = content ? gap + extra + digits + gap - lead : room;
            const int heights[] = {readingRows, content ? L::Body - keysRows - readingRows : 0, keysRows};
            L::stack(digital_, heights, digitalSpans_);
            top = gap;
            // With nothing shown the digits stay as far under the sign as with MIN/MAX/AVG alone (the
            // Statistics display): centred in that display's reading rows, from this sign row.
            if (!content) {
                const int below = std::max(0, (L::Body - keysRows - MeterSummary::StatisticsRows - extra - digits) / 3);
                centred = gap + extra + digits + below - (MeterSummary::NameY - MeterSummary::Lowered);
            }
        }
        const auto &body = digitalSpans_[unsigned(DigitalBlock::Reading)], &meter = digitalSpans_[unsigned(DigitalBlock::Measurements)];
        readingBottom_ = body.y + (centred ? centred : body.height); // centre(): the digits between the sign row and here.
        digits_ = digits ? digits : ScreenLayout::digitsFor(body.height - ScreenLayout::SecondaryRow);
        const int grown = digits_ - ScreenLayout::Digits;
        // Centred in its block over the AC frequency's row.
        const int inside = top >= 0 ? top : std::max(0, (body.height - ScreenLayout::SecondaryRow - ScreenLayout::DigitalReading - grown) / 2);
        const int dy = body.y + inside - ThemeBodyTop;
        signY_ = unit.y + dy; // The sign row: the function sign's top.
        host_.functionIcon().place(reading.x, signY_);
        place(summary, rows.x, meter.y, rows.width, meter.height);
        host_.meterSummary().compact(false);
        host_.meterSummary().statisticsRows(statistics_);
        // The jacks' line on the DC/AC letters' baseline (meta() places it after the sign's ink).
        const auto *detailsFont = look_.text(MeterRole::Details, details.font);
        place(line, details.x, signBaseline() - baseline(detailsFont), details.width, detailsFont->line_height);
        detailsX_ = details.x; detailsWidth_ = details.width;
        host_.meterSummary().origin(rows.x);
        lv_obj_set_style_text_font(line, detailsFont, 0);
        lv_obj_set_style_text_align(line, LV_TEXT_ALIGN_LEFT, 0);
        // The digits and their unit share the theme's reading box.
        // The same place on every digital display (primary, statistics, trend).
        readingBox_ = {reading.x, reading.y + dy + ReadingDrop, reading.x + reading.width - 1, reading.y + dy + ReadingDrop + reading.height + grown - 1};
        lv_obj_set_hidden(value, !reading.visible);
        host_.buttons(ScreenLayout::buttonsY(digitalSpans_[unsigned(DigitalBlock::Buttons)], hints), hints);
    }
    host_.dial().visible(analog);
    this->reading(lv_label_get_text(value), shownState_); // The row in its new box (an order changes no reading).
}
// The sign row's texts: the jacks SideGap after the sign's own ink (DC, AC, a symbol: its width), the
// meta group (AUTO/MANUAL, range) at the right, against the reading's right edge, or SideGap left of
// the unit's text when the large reading puts the unit there; the jacks' line ends MetaClear before it.
// Digital: the digits' ink (the font in use: its '8'), with the AC frequency's line under them when
// shown, centred between the sign row and the reading block's end; the frequency follows them.
void MeterScreen::centre() {
    if (analog_ || trend_) return;
    auto &elements = host_.elements();
    auto *label = elements.get(ElementId::Reading), *unit = elements.get(ElementId::Unit);
    auto &summary = host_.meterSummary();
    const auto *font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    lv_font_glyph_dsc_t glyph;
    const bool ink = lv_font_get_glyph_dsc(font, &glyph, '8', 0) && glyph.box_h;
    const int top = ink ? readingBaseline_ - (glyph.ofs_y + glyph.box_h) : readingBaseline_ - baseline(font);
    int bottom = ink ? readingBaseline_ - glyph.ofs_y : readingBaseline_;
    auto *secondary = summary.secondary();
    if (*lv_label_get_text(secondary) || *lv_label_get_text(summary.dbm()))
        bottom = readingBaseline_ + SecondaryGap + baseline(lv_obj_get_style_text_font(secondary, LV_PART_MAIN));
    const int from = signY_ + FunctionIcon::Height, to = readingBottom_;
    const int shift = (from + to - top - bottom) / 2;
    if (lv_obj_get_style_y(label, LV_PART_MAIN) != readingY_ + shift) lv_obj_set_y(label, readingY_ + shift);
    if (unitMoves_ && lv_obj_get_style_y(unit, LV_PART_MAIN) != unitY_ + shift) lv_obj_set_y(unit, unitY_ + shift);
    // Screen coordinates over the trend, under the digits.
    summary.secondaryRow(readingBox_.x1, readingBox_.x2 + 1, readingBaseline_ + shift + SecondaryGap, !largeReading_);
}
int MeterScreen::signBaseline() const { return signY_ + signLine() + baseline(signFont()); }
void MeterScreen::meta() {
    if (analog_) { analogJacks(); return; }
    if (trend_) { // The trend's header names the function; the jacks are on the other displays.
        host_.jacks().show(dmm::Function::Unknown, jackColors());
        host_.jacks().visible(false);
        return;
    }
    auto &elements = host_.elements();
    const auto &theme = host_.theme().elements[Mode];
    auto *unit = elements.get(ElementId::Unit);
    int right = readingBox_.x2 + 1;
    const char *suffix = lv_label_get_text(unit);
    if (largeReading_ && shownState_ != DataStatus::Overload && !lv_obj_is_hidden(unit) && suffix && *suffix) {
        // Above the digits the unit fills the theme's badge, right-aligned (MeterReading::showRow).
        const auto &badge = theme[unsigned(ElementId::Unit)];
        lv_point_t size;
        lv_text_get_size(&size, suffix, lv_obj_get_style_text_font(unit, LV_PART_MAIN), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        right = std::min<int>(right, badge.x + badge.width - int(size.x) - SideGap);
    }
    auto &summary = host_.meterSummary();
    summary.metaRow(signY_ - ScreenLayout::Top, FunctionIcon::Height, signBaseline() - ScreenLayout::Top, right);
    const auto &details = theme[unsigned(ElementId::Details)];
    const int jacksX = theme[unsigned(ElementId::Reading)].x + host_.functionIcon().ink() + SideGap;
    const int width = std::clamp(summary.metaLeft() - MetaClear - jacksX, 1, std::max(1, int(details.x + details.width) - jacksX));
    auto *line = elements.get(ElementId::Details);
    // The row after the sign: what the sign cannot say ("VFC", "RMS") and the jacks' drawing, in the
    // theme's size, else smaller (12, then the condensed 11) when the meta group leaves too little
    // room; "VFC" over "RMS" in the condensed face when both stand there. Where even that has no room
    // the jacks stay the text they were ("VFC  RMS  COM+V"), fitted the same way.
    const lv_font_t *const sizes[] = {look_.text(MeterRole::Details, details.font), look_.text(MeterRole::Details, 12), Elements::font(11)};
    auto &jacks = host_.jacks();
    using Style = JackDiagram::Style;
    const bool known = !waiting_ && dmm::Terminals::live(jackFunction_) != dmm::Jack::None;
    const int diagram = JackDiagram::width(Style::Stacked);
    char text[48];
    const lv_font_t *font = sizes[0];
    bool drawn = false, stacked = false;
    int tagsWidth = 0;
    if (known) {
        tags(text, sizeof text, "  ", false);
        for (const auto *size : sizes) {
            const int w = *text ? TextFit::width(text, size) + TagGap : 0;
            if (w + diagram > width) continue;
            font = size; tagsWidth = w; drawn = true;
            break;
        }
        if (!drawn && vfc_ && rms_) {
            font = Elements::font(11);
            const int w = std::max(TextFit::width("VFC", font), TextFit::width("RMS", font)) + TagGap;
            if (w + diagram <= width && 2 * font->line_height <= FunctionIcon::Height) {
                tags(text, sizeof text, "\n", false);
                tagsWidth = w; drawn = stacked = true;
            }
        }
    }
    if (drawn) {
        jacks.style(Style::Stacked);
        jacks.show(jackFunction_, jackColors());
        jacks.place(jacksX + tagsWidth, signY_ + (FunctionIcon::Height - JackDiagram::height(Style::Stacked)) / 2);
        elements.text(ElementId::Details, text);
    } else {
        if (!waiting_) {
            tags(text, sizeof text, "  ", true);
            elements.text(ElementId::Details, text);
        }
        const char *shown = lv_label_get_text(line);
        for (const auto *size : sizes) {
            font = size;
            if (TextFit::width(shown, size) <= width) break;
        }
    }
    if (!drawn) jacks.show(dmm::Function::Unknown, jackColors()); // Hidden, and no jack in use.
    jacks.visible(drawn);
    const int lineWidth = drawn ? std::max(1, tagsWidth - TagGap) : width;
    if (jacksX != detailsX_) { detailsX_ = jacksX; lv_obj_set_x(line, jacksX); }
    if (lineWidth != detailsWidth_) { detailsWidth_ = lineWidth; lv_obj_set_width(line, lineWidth); }
    if (lv_obj_get_style_text_font(line, LV_PART_MAIN) != font) lv_obj_set_style_text_font(line, font, 0);
    // On the sign's baseline in any size; two lines centred in the sign row.
    const int height = (stacked ? 2 : 1) * font->line_height;
    const int y = stacked ? signY_ + (FunctionIcon::Height - height) / 2 : signBaseline() - baseline(font);
    if (lv_obj_get_style_y(line, LV_PART_MAIN) != y) lv_obj_set_y(line, y);
    if (lv_obj_get_style_height(line, LV_PART_MAIN) != height) lv_obj_set_height(line, height);
}
// Analog: at the top right, right-aligned, "VFC RMS" and then the jacks on one line (each name after
// its jack); the dial draws the AC frequency under them. Too wide for the corner (it never is in the
// 11 px face): the jacks as text, as before.
void MeterScreen::analogJacks() {
    auto &elements = host_.elements();
    const auto &rows = host_.theme().elements[Mode][unsigned(ElementId::Measurements)];
    auto *line = elements.get(ElementId::Details);
    // The row's face (12); "VFC RMS" before the drawing in the condensed 11 where that has no room.
    const auto *nominal = look_.text(MeterRole::Details, MeterSummary::CompactFont), *font = nominal;
    const int right = rows.x + rows.width, half = rows.x + rows.width / 2;
    auto &jacks = host_.jacks();
    using Style = JackDiagram::Style;
    const bool known = !waiting_ && dmm::Terminals::live(jackFunction_) != dmm::Jack::None;
    const int diagram = JackDiagram::width(Style::Inline);
    char text[48];
    tags(text, sizeof text, " ", false);
    int tagsWidth = 0;
    bool drawn = false;
    for (const auto *size : {nominal, Elements::font(11)}) {
        if (!known || drawn) break;
        tagsWidth = *text ? TextFit::width(text, size) + TagGap : 0;
        if (tagsWidth + diagram <= right - AnalogJacksLeft) { drawn = true; font = size; }
    }
    int x = half, width = right - half;
    if (drawn) {
        const int at = right - diagram;
        jacks.style(Style::Inline);
        jacks.show(jackFunction_, jackColors());
        jacks.place(at, jacksY_ + baseline(nominal) - baseline(Elements::font(11))); // The names on the line's baseline.
        elements.text(ElementId::Details, text);
        x = std::min(half, at - tagsWidth);
        width = std::max(1, at - TagGap - x);
    } else if (!waiting_) {
        tags(text, sizeof text, " ", true);
        elements.text(ElementId::Details, text);
    }
    if (!drawn) jacks.show(dmm::Function::Unknown, jackColors());
    jacks.visible(drawn);
    // A smaller face keeps the row's baseline.
    const int y = jacksY_ + baseline(nominal) - baseline(font);
    if (lv_obj_get_style_text_font(line, LV_PART_MAIN) != font) lv_obj_set_style_text_font(line, font, 0);
    if (lv_obj_get_style_y(line, LV_PART_MAIN) != y) lv_obj_set_y(line, y);
    if (lv_obj_get_style_x(line, LV_PART_MAIN) != x) lv_obj_set_x(line, x);
    if (lv_obj_get_style_width(line, LV_PART_MAIN) != width) lv_obj_set_width(line, width);
}
void MeterScreen::tags(char *text, size_t size, const char *separator, bool terminals) const {
    const char *jacks = terminals ? dmm::Terminals::forFunction(jackFunction_) : "";
    std::snprintf(text, size, "%s%s%s%s%s", vfc_ ? "VFC" : "", vfc_ && (rms_ || *jacks) ? separator : "", rms_ ? "RMS" : "",
                  rms_ && *jacks ? separator : "", jacks);
}
// COM in the DMM's ink, the live jack in its alert colour, an unused one a ring between the muted
// colour and the background; the names of the jacks in use in the ink, the others in the row's own
// colour (Details: muted unless the user set it).
JackDiagram::Colors MeterScreen::jackColors() const {
    const auto &p = look_.palette;
    const uint32_t background = look_.color(MeterRole::Background);
    const uint32_t idle = lv_color_to_u32(lv_color_mix(lv_color_hex(p.muted), lv_color_hex(background), 140)) & 0xffffff;
    return {p.ink, p.alert, idle, p.ink, look_.color(MeterRole::Details), background};
}
KeyHints MeterScreen::keyHints() const {
    KeyHints hints;
    if (trend_) { // Its own three: the window, the display in the cycle, the logging settings.
        hints.upDown(TextRef(spanHint_));
        hints.leftRight(TextRef(viewHint_));
        hints.press("MENU", TextId::HintLogging);
        return hints;
    }
    if (ranged_ && manual_) hints.upDown(TextId::HintRange);
    hints.leftRight(TextId::MsgView);
    hints.press("REL", TextId::HintRelative);
    if (ranged_ && manual_) hints.hold("AUTO", TextId::HintAutoRange);
    else if (ranged_) hints.press("AUTO", TextId::HintRange);
    return hints;
}
void MeterScreen::arrangement(const DigitalArrangement &digital, const AnalogArrangement &analog, bool shown) {
    if (!digital.valid() || !analog.valid() || (digital == digital_ && analog == analogOrder_)) return;
    digital_ = digital; analogOrder_ = analog;
    if (shown) layout(analog_);
}
void MeterScreen::reading(const char *text, DataStatus state) {
    const auto &theme = host_.theme().elements[Mode];
    const auto &box = theme[unsigned(ElementId::Reading)];
    const auto &unit = theme[unsigned(ElementId::Unit)];
    auto &elements = host_.elements();
    auto *label = elements.get(ElementId::Reading);
    // The theme's default Digits takes the block's size (digitsFor); a larger Reading font is kept up to it.
    const int font = trend_ ? TrendDigits
                     : analog_ || box.font < ScreenLayout::Digits ? box.font : box.font == ScreenLayout::Digits ? digits_ : std::min<int>(box.font, digits_);
    const auto fonts = MeterStyles::reading(look_.face, decltype(box.font)(font));
    const bool changed = std::strcmp(lv_label_get_text(label), text) != 0;
    shownState_ = state;
    // The digital badge on the sign row (the function sign's top and height), in any order.
    const int unitY = analog_ ? readingBox_.y1 + unit.y - box.y : signY_;
    const lv_area_t unitBadge{unit.x, unitY, unit.x + unit.width - 1, unitY + unit.height - 1};
    using Placement = MeterReading::UnitPlacement;
    const auto placement = analog_ ? Placement::CentredRow : largeReading_ && !trend_ ? Placement::Above : Placement::Inline;
    MeterReading::showRow(label, elements.get(ElementId::Unit), text, fonts, readingBox_, unitBadge, placement, trend_ ? TrendUnitGap : UnitGap,
                          state == DataStatus::Overload);
    readingY_ = lv_obj_get_style_y(label, LV_PART_MAIN); unitY_ = lv_obj_get_style_y(elements.get(ElementId::Unit), LV_PART_MAIN); // As showRow set them.
    readingBaseline_ = readingBox_.y1 + baseline(fonts.fonts[0]);
    unitMoves_ = placement == Placement::Inline || state == DataStatus::Overload; // Above: the unit in the sign row.
    centre();
    meta();
    // The 64 px digits redraw beyond their box (LVGL's extra draw margin of the face). Where that
    // reaches the soft keys next to the reading block, the keys are redrawn whole with it: a card
    // cut by the margin's edge would not repaint exactly as a whole redraw (its sign lines).
    if (!changed) return;
    static constexpr int DrawMargin = 20; // Over the faces' extra draw size at 80 px.
    lv_obj_update_layout(label);
    lv_area_t reach, keys;
    lv_obj_get_coords(label, &reach);
    auto *bar = elements.get(ElementId::Parameters);
    lv_obj_get_coords(bar, &keys);
    const bool reaches = reach.y2 + DrawMargin >= keys.y1 && reach.y1 - DrawMargin <= keys.y2 &&
                         reach.x2 + DrawMargin >= keys.x1 && reach.x1 - DrawMargin <= keys.x2;
    if (!lv_obj_is_hidden(bar) && reaches) lv_obj_invalidate(bar);
}
void MeterScreen::feed(const dmm::Result &result, DataStatus status, const dmm::RelativeReading *relative) {
    if (analog_) {
        const auto bar = dmm::BarReading::from(result, status, relative, &temperatureAxis_);
        auto &dial = host_.dial();
        const auto decimals = bar.decimals(result);
        const bool scaleChanged = decimals != 255 && dial.scale(decimals, MeterText::unit(bar.unit(result)), bar.scale);
        dial.reading(bar, held_, bar.temperature && scaleChanged);
    }
    else if (bar_) host_.meterSummary().bar(result, status, look_.color(MeterRole::Bar), relative, &temperatureAxis_);
}
void MeterScreen::fastBar(const dmm::Result &result, DataStatus status, const dmm::RelativeReading *relative, uint32_t now) {
    if (host_.overlayActive()) return; // Under a menu: neither the bar nor the needle (hidden) is fed.
    feed(result, status, relative);
    if (analog_) host_.dial().service(now);
}
void MeterScreen::status(const dmm::Result &result, bool held, DataStatus status, bool relative, const char *mode) {
    const bool armed = mode && *mode; // A hold mode's cycle: its word, never "LIVE" for a held reading.
    const char *word = armed ? mode : "HOLD";
    // The link's state (NO DATA, STALE) first, else the shown reading's own (MeterText::caption):
    // the DMM's "no number yet" (NoReading) is neutral, only an overload or an unreadable reading alerts.
    const bool link = status == DataStatus::Stale || status == DataStatus::NoData;
    const auto reading = MeterText::state(result);
    const char *state = held ? (status == DataStatus::Stale ? MeterText::caption(status) : "")
                        : link ? MeterText::caption(status)
                        : armed ? ""
                        : reading == DataStatus::Overload ? tr(TextId::MeterOverload)
                        : reading == DataStatus::Ok ? tr(TextId::MeterLive) : MeterText::caption(reading);
    const bool alert = reading == DataStatus::Overload || (!link && MeterText::alert(reading));
    const auto tone = held || (!armed && alert) ? StatusTone::Alert
                      : link ? StatusTone::Warning
                      : armed || reading == DataStatus::NoReading ? StatusTone::Neutral // Waiting over live readings.
                      : StatusTone::Good;
    const bool prefix = held || armed;
    char text[96];
    // "HOLD / STALE REL"; a recording is said after the pill (ApplicationView::multimeter).
    std::snprintf(text, sizeof text, "%s%s%s%s", prefix ? word : "", prefix && *state ? " / " : "", state,
                  relative || result.peerRelative ? " REL" : "");
    host_.status(text, tone);
}
// The readings a second, for the status bar: counted over RateWindowUs of the readings' own clock and
// sequence, kept under HOLD (the digits stand still, the DMM does not), none without a live link.
void MeterScreen::rate(const dmm::Result &result, bool held, DataStatus status) {
    if (status != DataStatus::Ok) { rate_ = 0; rateFromUs_ = 0; return; }
    if (held) return;
    if (!rateFromUs_ || result.timestampUs < rateFromUs_ || result.sequence < rateFrom_) { rateFromUs_ = result.timestampUs; rateFrom_ = result.sequence; return; }
    const uint64_t elapsed = result.timestampUs - rateFromUs_;
    if (elapsed < RateWindowUs) return;
    const uint64_t count = result.sequence - rateFrom_;
    rate_ = uint8_t(std::min<uint64_t>(99, (count * 1000000 + elapsed / 2) / elapsed));
    rateFromUs_ = result.timestampUs; rateFrom_ = result.sequence;
}
void MeterScreen::update(const dmm::Result &result, bool held, DataStatus status,
                         const MeterContext &context) {
    // A menu over the DMM: only the state pill follows the readings. The body (its look, places,
    // reading, cards) waits for the DMM to show again, so nothing hidden comes back over the menu
    // and the menu's soft keys stay where it put them; the session and its statistics run on.
    recording_ = context.recording;
    log_ = context.log;
    rate(result, held, status);
    if (host_.overlayActive()) {
        this->status(result, held, status, context.relative && context.relative->matches(result), context.hold);
        return;
    }
    auto &elements = host_.elements();
    held_ = held;
    largeReading_ = context.largeReading;
    style(context.face, context.palette, context.appearance ? *context.appearance : MeterAppearance());
    // The measurements block's rows: MIN/MAX/AVG when shown (Statistics On, the statistics page) or
    // the trend; without them it shrinks (digital) or is absent (analog) and the rest closes up.
    const bool statisticsRows = context.display == 2 || context.showStatistics || context.display == 1;
    // The trend takes the whole measurements block: no bar graph there.
    const bool showBar = context.showBar && context.display != 2;
    if ((context.display == AnalogDisplay) != analog_ || statisticsRows != statistics_ || showBar != bar_ || (context.display == 2) != trend_) {
        statistics_ = statisticsRows;
        bar_ = showBar;
        trend_ = context.display == 2;
        layout(context.display == AnalogDisplay);
    }
    const bool relative = context.relative && context.relative->matches(result);
    this->status(result, held, status, relative, context.hold);
    host_.meterSummary().barUnit(context.showBarUnit); // Also over a held or no reading.
    feed(context.gauge ? *context.gauge : result, status, context.relative);
    const double reference = relative ? context.relative->reference().si : 0;
    const auto *statistics = context.statistics;
    // The digits and their unit (MeterText::shown: a resistance or capacitance in the prefix of its
    // magnitude, GitHub #168), the same for the digital and analog faces, a held reading and REL. The
    // Statistics display shows the reading too (or its state, or HOLD): AVG is on the bar (GitHub #218).
    char text[128];
    const char *shownUnit = nullptr;
    if (!MeterText::shown(result, text, sizeof text, shownUnit)) std::snprintf(text, sizeof text, "----.--");
    if (relative && result.primary.valid()) {
        const double measured = result.primary.si - reference;
        // The prefixed form at the reading's quantum.
        const auto prefix = dmm::DisplayPrefix::of(result);
        const char *prefixed = nullptr;
        if (prefix.format(measured, text, sizeof text, prefixed)) shownUnit = MeterText::unit(prefixed);
        else {
            NumericValue unit;
            const double factor = UnitParser::parse("1", result.unit, unit) ? unit.si : 1;
            std::snprintf(text, sizeof text, "--");
            const unsigned decimals = dmm::Resolution::decimals(result);
            const double value = result.primary.quantity == Quantity::Temperature
                ? dmm::TemperatureUnits::display(measured, result.unit, true) : measured / factor;
            if (!Decimal::fixed(value, decimals, text, sizeof text)) Decimal::number(value, text, sizeof text, 6);
            shownUnit = MeterText::unit(result.unit);
        }
    }
    // OL stands alone, centred (GitHub #185); the card keeps the range's unit.
    const auto state = MeterText::state(result);
    elements.text(ElementId::Unit, state == DataStatus::Overload ? "" : shownUnit);
    const auto function = context.selecting != dmm::Function::Unknown ? context.selecting : dmm::Functions::identify(result);
    // The high-voltage warning (GitHub #327): the W012 sign after the function sign, in its own colours on
    // every look (meta() places the jacks after it), and the digits and their unit in the warning colour
    // (Default: their own).
    const bool warning = context.voltageWarning;
    const auto warningColor = ColorValue::named(context.warningColor);
    const uint32_t digits = look_.color(MeterRole::Reading), unitColor = look_.color(MeterRole::Unit);
    Elements::textColor(elements.get(ElementId::Reading), warning ? warningColor.resolve(digits) : digits);
    Elements::textColor(elements.get(ElementId::Unit), warning ? warningColor.resolve(unitColor) : unitColor);
    host_.functionIcon().warning(warning);
    // The function as its sign; the row after it says only what the sign cannot: AC V.F.C. (the
    // ZT706S's third F1 position: V AC with its mark, as on the factory screen), RMS, and the jacks
    // to use (meta(): their drawing).
    const bool vfc = dmm::Functions::vfc(result);
    waiting_ = false; jackFunction_ = function; rms_ = result.trueRms; vfc_ = vfc;
    ranged_ = dmm::Functions::ranged(function); manual_ = result.range == dmm::RangeMode::Manual;
    display_ = context.display & 0xfU;
    host_.functionIcon().show(function, result.kind == dmm::Kind::DiodeWithBeeper, look_.color(MeterRole::Function));
    reading(text, state);
    // The cards in words: each key's group and the function it stands on; the card of the
    // recognised function's group accented (an unrecognised function selects none).
    host_.meterCards().show(function, vfc, result.currentInput, context.remembered);
    elements.text(ElementId::Measurements, "");
    host_.meterSummary().visible(context.display != 2);
    host_.meterTrend().visible(context.display == 2);
    if (context.display == 2) host_.meterTrend().update(context.history, context.nowUs, result.primary.quantity, reference, relative, result.peerRelative, result.unit);
    // DC current: the charge since the function was chosen, in the meta row's secondary slot (which
    // holds the AC frequency only), so it has its place in every layout, order and look.
    char charge[24] = "";
    if (context.charge && dmm::ChargeCounter::counts(function)) dmm::ChargeCounter::format(context.charge->ampereHours(), charge, sizeof charge);
    // MIN/MAX/AVG may leave out a unit the live reading shows beside its digits.
    const char *sharedUnit = state == DataStatus::Ok && !lv_obj_is_hidden(elements.get(ElementId::Unit))
                                 ? shownUnit : nullptr;
    const bool showDbm = context.selecting == dmm::Function::Unknown && (held || status == DataStatus::Ok);
    host_.meterSummary().update(result, context.display != 2 && (context.showStatistics || context.display == 1) ? statistics : nullptr,
                                look_.color(MeterRole::Mode), reference, relative, result.peerRelative, charge, sharedUnit, context.gauge, showDbm);
    if (trend_) { // "DC voltage" over "Range 2.5 V, AUTO" (and the AC frequency after it), from the summary's own texts.
        auto &summary = host_.meterSummary();
        const char *mode = lv_label_get_text(summary.rangeMode()), *value = lv_label_get_text(summary.reference());
        const char *second = lv_label_get_text(summary.secondary());
        // The longest that fits the header: with the word "Range", without it, then without the mode.
        char range[48] = "", line[72] = "";
        const lv_font_t *small = Elements::font(11);
        for (unsigned attempt = 0; attempt < 3; ++attempt) {
            if (attempt == 0 && *value) i18n::format<TextId::MeterRange>(range, sizeof range, value);
            else std::snprintf(range, sizeof range, "%s", value);
            if (*range && *mode && attempt < 2) i18n::format<TextId::TrendRangeMode>(line, sizeof line, range, mode);
            else std::snprintf(line, sizeof line, "%s", *range ? range : mode);
            if (*second) { const size_t used = std::strlen(line); std::snprintf(line + used, sizeof line - used, "%s%s", used ? "  " : "", second); }
            if (TextFit::width(line, small) <= MeterTrend::HeaderWidth) break;
        }
        host_.meterTrend().header(MeterText::function(result), line);
        // The hint line's window and display ("window 1 min", "view 3 of 4").
        char span[16];
        MeterTrend::spanText(dmm::History::SpanSeconds[context.history ? context.history->span() : dmm::History::DefaultSpan], span, sizeof span);
        i18n::format<TextId::HintWindowSpan>(spanHint_, sizeof spanHint_, span + (*span == '-'));
        i18n::format<TextId::HintViewOf>(viewHint_, sizeof viewHint_, i18n::Integer(long(context.display + (context.showStatistics ? 0 : 1))),
                                              i18n::Integer(long(Displays - (context.showStatistics ? 1 : 0)))); // Statistics On: no page of its own.
    }
    centre(); // With the secondary readings now known.
    meta(); // Its texts may have changed width.
    if (analog_) { // The range mode and the range under the dial's unit.
        auto &summary = host_.meterSummary();
        host_.dial().range(lv_label_get_text(summary.rangeMode()), look_.color(MeterRole::Mode),
                           lv_label_get_text(summary.reference()), look_.color(MeterRole::Range),
                           lv_label_get_text(summary.relativeReference()));
        host_.dial().marking(lv_label_get_text(summary.secondary()), look_.color(MeterRole::Secondary), lv_label_get_text(summary.dbm()));
        host_.dial().holdPlace(host_.theme().elements[Mode][unsigned(ElementId::Reading)].x + host_.functionIcon().ink() + SideGap, holdY_);
    }
}
} // namespace openosc::ui
