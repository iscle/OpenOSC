#include "openosc/ui/components/key_guide.hpp"
#include "openosc/generator/capabilities.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/marks.hpp"
#include "openosc/ui/components/meter_cards.hpp"
#include "openosc/ui/components/paint.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace openosc::ui {
namespace {
using Mode = MeasurementMode;
constexpr int Left = 9, TapX = 60, Gap = 6, Right = 310, RowX = 3, RowWidth = 309, StockTap = 148;
constexpr int Columns = Right - TapX - Gap; // The tap and the hold column together: shared by what each needs.
constexpr TextId AutoKeys[] = {TextId::AutoKeyQuick, TextId::AutoKeyClassic};
constexpr TextId Names[] = {TextId::WakeScope, TextId::WakeMeter, TextId::InstrumentGenerator};
constexpr TextId Shortcuts[] = {TextId::ShortcutCursorSettings, TextId::ShortcutMeasurements, TextId::ShortcutAcquisition,
                                TextId::SettingsRecordMemory, TextId::SettingsInterleaveCh1};
static_assert(sizeof Shortcuts / sizeof *Shortcuts == unsigned(ScopeKeys::Shortcut::Count));
void seconds(unsigned ms, char *output, size_t capacity) { // "1 s", "1.5 s".
    if (ms % 1000) std::snprintf(output, capacity, "%u.%u s", ms / 1000, ms % 1000 / 100);
    else std::snprintf(output, capacity, "%u s", ms / 1000);
}
// A text in the first of Full@12, Short@12, Short@11 that fits `width`; the last one else.
struct Fit { const lv_font_t *font; bool brief; };
template <class Text> Fit fit(int width, Text &&text) {
    const auto *face = Elements::font(12);
    if (TextFit::width(text(false), face) <= width) return {face, false};
    if (TextFit::width(text(true), face) <= width) return {face, true};
    return {Elements::font(11), true};
}
} // namespace
MeasurementMode KeyGuide::other(MeasurementMode instrument, unsigned key) {
    const unsigned shown = unsigned(instrument) % 3, next = (key ? 2u : 1u);
    unsigned others[2], n = 0;
    for (unsigned i = 0; i < 3; ++i) if (i != shown) others[n++] = i;
    return MeasurementMode(others[next - 1]);
}
SoftKeys KeyGuide::keys(MeasurementMode instrument) {
    SoftKeys k;
    k.keys[0] = {TextId::KeyShortcuts, TextId::HintEdit, true};
    for (unsigned i = 0; i < 2; ++i) k.keys[1 + i] = {TextId::KeyShowFor, Names[unsigned(other(instrument, i))], true};
    k.keys[3] = {TextId::KeyClose, TextId::Back, true};
    return k;
}
void KeyGuide::title(const Model &model, char *output, size_t capacity) {
    const char *name = tr(Names[unsigned(model.instrument) % 3]);
    if (model.instrument == Mode::Oscilloscope)
        std::snprintf(output, capacity, "%s, AUTO %s", name, tr(AutoKeys[unsigned(model.scope.automatic) % 2], i18n::Variant::Compact));
    else std::snprintf(output, capacity, "%s", name);
}
void KeyGuide::line(const Model &m, unsigned row, i18n::Variant v, Line &out) {
    static constexpr const char *Keys[] = {"F1", "F2", "F3", "F4", "MENU", "HOLD", "AUTO", "REL", "MODE"};
    out = {};
    const bool scope = m.instrument == Mode::Oscilloscope, meter = m.instrument == Mode::Multimeter;
    if (row < First) out.key = Keys[row];
    else if (scope) out.arrows = 3;                                   // One row: the arrows act on the card.
    else out.arrows = uint8_t((row == First) == meter ? 1 : 2);       // DMM: Up/Down first; GEN: Left/Right (the digit) first.
    const auto t = [&](TextId id) { return tr(id, v); };
    const auto tap = [&](const char *text) { std::snprintf(out.tap, sizeof out.tap, "%s", text); };
    const auto hold = [&](const char *text) { std::snprintf(out.hold, sizeof out.hold, "%s", text); };
    const auto both = [&](const char *first, const char *second) { std::snprintf(out.tap, sizeof out.tap, "%s, %s", first, second); };
    const auto timed = [&](const char *text, unsigned ms) { // A hold longer or shorter than the column's: "Power off (1.5 s)".
        char time[12];
        seconds(ms, time, sizeof time);
        if (ms == m.holdMs) hold(text);
        else std::snprintf(out.hold, sizeof out.hold, "%s (%s)", text, time);
    };
    hold("-");
    // Every screen alike: MENU held opens Settings, HOLD held saves a screenshot, REL held powers off.
    if (row == Menu) hold(t(TextId::SettingsPath));
    else if (row == Hold) hold(t(TextId::KeyScreenshot));
    else if (row == Rel) timed(t(TextId::ConfirmPowerOff), m.powerHoldMs);
    if (scope) {
        switch (row) {
        case F1: both(t(TextId::HintVoltsDiv), t(TextId::KeyNextTrace)); hold(t(TextId::Probe)); break;
        case F2: both(t(TextId::CardPosition), t(TextId::KeyNextTrace));
                 hold(t(m.scope.reset == ScopeKeys::Reset::Home ? TextId::ResetHomeView : TextId::ResetZoomPan)); break;
        case F3: both(t(TextId::CardTrigger), t(TextId::KeyNextMode)); hold(t(TextId::AnalyzeTriggerMidpoint)); break;
        case F4: both(t(TextId::CardCursor), t(TextId::KeyNextLine)); hold(t(Shortcuts[unsigned(m.scope.destination())])); break;
        case Menu: tap(t(TextId::KeyPanel)); break;
        case Hold: std::snprintf(out.tap, sizeof out.tap, "%s / %s", t(TextId::MsgRun), t(TextId::HoldRow)); break;
        case Auto: // Settings > Scope shortcuts > AUTO key.
            if (m.scope.automatic == ScopeKeys::Auto::Quick) { tap(t(TextId::KeyAutoSetup)); timed(t(TextId::KeyZoomPan), m.autoHoldMs); }
            else { tap(t(TextId::AnalyzeResetPan)); timed(t(TextId::KeyAutoSetup), m.autoHoldMs); }
            break;
        case Rel: tap(t(TextId::KeyNextPage)); break;
        case ModeKey: tap(t(TextId::KeyInstruments)); hold(t(TextId::InstrumentGenerator)); break;
        default: tap(t(TextId::KeyAdjustCard)); break;
        }
    } else if (meter) {
        switch (row) {
        case F1: case F2: case F3: case F4: { // The key's group; pressed again, its next function (left out of the Short line).
            const auto group = MeterGroups::title(row, m.currentInput);
            if (v == i18n::Variant::Full) both(group.text(), t(TextId::KeyNextFunction));
            else tap(group.text());
            break;
        }
        case Menu: tap(t(TextId::MeterMeasurement)); break;
        case Hold: tap(t(TextId::HoldRow)); break;
        case Auto: tap(t(TextId::HintRange)); timed(t(TextId::HintAutoRange), m.autoHoldMs); break;
        case Rel: tap(t(TextId::MeterRelative)); break;
        case ModeKey: tap(t(TextId::KeyInstruments)); hold(t(TextId::InstrumentGenerator)); break;
        case First: both(t(TextId::HintRange), t(TextId::HintWindow)); break; // A manual range, the trend's window, the picker's function.
        default: tap(t(TextId::MsgView)); break;
        }
    } else {
        // The frequency is edited on the screen itself: the arrows move the digit cursor and change
        // its digit, F2 changes the unit; F1 and F3 open the wave's and the level's panels.
        const auto output = [&] { std::snprintf(out.tap, sizeof out.tap, "%s: %s / %s", t(TextId::CardOutput), t(TextId::On), t(TextId::Off)); };
        switch (row) {
        case F1: tap(t(TextId::Wave)); break;
        case F2: std::snprintf(out.tap, sizeof out.tap, "%s: Hz / kHz / MHz", t(TextId::Frequency)); break;
        case F3: tap(t(generator::Capabilities::Levels ? TextId::Level : TextId::Amplitude)); break;
        case F4: case Hold: output(); break;
        case Menu: case Auto: case Rel: tap("-"); break;
        case ModeKey: tap(t(TextId::KeyInstruments)); hold(t(TextId::WakeMeter)); break;
        case First: std::snprintf(out.tap, sizeof out.tap, "%s: %s", t(TextId::Frequency), t(TextId::HintDigit)); break;
        default: std::snprintf(out.tap, sizeof out.tap, "%s: %s", t(TextId::Frequency), t(TextId::HintValue)); break;
        }
    }
}
void KeyGuide::show(lv_obj_t *parent, const Model &model, const MenuPalette &palette) {
    if (!parent) return;
    if (!object_) {
        object_ = lv_obj_create(parent);
        lv_obj_remove_style_all(object_);
        lv_obj_set_clickable(object_, false);
        lv_obj_set_scrollable(object_, false);
        lv_obj_add_event_cb(object_, draw, LV_EVENT_DRAW_MAIN, this);
        lv_obj_add_event_cb(object_, [](lv_event_t *event) {
            static_cast<KeyGuide *>(lv_event_get_user_data(event))->object_ = nullptr;
        }, LV_EVENT_DELETE, this);
    }
    model_ = model;
    model_.first = clamp(model.instrument, model.first);
    palette_ = palette;
    // The two columns share their room (every row counts: scrolling moves no column): each what its
    // widest text needs at the least (the Short version, condensed), the rest by what the whole
    // texts would take more. Each cell then shows the longest version its column holds.
    int taps = 0, holds = 0, leastTaps = 0, leastHolds = 0;
    const auto *face = Elements::font(12), *condensed = Elements::font(11);
    for (unsigned row = 0; row < rows(model_.instrument); ++row) {
        Line text;
        line(model_, row, i18n::Variant::Full, text);
        taps = std::max(taps, TextFit::width(text.tap, face));
        holds = std::max(holds, TextFit::width(text.hold, face));
        line(model_, row, i18n::Variant::Short, text);
        leastTaps = std::max(leastTaps, TextFit::width(text.tap, condensed));
        leastHolds = std::max(leastHolds, TextFit::width(text.hold, condensed));
    }
    const int spare = Columns - leastTaps - leastHolds, wanted = std::max(1, (taps - leastTaps) + (holds - leastHolds));
    tapWidth_ = int16_t(taps <= StockTap && holds <= Columns - StockTap ? StockTap // As designed where both fit there.
                        : taps + holds <= Columns ? taps + (Columns - taps - holds) / 2
                        : std::clamp(leastTaps + std::max(0, spare) * std::max(0, taps - leastTaps) / wanted, 80, Columns - 80));
#if defined(OPENOSC_TEXT_DIAGNOSTICS)
    for (unsigned row = 0; row < rows(model_.instrument); ++row) { // Every row, shown or not: none may be cut.
        Line full, brief;
        line(model_, row, i18n::Variant::Full, full);
        line(model_, row, i18n::Variant::Short, brief);
        const auto tap = fit(tapWidth_, [&](bool b) { return b ? brief.tap : full.tap; });
        const auto hold = fit(Columns - tapWidth_, [&](bool b) { return b ? brief.hold : full.hold; });
        auto policy = TextPolicy::single(tap.font);
        policy.critical = true;
        const auto check = [&](const char *component, const char *text, const lv_font_t *font, int width) {
            if (TextFit::width(text, font) <= width) return;
            TextChoice choice;
            choice.text = text; choice.font = font; choice.width = TextFit::width(text, font); choice.outcome = TextChoice::Outcome::Overflow;
            TextDiagnostics::report(component, TextCandidates::of(text), policy, choice, width, Pitch);
        };
        check("KeyGuide.tap", tap.brief ? brief.tap : full.tap, tap.font, tapWidth_);
        check("KeyGuide.hold", hold.brief ? brief.hold : full.hold, hold.font, Columns - tapWidth_);
    }
#endif
    lv_obj_set_pos(object_, 0, Top);
    lv_obj_set_size(object_, lv_obj_get_width(parent), HeaderHeight + Visible * Pitch);
    lv_obj_set_hidden(object_, false);
    lv_obj_invalidate(object_);
}
void KeyGuide::draw(lv_event_t *event) {
    const auto &self = *static_cast<KeyGuide *>(lv_event_get_user_data(event));
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(self.object_, &area);
    const auto &p = self.palette_;
    const auto &m = self.model_;
    const auto *small = Elements::font(11);
    // The columns' captions: KEY, TAP, HOLD and how long a hold is; a rule under them.
    char time[12], caption[48];
    seconds(m.holdMs, time, sizeof time);
    i18n::format<TextId::KeyHold>(caption, sizeof caption, time);
    const int TapWidth = self.tapWidth_, HoldX = TapX + TapWidth + Gap, HoldWidth = Columns - TapWidth;
    Paint::text(layer, tr(TextId::KeyKey), small, p.secondary, area.x1 + Left, area.y1, TapX - Left - 4);
    Paint::text(layer, tr(TextId::KeyTap), small, p.secondary, area.x1 + TapX, area.y1, TapWidth);
    Paint::text(layer, caption, small, p.secondary, area.x1 + HoldX, area.y1, HoldWidth);
    const lv_area_t rule = {lv_coord_t(area.x1 + RowX), lv_coord_t(area.y1 + HeaderHeight - 2), lv_coord_t(area.x1 + RowX + RowWidth + 4), lv_coord_t(area.y1 + HeaderHeight - 2)};
    Paint::box(layer, rule, p.frame);
    const unsigned count = rows(m.instrument);
    for (unsigned i = 0; i < unsigned(Visible) && m.first + i < count; ++i) {
        const int y = area.y1 + HeaderHeight + int(i) * Pitch;
        const bool selected = m.first + i == m.selected;
        if (selected) {
            const lv_area_t row = {lv_coord_t(area.x1 + RowX), lv_coord_t(y), lv_coord_t(area.x1 + RowX + RowWidth - 1), lv_coord_t(y + Pitch - 1)};
            Paint::box(layer, row, p.selection, 2, 1, p.accent);
        }
        Line full, brief;
        line(m, m.first + i, i18n::Variant::Full, full);
        line(m, m.first + i, i18n::Variant::Short, brief);
        // The key as printed on the instrument, in a cap just as wide as its name; the arrows as triangles.
        if (full.arrows) {
            int x = area.x1 + Left + (full.arrows == 3 ? 0 : 2);
            if (full.arrows & 1) { Marks::pair(layer, x, y + 5, true, p.text); x += Marks::PairWidth + 3; }
            if (full.arrows & 2) Marks::pair(layer, x, y + 5, false, p.text);
        } else {
            const int width = TextFit::width(full.key, small) + 8;
            const lv_area_t cap = {lv_coord_t(area.x1 + Left), lv_coord_t(y + 2), lv_coord_t(area.x1 + Left + width - 1), lv_coord_t(y + Pitch - 3)};
            Paint::box(layer, cap, selected ? p.selection : p.surface, 2, 1, p.secondary);
            Paint::text(layer, full.key, small, p.text, cap.x1, y + (Pitch - lv_font_get_line_height(small)) / 2, width, Paint::Align::Center);
        }
        const auto tap = fit(TapWidth, [&](bool b) { return b ? brief.tap : full.tap; });
        const auto hold = fit(HoldWidth, [&](bool b) { return b ? brief.hold : full.hold; });
        Paint::text(layer, tap.brief ? brief.tap : full.tap, tap.font, p.text, area.x1 + TapX, y + (Pitch - lv_font_get_line_height(tap.font)) / 2, TapWidth);
        Paint::text(layer, hold.brief ? brief.hold : full.hold, hold.font, p.accent, area.x1 + HoldX, y + (Pitch - lv_font_get_line_height(hold.font)) / 2, HoldWidth);
    }
    Scrollbar::draw(layer, area.x2 - 5, area.y1 + HeaderHeight, Visible * Pitch, m.first, Visible, count, p.frame, p.secondary);
}
} // namespace openosc::ui
