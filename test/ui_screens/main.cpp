// The main screens in every language of locales/languages.json, drawn by the real views
// (scripts/test_ui_screens.py builds and runs this): Scope with a record, its FFT and Trigger panel,
// the DMM digital, analog and live trend, the generator and its Wave panel, the Bode plot, results and table, the
// decoder's panel, table (Split, Decoder only with a CAN record, Detail) and strip with decoded events,
// the Scope's key hint line for each card, and a long notice.
// Gate for each language: no critical overflow (a setting, value, reading, state or warning that does
// not fit: ui::TextDiagnostics), no label clipped (one ending in an ellipsis is a name and allowed) or
// outside its parent or the screen, no text shortened by its buffer (i18n::truncations).
// argv[1]: the output directory (report.tsv; with --screenshots, <code>-<screen>.bmp).
#include "openosc/decode/protocols/types.hpp"
#include "openosc/decode/result.hpp"
#include "openosc/application/meter_picker.hpp"
#include "openosc/generator/capabilities.hpp"
#include "openosc/generator/waveform.hpp"
#include "openosc/ui/editors/frequency_editor.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/platform/input.hpp"
#include "openosc/ui/application_view.hpp"
#include "openosc/ui/components/menu_row.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include "openosc/ui/editors/decoder_properties.hpp"
#include "openosc/ui/editors/generator_editor.hpp"
#include "openosc/ui/editors/meter_properties.hpp"
#include "openosc/ui/editors/meter_voltage_warning_properties.hpp"
#include "openosc/ui/editors/trigger_editor.hpp"
#include "openosc/ui/editors/scope_editor.hpp"
#include "openosc/ui/editors/measurement_editor.hpp"
#include "openosc/acquisition/measurements.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace openosc;

namespace {
uint16_t screens[2][320 * 240];
const uint16_t *front = screens[0];
void flush(lv_display_t *display, const lv_area_t *, uint8_t *data) {
    front = reinterpret_cast<const uint16_t *>(data);
    lv_display_flush_ready(display);
}
std::string directory;
bool screenshots = false;
std::string language, screen;
struct Finding { std::string language, screen, component, reason, text; int boxWidth, width; };
std::vector<Finding> findings;
unsigned clipped = 0;

bool menuGlyphs(lv_display_t *display) {
    auto *panel = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(panel);
    lv_obj_set_size(panel, 320, 240);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    ui::MenuPalette palette;
    palette.text = 0xffffff;
    ui::MenuRow row;
    const auto drawsAboveLine = [&](int child) {
        lv_area_t bounds;
        lv_obj_get_coords(lv_obj_get_child(row.root(), child), &bounds);
        for (int y = bounds.y1 - 3; y < bounds.y1; ++y)
            for (int x = bounds.x1; x <= bounds.x2; ++x)
                if (front[y * 320 + x]) return true;
        return false;
    };
    const auto language = i18n::language();
    i18n::select(i18n::find("ru"));
    row.update(panel, 16, 22, "Й", "", false, palette);
    lv_refr_now(display);
    const bool accentVisible = drawsAboveLine(0);
    i18n::select(i18n::find("zh-CN"));
    row.update(panel, 16, 22, "", "制", false, palette);
    lv_refr_now(display);
    const bool cjkVisible = drawsAboveLine(1);
    i18n::select(language);
    lv_obj_delete(panel);
    return accentVisible && cjkVisible;
}

void bmp(const std::string &path) { // 24-bit, bottom-up rows.
    auto *file = std::fopen(path.c_str(), "wb");
    if (!file) return;
    const uint32_t size = 54 + 320 * 3 * 240;
    const uint8_t header[54] = {'B', 'M', uint8_t(size), uint8_t(size >> 8), uint8_t(size >> 16), 0, 0, 0, 0, 0, 54, 0, 0, 0,
                                40, 0, 0, 0, 0x40, 1, 0, 0, 240, 0, 0, 0, 1, 0, 24, 0};
    std::fwrite(header, 1, sizeof header, file);
    for (int y = 239; y >= 0; --y)
        for (int x = 0; x < 320; ++x) {
            const uint16_t p = front[y * 320 + x];
            const uint8_t bgr[3] = {uint8_t((p & 0x1F) << 3), uint8_t(((p >> 5) & 0x3F) << 2), uint8_t((p >> 11) << 3)};
            std::fwrite(bgr, 1, 3, file);
        }
    std::fclose(file);
}
bool visible(lv_obj_t *o) {
    for (; o; o = lv_obj_get_parent(o)) if (lv_obj_is_hidden(o)) return false;
    return true;
}
// Every visible label: its text within its box (wrapped within its height), the box within its parent
// (unless that lets children out) and the screen.
void labels(lv_obj_t *object) {
    if (!visible(object)) return;
    if (lv_obj_check_type(object, &lv_label_class)) {
        const char *text = lv_label_get_text(object);
        lv_area_t area, parent;
        lv_obj_get_coords(object, &area);
        lv_obj_get_coords(lv_obj_get_parent(object), &parent);
        const auto *font = lv_obj_get_style_text_font(object, LV_PART_MAIN);
        const auto mode = lv_label_get_long_mode(object);
        const bool wraps = mode == LV_LABEL_LONG_MODE_WRAP;
        const int w = lv_obj_get_content_width(object), h = lv_obj_get_content_height(object);
        if (text && *text && lv_obj_get_style_width(object, LV_PART_MAIN) != LV_SIZE_CONTENT) {
            const auto size = ui::TextFit::measure(text, font, wraps ? w : LV_COORD_MAX);
            if (size.x > w || (wraps && size.y > h)) {
                const bool dots = mode == LV_LABEL_LONG_MODE_DOTS;
                findings.push_back({language, screen, "label", dots ? "ellipsis" : "clipped", text, w, int(size.x)});
                clipped += !dots;
            }
        }
        // An empty label draws nothing (the DMM's secondary row under a reading at the screen's foot).
        const bool nothing = !(text && *text);
        const bool outside = !nothing && (area.x1 < 0 || area.y1 < 0 || area.x2 >= 320 || area.y2 >= 240);
        const bool escapes = !nothing && !lv_obj_is_overflow_visible(lv_obj_get_parent(object)) &&
                             (area.x1 < parent.x1 || area.y1 < parent.y1 || area.x2 > parent.x2 || area.y2 > parent.y2);
        if (outside || escapes) {
            findings.push_back({language, screen, "label", outside ? "outside screen" : "outside parent", text ? text : "", 0, 0});
            ++clipped;
        }
    }
    for (unsigned i = 0; i < lv_obj_get_child_count(object); ++i) labels(lv_obj_get_child(object, int32_t(i)));
}
void begin(const char *name) {
    screen = name;
    ui::TextDiagnostics::screen(name);
}
void shot(lv_display_t *display) {
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(display);
    labels(lv_screen_active());
    labels(lv_layer_top());
    if (screenshots) bmp(directory + "/" + language + "-" + screen + ".bmp");
}
// The translated GEN note must stay above the graticule even when the plot is square.
bool spectrumNote(ApplicationView &view, const char *expected) {
    auto *wave = view.element(ElementId::Waveform);
    const auto area = view.waveform().plotArea();
    const auto &model = view.waveform().model();
    if (!model.hasFrame() || !model.spectrum().valid || model.viewport().width != lv_area_get_width(&area) ||
        model.viewport().height != lv_area_get_height(&area)) return false;
    for (unsigned i = 0; i < lv_obj_get_child_count(wave); ++i) {
        auto *child = lv_obj_get_child(wave, int32_t(i));
        if (!visible(child) || !lv_obj_check_type(child, &lv_label_class) ||
            std::strcmp(lv_label_get_text(child), expected)) continue;
        lv_area_t note;
        lv_obj_get_coords(child, &note);
        return note.y1 == area.y1 && note.y2 <= area.y2 && note.x1 >= area.x1 && note.x2 <= area.x2 &&
               ui::TextFit::width(expected, lv_obj_get_style_text_font(child, LV_PART_MAIN)) <= lv_obj_get_content_width(child);
    }
    return false;
}
std::string cell(const char *text) {
    std::string out;
    for (const char *p = text; *p; ++p) out += *p == '\n' ? "\\n" : *p == '\t' ? "\\t" : std::string(1, *p);
    return out;
}
bool trendOverloads() {
    dmm::History history;
    history.push(1000, 1000000);
    history.overload(1300000);
    history.overload(1600000);
    history.push(3000, 1620000);
    const auto check = [&](bool expectEmptyGap) {
        bool emptyGap = false, mixed = false, low = false, high = false;
        for (unsigned i = 0; i < dmm::History::Columns; ++i) {
            dmm::History::Column column;
            if (!history.column(i, 1620000, column)) continue;
            if (column.empty()) {
                emptyGap |= column.overload;
                continue;
            }
            if (column.minimum < 1000 || column.maximum > 3000) return false;
            low |= column.minimum == 1000;
            high |= column.maximum == 3000;
            mixed |= column.overload;
        }
        return low && high && mixed && emptyGap == expectEmptyGap;
    };
    return check(true) &&
        history.span(dmm::History::DefaultSpan - 1) && check(true) &&
        history.span(dmm::History::DefaultSpan + 1) && check(false);
}
// The DMM's Base colors on the shell (GitHub #342): the top bar (its background as styled and as
// drawn, the FPS counter) and the F1-F4 cards on show.
uint32_t rgb(lv_color_t c) { return lv_color_to_int(c) & 0xffffff; }
double luminance(uint32_t c) {
    const auto channel = [](uint32_t v) { const double s = v / 255.0; return s <= .03928 ? s / 12.92 : std::pow((s + .055) / 1.055, 2.4); };
    return .2126 * channel(c >> 16 & 0xff) + .7152 * channel(c >> 8 & 0xff) + .0722 * channel(c & 0xff);
}
double contrast(uint32_t a, uint32_t b) {
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + .05) / (std::min(x, y) + .05);
}
lv_obj_t *findLabel(lv_obj_t *object, const char *text) {
    if (lv_obj_check_type(object, &lv_label_class) && !std::strcmp(lv_label_get_text(object), text)) return object;
    for (unsigned i = 0; i < lv_obj_get_child_count(object); ++i)
        if (auto *found = findLabel(lv_obj_get_child(object, int32_t(i)), text)) return found;
    return nullptr;
}
constexpr const char *Counter = "12 fps";
struct ShellLook {
    struct Card { bool shown; uint32_t fill, title, value; };
    uint32_t top = 0, counter = 0; // The counter: 0 while hidden.
    uint16_t drawn = 0;            // The bar's row 0 left of the counter: nothing else is drawn there.
    unsigned selected = 0;
    Card cards[ui::ParameterBar::Count]{};
    bool operator==(const ShellLook &o) const {
        if (top != o.top || drawn != o.drawn || counter != o.counter || selected != o.selected) return false;
        for (unsigned i = 0; i < ui::ParameterBar::Count; ++i) {
            const auto &a = cards[i], &b = o.cards[i];
            if (a.shown != b.shown || (a.shown && (a.fill != b.fill || a.title != b.title || a.value != b.value))) return false;
        }
        return true;
    }
    void print(const char *name) const {
        std::printf("  %s: top %06lx drawn %04x counter %06lx selected %u cards", name, (unsigned long)top, drawn, (unsigned long)counter, selected);
        for (const auto &c : cards)
            if (c.shown) std::printf(" [%06lx t%06lx v%06lx]", (unsigned long)c.fill, (unsigned long)c.title, (unsigned long)c.value);
            else std::printf(" [-]");
        std::puts("");
    }
};
ShellLook shellLook(ApplicationView &view, lv_display_t *display) {
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(display);
    ShellLook look;
    look.top = rgb(lv_obj_get_style_bg_color(lv_obj_get_parent(view.element(ElementId::Status)), LV_PART_MAIN));
    look.drawn = front[ui::StatusBarLayout::right(false) - 2]; // The bar's own colour: the free columns before the USB icon.
    auto *counter = findLabel(lv_screen_active(), Counter);
    look.counter = counter && visible(counter) ? rgb(lv_obj_get_style_text_color(counter, LV_PART_MAIN)) : 0;
    const auto &keys = view.softKeys();
    look.selected = keys.selected();
    for (unsigned i = 0; i < ui::ParameterBar::Count; ++i)
        look.cards[i] = {visible(keys.card(i)), keys.fill(i), rgb(lv_obj_get_style_text_color(keys.title(i), LV_PART_MAIN)),
                         rgb(lv_obj_get_style_text_color(keys.value(i), LV_PART_MAIN))};
    return look;
}
// Dark keeps the theme's shell. Amber and Paper colour the top bar and the cards, readable; a menu
// over the DMM keeps its own surface over that shell; the Scope and the generator show nothing of
// the palette, and the DMM shows it again on return. Card roles the user set stay theirs, and a
// Background override recolours the body only. Leaves the view as the screens after it expect:
// Dark, no overrides, the counter hidden, no generator output shown (GeneratorScreen keeps one).
bool meterPalettes(ApplicationView &view, lv_display_t *display, const Theme &theme) {
    using Styles = ui::MeterStyles;
    dmm::Result result;
    result.kind = dmm::Kind::Dc; result.range = dmm::RangeMode::Auto;
    result.primary = {-12.345, Quantity::Voltage, DataStatus::Ok};
    std::strcpy(result.mainText, "-12.345"); result.rawMagnitude = 12345; result.decimals = 3; std::strcpy(result.unit, "V");
    const ui::MeterProperties properties(result);
    unsigned palette = Styles::Dark;
    const MeterAppearance *appearance = nullptr;
    const auto reading = [&] {
        ui::MeterContext context;
        context.palette = palette;
        context.appearance = appearance;
        view.multimeter(result, false, DataStatus::Ok, context);
        view.multimeterStatus(result, false, DataStatus::Ok);
        return shellLook(view, display);
    };
    const auto open = [&](MeasurementMode mode) {
        ApplicationState state;
        state.mode = mode;
        view.measurement(state);
        return mode == MeasurementMode::Multimeter ? reading() : shellLook(view, display);
    };
    const auto menu = [&] {
        view.properties(properties, 0);
        return rgb(lv_obj_get_style_bg_color(view.menu(), LV_PART_MAIN));
    };
    bool ok = true;
    const auto fail = [&](const char *what, const ShellLook &look, const ShellLook *expected = nullptr) {
        std::printf("DMM Base colors on the shell FAILED: %s (palette %s)\n", what, Styles::paletteName(palette));
        look.print("shown");
        if (expected) expected->print("expected");
        ok = false;
    };
    const auto same = [&](const char *what, const ShellLook &look, const ShellLook &expected) {
        if (!(look == expected)) fail(what, look, &expected);
    };
    const uint32_t highlight = theme.elements[unsigned(MeasurementMode::Multimeter)][unsigned(ElementId::Parameters)].color;
    const auto drawn = [](uint32_t color) { return lv_color_to_u16(lv_color_hex(color)); };

    view.build(theme);
    view.counter(true, Counter);
    const auto dark = open(MeasurementMode::Multimeter);
    if (dark.top != theme.panel || dark.drawn != drawn(theme.panel) || dark.counter != theme.foreground) fail("Dark top bar", dark);
    for (unsigned i = 0; i < ui::ParameterBar::Count; ++i) {
        const uint32_t fill = dark.cards[i].fill;
        if (dark.cards[i].shown && (i == dark.selected ? fill != highlight : fill != theme.panel && fill != theme.grid)) {
            fail("Dark cards", dark); break;
        }
    }
    const uint32_t surface = menu(); // The menu's own surface over the Dark DMM.

    for (const unsigned scheme : {unsigned(Styles::Amber), unsigned(Styles::Paper)}) {
        palette = scheme; appearance = nullptr;
        const auto shown = open(MeasurementMode::Multimeter);
        const auto look = view.meterLook();
        const auto &p = look.palette;
        if (shown.top != p.background || shown.drawn != drawn(p.background)) fail("the top bar is not in the palette's background", shown);
        if (!shown.counter || contrast(shown.counter, shown.top) < 3)
            fail("the top bar's counter is missing or not readable on it", shown);
        if (look.color(MeterRole::CardSelection) == highlight) fail("the card selection kept the theme's highlight", shown);
        if (shown.cards[shown.selected].fill != look.color(MeterRole::CardSelection)) fail("the selected card is not in Card selection", shown);
        for (const auto &card : shown.cards) {
            if (!card.shown) continue;
            if (card.fill == theme.panel || card.fill == theme.grid) { fail("a card kept the theme's fill", shown); break; }
            if (contrast(card.title, card.fill) < 3 || contrast(card.value, card.fill) < 3) { fail("a card's text is not readable", shown); break; }
        }
        // A menu: its own surface; the top bar and the cards stay the DMM's, under it and after it.
        if (menu() != surface) fail("the menu's surface follows the palette", shellLook(view, display));
        same("the shell under a menu", shellLook(view, display), shown);
        same("the DMM after a menu", open(MeasurementMode::Multimeter), shown);
        // The Scope and the generator: the theme's bar, no palette colour on a card; the DMM again: the palette.
        const uint32_t own[] = {p.background, p.panel, p.line, p.ink, p.muted, p.accent};
        const auto palettes = [&](uint32_t c) { return std::find(std::begin(own), std::end(own), c) != std::end(own); };
        for (const auto mode : {MeasurementMode::Oscilloscope, MeasurementMode::Generator}) {
            const auto other = open(mode);
            bool foreign = other.top != theme.panel || other.drawn != drawn(theme.panel) || other.counter != theme.foreground;
            for (const auto &card : other.cards) foreign |= card.shown && (palettes(card.fill) || palettes(card.title) || palettes(card.value));
            if (foreign) fail(mode == MeasurementMode::Oscilloscope ? "the Scope after the DMM" : "the generator after the DMM", other);
            same("the DMM on return", open(MeasurementMode::Multimeter), shown);
        }

        // The user's card roles stay theirs; Background recolours the body, never the top bar.
        MeterAppearance custom;
        const uint32_t selection = 0xd03050, text = scheme == Styles::Paper ? 0x101010 : 0xf0f0f0;
        const uint32_t active = 0x30a0d0, inactive = 0x708090, body = 0x405060;
        const auto set = [&](MeterRole role, uint32_t c) {
            custom[role].setColor(ColorValue{ColorValue::Custom, uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)});
        };
        set(MeterRole::CardSelection, selection); set(MeterRole::CardText, text);
        set(MeterRole::CardActive, active); set(MeterRole::CardInactive, inactive); set(MeterRole::Background, body);
        appearance = &custom;
        const auto overridden = reading();
        const auto &mine = view.meterLook();
        if (mine.color(MeterRole::CardSelection) != selection || mine.color(MeterRole::CardText) != text ||
            mine.color(MeterRole::CardActive) != active || mine.color(MeterRole::CardInactive) != inactive ||
            mine.color(MeterRole::Background) != body)
            fail("a role the user set gave way to the palette", overridden);
        if (overridden.top != shown.top || overridden.drawn != shown.drawn || overridden.counter != shown.counter)
            fail("overrides moved the top bar", overridden, &shown);
        if (overridden.cards[overridden.selected].fill != selection) fail("the selected card is not in the user's Card selection", overridden);
        for (unsigned i = 0; i < ui::ParameterBar::Count; ++i) { // Card text where the cards keep it readable.
            const auto &card = overridden.cards[i];
            if (card.shown && i != overridden.selected && card.value != ui::ParameterBar::readable(text, card.fill)) {
                fail("a card's text is not in the user's Card text", overridden); break;
            }
        }
        // Dark: the theme's top bar, the user's selection kept; without the overrides, Dark exactly.
        palette = Styles::Dark;
        const auto back = reading();
        if (back.top != dark.top || back.drawn != dark.drawn || back.counter != dark.counter) fail("Dark after the palette", back, &dark);
        if (back.cards[back.selected].fill != selection) fail("Dark lost the user's Card selection", back);
        appearance = nullptr;
        same("Dark after the overrides", reading(), dark);
    }
    view.counter(false, "");
    if (ok) std::puts("DMM Base colors: Amber and Paper colour the top bar and cards; Dark, overrides, menus, Scope and GEN keep theirs");
    return ok;
}
// The DMM in words and drawings (the redesign): the cards name each key's group and function, the
// jacks' drawing fills COM and the function's own jack and nothing else, the function list stands
// over the pressed key and goes by itself, the lead notice shows only where the red lead has to
// move, never over the function sign, and is an Advisory tip; the key hints follow the display and a
// manual range. `screen(name)` starts a screenshot's scene. Leaves the DMM showing `volts`.
template <class Begin>
bool meterRedesign(ApplicationView &view, lv_display_t *display, const std::string &language, const dmm::Result &volts,
                   const dmm::Result &mains, const dmm::Statistics &statistics, bool hinted, Begin &&screen) {
    using F = dmm::Function;
    using J = dmm::Jack;
    bool ok = true;
    const auto fail = [&](const char *scene, const char *what) {
        std::printf("%s %s FAILED: %s\n", language.c_str(), scene, what);
        ok = false;
    };
    const auto make = [&](dmm::Kind kind, Quantity quantity, const char *unit, double si, const char *digits, bool currentInput = false) {
        dmm::Result r = volts;
        r.kind = kind; r.primary = {si, quantity, DataStatus::Ok}; r.currentInput = currentInput; r.trueRms = kind == dmm::Kind::Ac;
        std::strcpy(r.mainText, digits); std::strcpy(r.unit, unit); std::strcpy(r.rawUnit, unit);
        return r;
    };
    ui::MeterContext context; // No statistics: the ones at hand are of the volts above.
    (void)statistics;
    const auto show = [&](const dmm::Result &r) {
        view.multimeter(r, false, DataStatus::Ok, context);
        view.multimeterStatus(r, false, DataStatus::Ok);
    };
    const auto text = [&](lv_obj_t *label) { return lv_label_get_text(label); };
    // Each function: the card of its key accented, its words on it, COM and its own jack filled.
    struct Case { const char *scene; dmm::Result result; F function; unsigned key; J jack; const char *word; TextId name; };
    const Case cases[] = {
        {"dmm-keys-ohms", make(dmm::Kind::Resistance, Quantity::Resistance, "kOhm", 10600, "10.600"), F::Resistance, 1, J::Volts, nullptr, TextId::FunctionResistance},
        {"dmm-keys-continuity", make(dmm::Kind::Continuity, Quantity::Resistance, "Ohm", 12.3, "012.3"), F::Continuity, 1, J::Volts, nullptr, TextId::FunctionContinuity},
        {"dmm-keys-capacitance", make(dmm::Kind::Capacitance, Quantity::Capacitance, "nF", 10e-9, "10.00"), F::Capacitance, 1, J::Volts, nullptr, TextId::FunctionCapacitance},
        {"dmm-keys-amps", make(dmm::Kind::Dc, Quantity::Current, "A", 1.234, "1.234"), F::CurrentDc, 2, J::TenAmps, "DC A", TextId::Count},
        {"dmm-keys-amps-ac", make(dmm::Kind::Ac, Quantity::Current, "A", 1.234, "1.234"), F::CurrentAc, 2, J::TenAmps, "AC A", TextId::Count},
        {"dmm-keys-milliamps", make(dmm::Kind::Dc, Quantity::Current, "mA", .01234, "12.34", true), F::MilliampsDc, 3, J::Milliamps, "DC mA", TextId::Count},
        {"dmm-keys-millivolts", make(dmm::Kind::Ac, Quantity::Voltage, "mV", .1234, "123.4"), F::MillivoltsAc, 3, J::Volts, "AC mV", TextId::Count},
        {"dmm-keys-temperature", make(dmm::Kind::Dc, Quantity::Temperature, "degC", 296.65, "23.5"), F::Temperature, 3, J::Volts, nullptr, TextId::FunctionThermocouple},
    };
    const auto &keys = view.softKeys();
    const auto &jacks = view.meterJacks();
    const auto filledRight = [&](F function, J live) {
        for (unsigned j = 0; j < dmm::Terminals::Jacks; ++j)
            if (jacks.filled(J(j)) != (J(j) == J::Common || J(j) == live)) return false;
        return jacks.function() == function;
    };
    for (const auto &c : cases) {
        screen(c.scene);
        show(c.result);
        
        shot(display);
        if (keys.selected() != c.key) fail(c.scene, "the card of the function's key is not the selected one");
        const char *value = text(keys.value(c.key));
        bool worded = c.word && !std::strcmp(value, c.word);
        if (!c.word) // One of the name's versions, whole.
            for (const auto variant : {i18n::Variant::Full, i18n::Variant::Short, i18n::Variant::Compact}) worded |= !std::strcmp(value, tr(c.name, variant));
        if (!worded) fail(c.scene, "the selected card does not name the function");
        for (unsigned i = 0; i < ui::ParameterBar::Count; ++i)
            if (!*text(keys.title(i)) || !*text(keys.value(i))) fail(c.scene, "a card has no title or no function");
        if (!jacks.visible() || !filledRight(c.function, c.jack)) fail(c.scene, "the jacks drawn are not COM and the function's own");
        if (c.function == F::MilliampsDc && std::strcmp(text(keys.title(3)), tr(TextId::MeterKeyMilliamps)))
            fail(c.scene, "F4 does not name mA while the DMM reports its current input");
    }
    // The analog dial with a current function; the normal reading size (the unit beside the digits).
    screen("dmm-analog-milliamps");
    context.display = 3;
    show(cases[5].result);
    
    shot(display);
    if (!jacks.visible() || !filledRight(F::MilliampsDc, J::Milliamps)) fail("dmm-analog-milliamps", "the dial's jacks are not COM and mA");
    context.display = 0;
    screen("dmm-normal-amps");
    context.largeReading = false;
    show(cases[3].result);
    
    shot(display);
    if (!jacks.visible() || !filledRight(F::CurrentDc, J::TenAmps)) fail("dmm-normal-amps", "the jacks are not COM and 10A");
    context.largeReading = true;
    // AC V.F.C. with RMS over a dangerous voltage: the fullest sign row there is. The drawing, or
    // (no room) the jacks as text; never both, never neither.
    screen("dmm-vfc-high-voltage");
    auto vfc = mains;
    vfc.vfc = true;
    context.voltageWarning = true;
    show(vfc);
    
    shot(display);
    {
        const char *row = text(view.element(ElementId::Details));
        const bool worded = std::strstr(row, "COM+V") != nullptr;
        if (jacks.visible() == worded || !std::strstr(row, "VFC") || !std::strstr(row, "RMS")) fail("dmm-vfc-high-voltage", "VFC, RMS and the jacks (drawn or as text) are not all there");
        if (std::strcmp(text(keys.value(0)), "AC V VFC")) fail("dmm-vfc-high-voltage", "the F1 card does not say AC V VFC");
    }
    screen("dmm-vfc-high-voltage-analog");
    context.display = 3;
    show(vfc);
    
    shot(display);
    context.display = 0;
    context.voltageWarning = false;
    // An unrecognised function: no jack in use, no card selected.
    {
        auto unknown = volts;
        unknown.kind = dmm::Kind::Unknown;
        show(unknown);
        bool any = false;
        for (unsigned j = 0; j < dmm::Terminals::Jacks; ++j) any |= jacks.filled(J(j));
        if (any || jacks.visible() || keys.selected() < ui::ParameterBar::Count) fail("dmm", "an unknown function shows a jack in use or a selected card");
    }
    // DMM: remember function: the idle keys name the function they return to, only one of their own.
    {
        const F remembered[ui::MeterGroups::CommandGroups] = {F::VoltageAc, F::Diode, F::CurrentAc, F::Temperature, F::Resistance};
        context.remembered = remembered;
        show(volts);
        const bool own = !std::strcmp(text(keys.value(2)), "AC A") && view.meterCards().entry(1).function == F::Diode &&
                         view.meterCards().entry(3).function == F::Temperature && view.meterCards().entry(0).function == F::VoltageDc;
        context.remembered = nullptr;
        show(volts);
        if (!own || std::strcmp(text(keys.value(2)), "DC A")) fail("dmm", "the idle cards do not follow the remembered functions");
    }
    
    // The function picker over the pressed key: its group with units, the candidate highlighted and
    // named on the key, the picker's keys on the hint line; above the hint line, clear of the
    // reading's digits, nothing dimmed. Its countdown runs; it goes when dismissed (the controller
    // takes the candidate: MeterPicker).
    const auto &list = view.functionList();
    const auto pick = [&](unsigned key, unsigned selected, bool currentInput = false) {
        return view.meterPicker(key, selected, currentInput, false, lv_tick_get(), MeterPicker::TakeMs);
    };
    const auto digits = [&] { return view.meterDigits(); }; // The reading's ink, to its baseline.
    screen("dmm-picker");
    show(volts);
    const bool listed = pick(1, 1);
    shot(display);
    {
        lv_area_t box{}, card{};
        if (list.object()) lv_obj_get_coords(list.object(), &box);
        lv_obj_get_coords(keys.card(1), &card);
        const auto ink = digits();
        const int hintY = view.keyHintBar().object() ? lv_obj_get_y(view.keyHintBar().object()) : 240;
        if (!listed || !list.visible() || list.key() != 1 || list.count() != 4 || list.selected() != 1 || list.entry(1).function != F::Continuity)
            fail("dmm-picker", "the list is not F2's four functions with Continuity highlighted");
        else if (box.y2 >= card.y1 || box.y2 >= hintY || box.x1 < 0 || box.x2 > 319 || box.y1 < ui::ScreenLayout::Top)
            fail("dmm-picker", "the list is not above its key and the hint line, on the screen");
        else if (box.x1 <= ink.x2 && box.x2 >= ink.x1 && box.y1 <= ink.y2 && box.y2 >= ink.y1)
            fail("dmm-picker", "the list covers the reading's digits");
        if (keys.selected() != 1 || std::strcmp(text(keys.value(1)), tr(TextId::FunctionContinuity)))
            fail("dmm-picker", "the F2 card does not name the candidate");
        const auto &hints = view.keyHintBar();
        if (!view.keyHintsShowing() || hints.parts() != 4 || std::strcmp(hints.action(0), tr(TextId::HintNextFunction)) || std::strcmp(hints.action(3), tr(TextId::HintCancel)))
            fail("dmm-picker", "the hint line does not name the picker's four keys");
        if (std::strcmp(ui::FunctionList::unit(list.entry(1), false), tr(TextId::PickerBeep)) || std::strcmp(ui::FunctionList::unit(list.entry(3), false), "F"))
            fail("dmm-picker", "the rows' units are not the functions'");
    }
    show(volts); // The readings go on beside it.
    view.service(lv_tick_get() + MeterPicker::TakeMs / 2);
    if (!list.visible() || list.remaining() < 400 || list.remaining() > 600) fail("dmm-picker", "the countdown is not half way after half its time");
    view.service(lv_tick_get() + 2 * MeterPicker::TakeMs);
    if (!list.visible() || list.remaining()) fail("dmm-picker", "the countdown did not run out (the list is the controller's to close)");
    view.dismissMeterPicker();
    show(volts);
    if (list.visible() || keys.selected() != 0 || view.meterCards().entry(1).function != F::Resistance)
        fail("dmm-picker", "the list or its candidate stayed after it was dismissed");
    if (view.keyHintBar().parts() == 4 && !std::strcmp(view.keyHintBar().action(0), tr(TextId::HintNextFunction))) fail("dmm-picker", "the picker's hints stayed");
    screen("dmm-picker-volts");
    show(volts);
    pick(0, 1);
    shot(display);
    if (!list.visible() || list.key() != 0 || list.selected() != 1 || std::strcmp(text(keys.value(0)), "AC V")) fail("dmm-picker-volts", "the list is not F1's with AC highlighted");
    view.dismissMeterPicker();
    screen("dmm-picker-millivolts");
    show(cases[6].result);
    pick(3, 2);
    shot(display);
    if (!list.visible() || list.key() != 3 || list.count() != 3 || list.selected() != 2 || list.entry(2).function != F::Temperature)
        fail("dmm-picker-millivolts", "the list is not F4's three with the thermocouple highlighted");
    else if (std::strcmp(view.keyHintBar().action(view.keyHintBar().parts() - 1), tr(TextId::HintCancel)))
        fail("dmm-picker-millivolts", "F4's list does not name its cancel key");
    // The current input's F4 lists two functions: no third row; no fifth key.
    if (pick(3, 2, true) || list.visible()) fail("dmm-picker", "a row its key does not list was shown");
    if (pick(4, 0)) fail("dmm-picker", "a key that is none opened a list");
    view.dismissMeterPicker();
    {   // MeterPicker: the same key goes round, Up/Down stop at the ends, each key restarts the countdown.
        MeterPicker picker;
        picker.open(1, 4, 3, 1000);
        picker.next(1100);
        const bool wraps = picker.index() == 0 && picker.since() == 1100;
        picker.move(-1, 1200);
        const bool stops = picker.index() == 0 && !picker.due(1200 + MeterPicker::TakeMs - 1) && picker.due(1200 + MeterPicker::TakeMs);
        picker.move(1, 1300);
        const bool moves = picker.index() == 1 && MeterPicker::cancelKey(1) == 3 && MeterPicker::cancelKey(3) == 0;
        picker.close();
        if (!wraps || !stops || !moves || picker.shown() || picker.due(100000)) fail("dmm-picker", "MeterPicker's keys or countdown are wrong");
    }
    // The lead notice: V to mA and to 10A (with the caution), back to V (without), under the
    // high-voltage sign; never for the same jack or an unknown function; an Advisory tip.
    const auto &notice = view.leadNoticeView();
    const auto clear = [&](const char *scene) { // Of the function sign, the status bar and the keys.
        lv_area_t box{}, sign{}, bar{};
        lv_obj_get_coords(notice.object(), &box);
        lv_obj_get_coords(view.functionIcon().object(), &sign);
        lv_obj_get_coords(view.element(ElementId::Parameters), &bar);
        if (box.y1 <= sign.y2 || box.y1 < ui::ScreenLayout::Top || box.y2 >= bar.y1) fail(scene, "the lead notice covers the function sign, the status bar or the keys");
        const int hintY = view.keyHintBar().object() && view.keyHintsShowing() ? lv_obj_get_y(view.keyHintBar().object()) : 240;
        if (box.y2 >= hintY) fail(scene, "the lead notice covers the hint line");
        // WCAG AA for the caution's sentence, against the notice's panel.
        if (notice.cautioned() && ui::ParameterBar::contrast(notice.cautionColor(), notice.panelColor()) < ui::LeadNotice::TextContrast)
            fail(scene, "the lead notice's caution has less than 4.5:1 against its panel");
    };
    struct Lead { const char *scene; const dmm::Result *result; F from, to; J jack; bool caution; };
    const Lead leads[] = {{"dmm-leads", &cases[5].result, F::VoltageDc, F::MilliampsDc, J::Milliamps, true},
                          {"dmm-leads-10a", &cases[3].result, F::Resistance, F::CurrentDc, J::TenAmps, true},
                          {"dmm-leads-volts", &volts, F::MilliampsAc, F::VoltageDc, J::Volts, false}};
    for (const auto &lead : leads) {
        screen(lead.scene);
        show(*lead.result);
        
        const bool shown = view.leadNotice(lead.from, lead.to, lv_tick_get());
        shot(display);
        if (!shown || !notice.visible()) { fail(lead.scene, "no lead notice"); continue; }
        bool right = notice.cautioned() == lead.caution;
        for (unsigned j = 0; j < dmm::Terminals::Jacks; ++j) right &= notice.jacks().filled(J(j)) == (J(j) == J::Common || J(j) == lead.jack);
        if (!right) fail(lead.scene, "the notice's jacks or its caution are not the new function's");
        clear(lead.scene);
        view.dismissLeadNotice(); // Any key.
        if (notice.visible()) fail(lead.scene, "the notice was not dismissed");
    }
    screen("dmm-leads-high-voltage"); // 230 V on the probes while the function goes to mA: the sign stays in sight.
    context.voltageWarning = true;
    show(mains);
    
    view.leadNotice(F::VoltageAc, F::MilliampsAc, lv_tick_get());
    shot(display);
    if (!notice.visible()) fail("dmm-leads-high-voltage", "no lead notice");
    else clear("dmm-leads-high-voltage");
    show(mains); // The readings go on under it.
    const bool stays = notice.visible();
    view.service(lv_tick_get() + ApplicationView::LeadNoticeMs + 1);
    const bool expired = !notice.visible();
    const bool same = view.leadNotice(F::VoltageDc, F::Resistance, lv_tick_get()) || view.leadNotice(F::MilliampsDc, F::MilliampsAc, lv_tick_get());
    const bool unknown = view.leadNotice(F::Unknown, F::CurrentDc, lv_tick_get()) || view.leadNotice(F::VoltageDc, F::Unknown, lv_tick_get());
    view.tooltips(Tooltips::set(0, Tooltip::Advisory, false));
    const bool hidden = !view.leadNotice(F::VoltageDc, F::CurrentDc, lv_tick_get());
    view.tooltips(0);
    view.leadNotice(F::VoltageDc, F::CurrentDc, lv_tick_get());
    view.tooltips(Tooltips::set(0, Tooltip::Advisory, false)); // Switched off while one shows: gone at once.
    const bool withdrawn = !notice.visible();
    view.tooltips(0);
    if (!stays || !expired || same || unknown || !hidden || !withdrawn) {
        std::printf("%s lead notice FAILED: stays over new readings %d, expired %d, shown for the same jack %d, for an unknown function %d, "
                    "hidden with Advisory off %d, withdrawn when switched off %d\n", language.c_str(), stays, expired, same, unknown, hidden, withdrawn);
        ok = false;
    }
    context.voltageWarning = false;
    // Every digital order (Settings > Layout): the list beside its key and the notice between the
    // status bar and the keys wherever they stand, the function sign never covered. An order that
    // leaves the notice no rows clear of the sign shows none (the list then).
    {
        const auto stock = view.digitalArrangement();
        const auto analogOrder = view.analogArrangement();
        using B = DigitalBlock;
        static constexpr B orders[][3] = {{B::Buttons, B::Reading, B::Measurements}, {B::Buttons, B::Measurements, B::Reading},
                                          {B::Measurements, B::Reading, B::Buttons}, {B::Reading, B::Buttons, B::Measurements},
                                          {B::Measurements, B::Buttons, B::Reading}};
        unsigned index = 0;
        for (const auto &order : orders) {
            auto arranged = stock;
            for (unsigned slot = 0; slot < 3; ++slot) arranged.place(slot, order[slot]);
            view.meterArrangement(arranged, analogOrder);
            char name[40];
            std::snprintf(name, sizeof name, "dmm-order%u-leads", ++index);
            screen(name);
            show(cases[3].result);
            
            const bool shown = view.leadNotice(F::VoltageDc, F::CurrentDc, lv_tick_get());
            shot(display);
            lv_area_t bar{};
            lv_obj_get_coords(view.element(ElementId::Parameters), &bar);
            if (shown) {
                lv_area_t box{}, sign{};
                lv_obj_get_coords(notice.object(), &box);
                lv_obj_get_coords(view.functionIcon().object(), &sign);
                const bool overSign = box.y1 <= sign.y2 && box.y2 >= sign.y1;
                const bool overKeys = box.y1 < bar.y1 + ui::ScreenLayout::ButtonsHeight && box.y2 >= bar.y1;
                if (overSign || overKeys || box.y1 < ui::ScreenLayout::Top || box.y2 > 239) fail(name, "the lead notice covers the function sign or the keys, or leaves the screen");
            }
            view.dismissLeadNotice();
            std::snprintf(name, sizeof name, "dmm-order%u-picker", index);
            screen(name);
            const bool listed = pick(2, 0);
            shot(display);
            lv_area_t box{};
            if (list.object()) lv_obj_get_coords(list.object(), &box);
            const bool overKeys = box.y1 < bar.y1 + ui::ScreenLayout::ButtonsHeight && box.y2 >= bar.y1;
            if (!listed || overKeys || box.y1 < ui::ScreenLayout::Top || box.y2 > 239) fail(name, "the function list is not beside its key, on the screen");
            const auto ink = digits();
            if (listed && box.x1 <= ink.x2 && box.x2 >= ink.x1 && box.y1 <= ink.y2 && box.y2 >= ink.y1) fail(name, "the function list covers the reading's digits");
            view.dismissMeterPicker();
            if (!shown) std::printf("%s %s: no room for the lead notice clear of the function sign in this order\n", language.c_str(), name);
        }
        view.meterArrangement(stock, analogOrder);
    }
    // The key hints: with the first reading (`hinted`), again when the range becomes manual, and on
    // another display; not for another function.
    ApplicationState state;
    view.measurement(state); // Through the Scope: the DMM says its keys when it comes in front.
    state.mode = MeasurementMode::Multimeter;
    view.measurement(state);
    screen("dmm-hint");
    show(volts);
    shot(display);
    const auto &bar = view.keyHintBar();
    const bool automatic = view.keyHintsShowing() && bar.parts() == 3 && !std::strcmp(bar.action(0), tr(TextId::MsgView));
    
    show(cases[0].result);
    const bool quiet = view.keyHintsShowing(); // The row is permanent: another function keeps its line.
    screen("dmm-hint-manual");
    auto manual = volts;
    manual.range = dmm::RangeMode::Manual;
    show(manual);
    shot(display);
    const bool ranged = view.keyHintsShowing() && bar.parts() == 4 && bar.width() <= 310;
    
    if (!hinted || !automatic || !quiet || !ranged) {
        std::printf("%s DMM key hints FAILED: with the first reading %d, automatic range %d (%u parts), kept on another function %d, "
                    "manual range %d (%u parts, %d px)\n", language.c_str(), hinted, automatic, bar.parts(), quiet, ranged, bar.parts(), bar.width());
        ok = false;
    }
    show(volts);
    
    return ok;
}
// Check the generator's localized output state (#403) before the first snapshot, after an update,
// and after switching languages. The top badge also shows communication and hardware status.
bool generatorStates(ApplicationView &view, const Theme &theme) {
    const auto badge = [&] { return lv_label_get_text(view.element(ElementId::Status)); };
    const auto output = [&] { return lv_label_get_text(view.softKeys().value(3)); };
    bool ok = true;
    const auto expectText = [&](const char *what, const char *shown, const char *expected) {
        if (std::strcmp(shown, expected) == 0) return;
        std::printf("Generator state FAILED: %s shows \"%s\", expected \"%s\"\n", what, shown, expected);
        ok = false;
    };
    const auto expect = [&](const char *what, const char *shown, TextId id) { expectText(what, shown, tr(id)); };
    const auto card = [&](const char *what, TextId id) { expectText(what, output(), tr(id, i18n::Variant::Short)); }; // "ON", as the pill's short word.
    ApplicationState state;
    state.mode = MeasurementMode::Generator;
    const auto open = [&](const char *code) { // Settings > Language rebuilds the view.
        i18n::select(i18n::find(code));
        view.build(theme);
        view.measurement(state);
    };
    const auto language = i18n::language();
    open("de");
    expect("the placeholder badge", badge(), TextId::GeneratorState);
    card("the placeholder Output card", TextId::GeneratorOutputOff);
    generator::Snapshot snapshot;
    snapshot.status = DataStatus::Ok;
    snapshot.enabled = true;
    view.generator(snapshot);
    const auto pill = [&] { return view.generatorOutputPill() ? lv_label_get_text(view.generatorOutputPill()) : ""; };
    const auto lit = [&](bool on) {
        if (view.softKeys().lit(3) == on) return;
        std::printf("Generator state FAILED: the Output card is %s\n", on ? "not filled while the output is on" : "filled while the output is off");
        ok = false;
    };
    expect("the badge", badge(), TextId::GeneratorState);
    card("the Output card", TextId::GeneratorOutputOn);
    expect("the output pill", pill(), TextId::GeneratorOutputOn);
    lit(true);
    if (view.softKeys().selected() != 1) { std::puts("Generator state FAILED: the Frequency card is not the selected one"); ok = false; }
    open("fr");
    expect("the badge after a language switch", badge(), TextId::GeneratorState);
    card("the Output card after a language switch", TextId::GeneratorOutputOn);
    expect("the output pill after a language switch", pill(), TextId::GeneratorOutputOn);
    lit(true);
    const struct { DataStatus status; TextId text; } exchangeStates[] = {
        {DataStatus::Busy, TextId::GeneratorSending},
        {DataStatus::Timeout, TextId::GeneratorNoAck},
        {DataStatus::HardwareError, TextId::GeneratorOutputError},
    };
    for (const auto &exchange : exchangeStates) {
        snapshot.status = exchange.status;
        view.generatorStatus(snapshot);
        expect("the badge's exchange state", badge(), exchange.text);
    }
    snapshot.status = DataStatus::Ok;
    snapshot.enabled = false;
    view.generator(snapshot);
    expect("the badge", badge(), TextId::GeneratorState);
    card("the Output card", TextId::GeneratorOutputOff);
    expect("the output pill", pill(), TextId::GeneratorOutputOff);
    lit(false);
    i18n::select(language);
    if (ok) std::puts("Generator state: localized badge and Output card, including communication and hardware status");
    return ok;
}
} // namespace

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    directory = argv[1];
    screenshots = argc > 2 && !std::strcmp(argv[2], "--screenshots");
    lv_init();
    auto *display = lv_display_create(320, 240);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, screens[0], screens[1], sizeof screens[0], LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, flush);
    if (!menuGlyphs(display)) {
        std::puts("Menu rows clip tall glyphs");
        return 1;
    }
    if (!trendOverloads()) {
        std::puts("DMM trend overload and span changes FAILED");
        return 1;
    }
    const auto theme = Theme::defaults();
    ApplicationView view;

    // A record: CH1 a sine, CH2 a square; the Bode sweep's points; decoded UART bytes.
    constexpr unsigned Samples = 4096; // At least the FFT's 2048 points.
    static uint16_t samples[Samples];
    for (unsigned i = 0; i < Samples; ++i)
        samples[i] = uint8_t(35 + std::lround(40 * std::sin(i * 32 * 3.141592653589793 / Samples))) |
                     uint16_t(uint8_t(i % 256 < 128 ? -35 : -75)) << 8;
    scope::FrameMetadata metadata;
    metadata.samples = metadata.ring = Samples;
    metadata.samplesPerSecond = {2048000, 1};
    metadata.timebaseNs = 200000;
    metadata.sequence = 1;
    metadata.triggered = true;
    metadata.layout = scope::Layout::Linear;
    for (auto &channel : metadata.channels) { channel.enabled = channel.calibrated = true; channel.voltsPerCode = .01; channel.millivoltsPerDivision = 500; }
    const uint16_t *banks[] = {samples, nullptr, nullptr, nullptr};
    const scope::FrameView frame(metadata, banks, Samples);
    static scope::BodePoint points[21];
    for (unsigned i = 0; i < 21; ++i) {
        points[i].frequencyHz = float(10 * std::pow(10, i / 5.0)); points[i].gainDb = float(-.5 * i); points[i].phaseDeg = float(-4.0 * i);
        points[i].ch1Vpp = 1; points[i].range[0] = points[i].range[1] = 5; points[i].flags = 0; // Measured.
    }
    auto sets = std::make_unique<decoding::ResultSets>();
    auto &built = sets->building();
    built.reset({}, 1, decoding::Protocol::Uart);
    built.samplesPerSecond = {1000000, 1}; built.samples = built.processed = 1000; built.status = decoding::DecodeStatus::Done;
    for (unsigned i = 0; i < 8; ++i) {
        decoding::DecodeEvent e; e.first = i * 100; e.last = e.first + 90; e.kind = decoding::protocols::UartData;
        e.format = decoding::DecodeEvent::Bytes; e.payload = built.reserve(1); e.count = 1; *built.pool(e.payload) = uint8_t('A' + i);
        built.append(e);
    }
    sets->publish();
    // A CAN record with 29-bit IDs, more frames than the table has rows: 8 data bytes each, three
    // of them in error (CRC, ACK, cut), times up to seven characters ("1000.00").
    auto canSets = std::make_unique<decoding::ResultSets>();
    {
        auto &can = canSets->building();
        can.reset({}, 2, decoding::Protocol::Can);
        can.samplesPerSecond = {1000000, 1}; can.samples = can.processed = 1200000; can.status = decoding::DecodeStatus::Done;
        can.triggered = true; can.triggerIndex = 200000;
        for (unsigned i = 0; i < 20; ++i) {
            decoding::DecodeEvent e; e.first = 20000 + i * 58000; e.last = e.first + 1300; e.kind = decoding::protocols::CanFrame;
            e.format = uint8_t(decoding::DecodeEvent::Bytes | 8u << 3); e.payload = can.reserve(8); e.count = 8;
            for (unsigned k = 0; k < 8; ++k) can.pool(e.payload)[k] = uint8_t(0x11 * (k + 1) + i);
            e.field = (0x18FEF100u + i) | 1u << 29; e.aux = 0x1234u | 0x1234u << 15;
            if (i == 2) { e.flags |= decoding::protocols::CheckFailed; e.aux = 0x1234u | 0x4321u << 15; }
            if (i == 5) e.flags |= decoding::protocols::NoAck;
            if (i == 9) e.flags |= decoding::DecodeEvent::Cut;
            can.append(e);
        }
        canSets->publish();
    }

    { // The gate sees what it gates: a notice too long for the screen is a critical overflow.
        view.build(theme);
        std::string flood;
        while (flood.size() < 1500) flood += "Calibration unavailable, approximate defaults in use. ";
        ui::TextDiagnostics::clear();
        view.notify(Tooltip::Critical, flood.c_str(), lv_tick_get());
        bool seen = false;
        for (unsigned i = 0; i < ui::TextDiagnostics::count(); ++i)
            seen |= ui::TextDiagnostics::at(i).critical && ui::TextDiagnostics::at(i).outcome == ui::TextChoice::Outcome::Overflow;
        if (!seen) { std::puts("gate self-test FAILED: an overflowing notice was not reported"); return 1; }
        view.service(lv_tick_get() + 10000);
    }
    { // Auto HD/Peak (GitHub #215): a clean Single after a noisy RUN is decided alone, graded or not, and
      // a graded one still adds to the density before the history freezes.
        static uint16_t glitch[Samples], clean[Samples];
        for (unsigned i = 35; i < Samples; i += 73) glitch[i] = 70;
        const uint16_t *noisyBanks[] = {glitch, nullptr, nullptr, nullptr}, *cleanBanks[] = {clean, nullptr, nullptr, nullptr};
        auto single = metadata;
        single.channels[1].enabled = false;
        for (const auto grade : {plot::Grade::Off, plot::Grade::Mono}) {
            view.build(theme);
            view.measurement(ApplicationState{});
            auto options = view.waveform().options();
            options.reduction = plot::Reduction::Adaptive;
            options.channels[0].grade = grade;
            const auto &model = view.waveform().model();
            single.sequence = 1;
            const bool configured = view.waveform().configure(options);
            view.capture(scope::FrameView(single, noisyBanks, Samples), false, 0, DataStatus::Ok);
            const bool peakInRun = configured && model.hasFrame() && !model.effectiveMean(0);
            const unsigned density = model.storage().persistence.peak(0);
            single.sequence = 2;
            const scope::FrameView held(single, cleanBanks, Samples);
            view.capture(held, true, 0, DataStatus::Ok);
            const bool decided = model.metadata().sequence == 2 && model.effectiveMean(0);
            const unsigned heldDensity = model.storage().persistence.peak(0);
            const bool counted = grade == plot::Grade::Off || (density && heldDensity > density);
            const auto projections = model.statistics().projections;
            view.waveform().configure(options); // Force a projection of the same held record.
            view.capture(held, true, 0, DataStatus::Ok);
            const bool repainted = model.statistics().projections > projections &&
                                   model.effectiveMean(0) && model.storage().persistence.peak(0) == heldDensity;
            if (!peakInRun || !decided || !counted || !repainted) {
                std::printf("Auto HD/Peak Single (grade %s) FAILED: aPk in RUN %d, aHD in HOLD %d, density accumulated %d, repaint %d\n",
                            grade == plot::Grade::Off ? "Off" : "Mono", peakInRun, decided, counted, repainted);
                return 1;
            }
        }
        std::puts("Auto HD/Peak: a clean Single after a noisy RUN shows aHD, graded and not, after a repaint too");
    }
    if (!meterPalettes(view, display, theme)) return 1;
    if (!generatorStates(view, theme)) return 1;
    auto *report = std::fopen((directory + "/report.tsv").c_str(), "w");
    if (!report) return 2;
    std::fprintf(report, "language\tscreen\tcomponent\toutcome\tcritical\tbox_w\ttext_w\ttext\n");
    unsigned failed = 0;
    for (unsigned l = 0; l < i18n::languageCount(); ++l) {
        i18n::select(uint8_t(l));
        language = i18n::code(uint8_t(l));
        ui::TextDiagnostics::clear();
        i18n::resetTruncations();
        findings.clear();
        clipped = 0;
        const auto fresh = [&] { view.build(theme); view.battery({4, true, false, false, false}); };
        ApplicationState state;
        // Scope: the record, its Trigger panel, the FFT.
        // The Scope as it runs: both channels with the record's own readouts (8 kHz; 800 and 400 mV
        // peak to peak), the trigger's edge and level, the sample rate and the depth in the status
        // bar, the generator's chip and the USB icon at its right.
        const auto live = [&] {
            scope::TriggerSettings edge;
            edge.level = 35;
            view.scopeTrigger(edge, metadata.channels[0]);
            view.counter(true, "2.05MS/s");
            view.generatorActive(true, 1000);
            view.usbConnected(true);
            scope::ReadoutResult result;
            result.valid = true; result.sequence = metadata.sequence; result.points = Samples;
            for (unsigned c = 0; c < 2; ++c) {
                scope::SignalSummary summary;
                summary.valid = summary.hasFrequency = true;
                summary.frequencyHz = 8000; summary.frequencySource = scope::FrequencySource::Edges; summary.frequencySpan = 3840;
                summary.minimum = c ? -75 : -5; summary.maximum = c ? -35 : 75;
                result.values[c] = scope::Measurements::calculate(summary, metadata.channels[c]);
                result.computed[c] = true;
            }
            view.scopeReadouts(result, {});
        };
        fresh();
        begin("scope");
        view.measurement(state);
        view.capture(frame, false, 0, DataStatus::Ok);
        live();
        shot(display);
        { // The bar's two flows: the pill, the trigger, the rate and the depth; the chip and USB before the battery.
            lv_area_t chip{}, usb{};
            lv_obj_get_coords(view.generatorChip(), &chip); lv_obj_get_coords(view.usbIcon(), &usb);
            auto *level = findLabel(lv_screen_active(), "350mV"), *rate = findLabel(lv_screen_active(), "2.05MS/s");
            if (!level || !visible(level) || !rate || !visible(rate) || !visible(view.recordOverview().root()) || !visible(view.generatorChip()) ||
                !visible(view.usbIcon()) || chip.x2 >= usb.x1 || usb.x1 != ui::StatusBarLayout::usb(false).x) {
                std::printf("%s scope FAILED: the status bar's trigger, rate, depth, GEN chip or USB icon\n", language.c_str());
                return 1;
            }
        }
        // The Channel side panel (ui::SidePanel) on its Probe row: the trace live in the narrow plot
        // beside it, the panel's own soft keys and the rows' hint line.
        begin("scope-panel");
        {
            ui::ChannelEditor channel;
            channel.begin(ScopeRequest{}, view.waveform().options(), 0);
            ui::PropertyNavigator rows;
            rows.reset(ui::ChannelEditor::Probe);
            rows.direct(true);
            view.properties(channel, rows);
            char target[24];
            i18n::format<TextId::KeyGoTo>(target, sizeof target, "CH2");
            ui::SoftKeys keys;
            keys.keys[0] = {TextId::Channel, target, true};
            keys.keys[1] = {TextId::KeyThisRow, TextId::KeyDefault, true};
            keys.keys[2] = {TextId::KeyHelp, TextId::KeyKeys, true};
            keys.keys[3] = {TextId::KeyClose, TextId::Back, true};
            view.softKeys(&keys);
            view.capture(frame, false, 0, DataStatus::Ok); // Still drawn: the panel is no overlay.
            shot(display);
            const auto &panel = view.sidePanel();
            const auto plot = view.waveform().plotArea();
            lv_area_t box{};
            lv_obj_get_coords(panel.object(), &box);
            const auto &bar = view.keyHintBar();
            const bool shown = view.sidePanelShown() && view.traceDrawn() && !view.overlayActive() && panel.visible() && panel.rows() == ui::SidePanel::Rows &&
                               panel.tabs() == 2 && panel.selected() == 2 && panel.kind(2) == ui::SidePanel::Kind::Stepper &&
                               panel.kind(0) == ui::SidePanel::Kind::On;
            const bool placed = lv_area_get_width(&plot) == ui::ScreenLayout::PanelPlot && plot.x2 < box.x1 && box.x2 < 320 &&
                                view.waveform().model().viewport().width == 300;
            const bool hinted = view.keyHintsShowing() && bar.parts() == 3 && bar.width() <= 310 && !std::strcmp(bar.action(0), tr(TextId::HintRow));
            if (!shown || !placed || !hinted) {
                std::printf("%s scope-panel FAILED: shown %d (%u rows, %u tabs, row %d), placed %d (plot %d px, viewport %d), hinted %d (%u parts)\n",
                            language.c_str(), shown, panel.rows(), panel.tabs(), panel.selected(), placed, int(lv_area_get_width(&plot)),
                            int(view.waveform().model().viewport().width), hinted, bar.parts());
                return 1;
            }
            // Left and Right change the row in place (the navigator's direct mode), one committed
            // field a press; the row's default comes back the same way (F2 on the instrument).
            char before[32], after[32], restored[32];
            channel.value(ui::ChannelEditor::Probe, before, sizeof before);
            const bool stepped = rows.keys(Keypad::Right, channel) == ui::PropertyNavigator::Outcome::Changed;
            channel.value(ui::ChannelEditor::Probe, after, sizeof after);
            ui::ChannelEditor defaults;
            defaults.begin(ScopeRequest{}, plot::Options{}, 0);
            const bool reset = rows.restoreDefault(channel, defaults) == ui::PropertyNavigator::Outcome::Changed;
            channel.value(ui::ChannelEditor::Probe, restored, sizeof restored);
            const bool back = rows.keys(Keypad::Left, channel) == ui::PropertyNavigator::Outcome::None; // Never Back: F4 alone closes.
            if (!stepped || !std::strcmp(before, after) || !reset || std::strcmp(before, restored) || !back || rows.row() != ui::ChannelEditor::Probe) {
                std::printf("%s scope-panel FAILED: Right stepped %d (%s to %s), default restored %d (%s), Left stays %d\n", language.c_str(), stepped,
                            before, after, reset, restored, back);
                return 1;
            }
            // MENU on a Choice: its options in the same box; then the Scope again, whole.
            begin("scope-panel-list");
            rows.keys(Keypad::Menu, channel);
            view.properties(channel, rows);
            shot(display);
            const bool listed = panel.listing() && panel.rows() >= 2 && view.traceDrawn();
            view.softKeys(nullptr);
            view.measurement(state);
            view.capture(frame, false, 0, DataStatus::Ok);
            const auto whole = view.waveform().plotArea();
            if (!listed || view.sidePanelShown() || panel.visible() || lv_area_get_width(&whole) != 300) {
                std::printf("%s scope-panel-list FAILED: listed %d, the Scope after it %d px wide\n", language.c_str(), listed, int(lv_area_get_width(&whole)));
                return 1;
            }
        }
        begin("scope-trigger");
        ui::TriggerEditor trigger;
        trigger.calibration(metadata);
        view.properties(trigger, 0);
        shot(display);
        {   // Every row of the Channel and Trigger side panels, selected in turn (the list scrolls
            // with it): no row's name ends in an ellipsis and no value is wider than its row, in any
            // language. Acquisition and Measurements too (a long value under its name: SidePanel::fit),
            // the Measurements' first readout with every measurement in turn.
            begin("scope-panel-rows");
            ui::ChannelEditor channelRows;
            channelRows.begin(ScopeRequest{}, view.waveform().options(), 0);
            ui::AcquisitionEditor acquisitionRows;
            acquisitionRows.begin(ScopeRequest{}, view.waveform().options(), 0);
            acquisitionRows.snapshot(metadata);
            ui::MeasurementEditor measurementRows;
            measurementRows.begin(scope::ReadoutSelection{});
            const ui::PropertyList *panels[] = {&channelRows, &trigger, &acquisitionRows, &measurementRows};
            for (const auto *panel : panels)
                for (unsigned row = 0; row < panel->count(); ++row) view.properties(*panel, row);
            for (unsigned option = 0; option < measurementRows.options(0); ++option) {
                measurementRows.choose(0, option);
                view.properties(measurementRows, 0);
            }
            measurementRows.begin(scope::ReadoutSelection{});
            view.properties(measurementRows, 0);
            shot(display);
            view.properties(acquisitionRows, ui::AcquisitionEditor::Memory);
            begin("scope-panel-acquisition");
            view.properties(acquisitionRows, ui::AcquisitionEditor::Memory);
            shot(display);
            begin("scope-panel-rows");
            unsigned cut = 0;
            for (unsigned i = 0; i < ui::TextDiagnostics::count(); ++i) {
                const auto &r = ui::TextDiagnostics::at(i);
                if (std::strcmp(r.screen, "scope-panel-rows") || std::strncmp(r.component, "SidePanel.", 10) || r.outcome == ui::TextChoice::Outcome::Fits) continue;
                std::printf("%s scope-panel-rows: \"%s\" takes %d px of %d\n", language.c_str(), r.text, r.width, r.boxWidth);
                ++cut;
            }
            if (cut) { std::printf("%s scope-panel-rows FAILED: %u row names cut\n", language.c_str(), cut); return 1; }
            view.properties(trigger, 0);
        }
        // The key hint line of each Scope card (ApplicationView::scopeContext): every part of it
        // in every language, right above the soft keys; with the cursors on, their card's.
        fresh();
        view.measurement(state);
        view.capture(frame, false, 0, DataStatus::Ok);
        live();
        {
            static constexpr struct { const char *name; plot::Focus focus; unsigned parts; } hinted[] = {
                {"scope-hint", plot::Focus::Scale, 4}, {"scope-hint-position", plot::Focus::Position, 4},
                {"scope-hint-trigger", plot::Focus::Trigger, 4}, {"scope-hint-cursor", plot::Focus::Cursor, 4},
                {"scope-hint-zoom", plot::Focus::Zoom, 3}};
            for (const auto &hint : hinted) {
                begin(hint.name);
                if (hint.focus == plot::Focus::Cursor) {
                    auto cursors = view.waveform().options().cursors;
                    cursors.time = cursors.voltage = true;
                    view.waveform().cursorLines(cursors);
                }
                view.waveform().cursorFocus(hint.focus == plot::Focus::Cursor ? plot::CursorLine::TimeA : plot::CursorLine::None);
                view.scopeContext(0, hint.focus);
                view.capture(frame, false, 0, DataStatus::Ok);
                shot(display);
                const auto &bar = view.keyHintBar();
                lv_area_t strip{}, keys{};
                if (bar.object()) lv_obj_get_coords(bar.object(), &strip);
                lv_obj_get_coords(view.element(ElementId::Parameters), &keys);
                if (!view.keyHintsShowing() || bar.parts() != hint.parts || bar.width() > 310 || strip.y2 + 1 + ui::ScreenLayout::HintGap != keys.y1) {
                    std::printf("%s %s FAILED: %u of %u hints shown, %d px, rows %d..%d above the keys at %d\n", language.c_str(),
                                screen.c_str(), bar.parts(), hint.parts, bar.width(), int(strip.y1), int(strip.y2), int(keys.y1));
                    return 1;
                }
            }
            // The row is permanent: it stays as time passes, follows the card, lies under a notice,
            // and is a Usage tip (Settings > Display > Tooltips: off, the row is not reserved and
            // the plot takes its rows back).
            view.service(lv_tick_get() + 10000);
            const bool kept = view.keyHintsShowing();
            view.scopeContext(0, plot::Focus::Scale);
            view.notify(Tooltip::Critical, "Notice", lv_tick_get());
            view.scopeContext(0, plot::Focus::Position);
            auto *toast = findLabel(lv_screen_active(), "Notice");
            const bool under = view.keyHintsShowing() && toast && lv_obj_get_index(toast) > lv_obj_get_index(view.keyHintBar().object());
            view.service(lv_tick_get() + 10000);
            const int plotRows = lv_obj_get_height(view.element(ElementId::Waveform));
            view.tooltips(Tooltips::set(0, Tooltip::Usage, false));
            view.scopeContext(0, plot::Focus::Trigger);
            lv_obj_update_layout(view.element(ElementId::Waveform));
            const bool hidden = !view.keyHintsShowing() && lv_obj_get_height(view.element(ElementId::Waveform)) == plotRows + ui::ScreenLayout::HintBlock;
            view.tooltips(0);
            view.waveform().cursorFocus(plot::CursorLine::None);
            if (!kept || !under || !hidden) {
                std::printf("%s key hints FAILED: kept as time passes %d, under a notice %d, row given back with Usage tips off %d\n",
                            language.c_str(), kept, under, hidden);
                return 1;
            }
        }
        fresh();
        view.measurement(state);
        auto options = view.waveform().options();
        generator::Snapshot fftOutput;
        fftOutput.enabled = true;
        fftOutput.applied.actualHz = {1000, 1};
        for (const auto mode : {plot::Mode::Spectrum, plot::Mode::SpectrumOverlay}) {
            options.mode = plot::Mode::Time;
            options.squareGrid = mode == plot::Mode::SpectrumOverlay;
            options.cursors.voltage = mode == plot::Mode::Spectrum;
            view.waveform().configure(options);
            view.capture(frame, true, 0, DataStatus::Ok);
            const auto area = view.waveform().plotArea();
            options.mode = mode;
            view.waveform().configure(options);
            view.capture(frame, true, 0, DataStatus::Ok);
            for (const auto shape : {generator::Shape::Sine, generator::Shape::PositiveSine}) {
                fftOutput.requested.shape = shape;
                const bool halved = shape == generator::Shape::PositiveSine;
                if (mode == plot::Mode::Spectrum) begin(halved ? "scope-fft-gen-long" : "scope-fft-gen");
                else begin(halved ? "scope-ytfft-gen-long" : "scope-ytfft-gen");
                view.scopeGenerator(fftOutput, halved);
                shot(display);
                const auto shown = view.waveform().plotArea();
                if (shown.x1 != area.x1 || shown.x2 != area.x2 || shown.y1 != area.y1 || shown.y2 != area.y2) {
                    std::printf("%s %s FAILED: FFT and Y-T graticules differ\n", language.c_str(), screen.c_str());
                    return 1;
                }
                const auto *shapeName = tr(generator::ShapeTexts[unsigned(shape)]);
                char expected[96];
                if (halved) i18n::format<TextId::GeneratorNoteHalved>(expected, sizeof expected, shapeName, "1kHz");
                else i18n::format<TextId::GeneratorNoteShape>(expected, sizeof expected, shapeName, "1kHz");
                if (!spectrumNote(view, expected)) {
                    std::printf("%s %s FAILED: expected a complete GEN note at the top of the plot: %s\n",
                                language.c_str(), screen.c_str(), expected);
                    return 1;
                }
            }
            fftOutput.enabled = false;
            view.scopeGenerator(fftOutput, false);
            const auto hidden = view.waveform().plotArea();
            if (*view.waveform().note() || hidden.x1 != area.x1 || hidden.x2 != area.x2 ||
                hidden.y1 != area.y1 || hidden.y2 != area.y2) {
                std::printf("%s %s FAILED: hiding GEN changed the plot or left its note visible\n", language.c_str(), screen.c_str());
                return 1;
            }
            fftOutput.enabled = true;
        }
        // The square Y-T+FFT plot above the decoder table uses the same columns as Y-T.
        begin("scope-ytfft-gen-decoder");
        view.decoder(true, decoding::View::Split);
        options.spectrum.window = scope::SpectrumWindow::Blackman;
        view.waveform().configure(options);
        view.capture(frame, true, 0, DataStatus::Ok);
        view.scopeGenerator(fftOutput, true);
        shot(display);
        char splitNote[96];
        const char *shapeName = tr(TextId::ShapePositiveSine);
        const int room = view.waveform().noteRoom();
        i18n::format<TextId::GeneratorNoteHalved>(splitNote, sizeof splitNote, shapeName, "1kHz");
        if (ui::Elements::textWidth(splitNote, 12) > room)
            i18n::format<TextId::GeneratorNoteShape>(splitNote, sizeof splitNote, shapeName, "1kHz");
        if (ui::Elements::textWidth(splitNote, 12) > room)
            i18n::format<TextId::GeneratorNote>(splitNote, sizeof splitNote, "1kHz");
        if (!spectrumNote(view, splitNote) || view.waveform().model().viewport().width != 181) {
            std::printf("%s %s FAILED: square split plot or GEN note\n", language.c_str(), screen.c_str());
            return 1;
        }
        begin("scope-ytfft-unavailable");
        auto shortRecord = metadata;
        shortRecord.samples = shortRecord.ring = 512;
        ++shortRecord.sequence;
        view.capture(scope::FrameView(shortRecord, banks, Samples), true, 0, DataStatus::Ok);
        if (!view.waveform().model().hasFrame() || view.waveform().model().spectrum().valid) {
            std::printf("%s %s FAILED: expected a held record too short for FFT\n", language.c_str(), screen.c_str());
            return 1;
        }
        shot(display);
        view.decoder(false, decoding::View::Split);
        // The decoder over the record: its table and strip, then its panel.
        fresh();
        begin("decoder");
        view.measurement(state);
        view.capture(frame, false, 0, DataStatus::Ok);
        view.decoder(true, decoding::View::Split);
        view.capture(frame, false, 0, DataStatus::Ok); // Drawn in the split's plot.
        ui::DecodeTable::Content table;
        table.set = sets->published(); table.sets = sets.get(); table.revision = sets->revision(); table.selected = 3;
        view.decoderResults(table, "UART 115200 Bd, 8 frames, 0 errors", nullptr);
        {
            ui::SoftKeys keys;
            keys.keys[0] = {TextId::MsgProtocol, "UART", true};
            keys.keys[1] = {TextId::MsgView, TextId::DecodeViewSplit, true};
            keys.keys[2] = {TextId::MsgJump, TextId::MsgHoldOnly, false};
            keys.keys[3] = {TextId::KeyExport, "CSV", true};
            view.softKeys(&keys);
            shot(display);
            view.softKeys(nullptr);
        }
        begin("decoder-panel");
        view.properties(ui::DecoderProperties(), 0);
        shot(display);
        view.decoder(false, decoding::View::Split);
        fresh();
        view.measurement(state);
        view.capture(frame, false, 0, DataStatus::Ok);
        // Decoder only: the table in columns. A frame with a 29-bit ID and 8 data bytes is whole on
        // its row; the selected row (an error's) is outlined; the list has its scrollbar.
        begin("decoder-table");
        view.decoder(true, decoding::View::Table);
        ui::DecodeTable::Content frames;
        frames.set = canSets->published(); frames.sets = canSets.get(); frames.revision = canSets->revision(); frames.selected = 5;
        char decoded[96];
        {
            std::snprintf(decoded, sizeof decoded, "CAN 500 kbit/s, ");
            unsigned errors = 0;
            for (unsigned i = 0; i < canSets->published()->count(); ++i) errors += decoding::TableText::error(canSets->published()->event(i));
            i18n::format<TextId::DecodeFramesErrors>(decoded + std::strlen(decoded), sizeof decoded - std::strlen(decoded),
                                                     i18n::Integer(long(canSets->published()->count())), i18n::Integer(long(errors)));
        }
        ui::SoftKeys decoderKeys;
        decoderKeys.keys[0] = {TextId::MsgProtocol, "CAN", true};
        decoderKeys.keys[1] = {TextId::MsgView, TextId::MsgTable, true};
        decoderKeys.keys[2] = {TextId::MsgJump, TextId::MsgHoldOnly, false};
        decoderKeys.keys[3] = {TextId::KeyExport, "CSV", true};
        decoderKeys.selected = 1;
        view.decoderResults(frames, decoded, nullptr);
        view.softKeys(&decoderKeys);
        shot(display);
        if (view.decodeTable().rows() != 10 || !view.keyHintsShowing()) {
            std::printf("%s %s FAILED: %u rows, hint line %d\n", language.c_str(), screen.c_str(), view.decodeTable().rows(), int(view.keyHintsShowing()));
            return 1;
        }
        {
            const auto &set = *canSets->published();
            const auto unit = decoding::TableText::unit(set);
            const unsigned time = decoding::TableText::timeWidth(set, unit), id = decoding::TableText::idColumn(&set);
            decoding::TableText::Cells cells;
            decoding::TableText::cells(set, 5, unit, ui::DecodeTable::dataColumns(time, id), cells);
            if (time != 7 || id != 8 || std::strcmp(cells.data, "16 27 38 49 5A 6B 7C 8D") || std::strcmp(cells.code, "ACK") || !cells.error) {
                std::printf("%s %s FAILED: time %u, ID %u characters, data \"%s\", code %s\n", language.c_str(), screen.c_str(), time, id,
                            cells.data, cells.code);
                return 1;
            }
        }
        // Detail of the selected frame, line by line, as before.
        begin("decoder-detail");
        static const decoding::Settings decoderSettings{};
        frames.detail = true; frames.settings = &decoderSettings;
        decoderKeys.keys[3] = {TextId::Back, TextId::MsgTable, true};
        view.decoderResults(frames, decoded, nullptr);
        view.softKeys(&decoderKeys);
        shot(display);
        view.softKeys(nullptr);
        view.decoder(false, decoding::View::Table);
        // The DMM: digital, then the analog dial.
        fresh();
        begin("dmm");
        state.mode = MeasurementMode::Multimeter;
        view.measurement(state);
        dmm::Result result;
        result.kind = dmm::Kind::Dc; result.range = dmm::RangeMode::Auto;
        result.primary = {-12.345, Quantity::Voltage, DataStatus::Ok};
        std::strcpy(result.mainText, "-12.345"); result.rawMagnitude = 12345; result.decimals = 3; std::strcpy(result.unit, "V");
        dmm::Statistics statistics;
        statistics.push({-12.348, Quantity::Voltage, DataStatus::Ok});
        statistics.push(result.primary);
        // Four readings in a second: the status bar says the rate after the pill.
        result.timestampUs = 1000000; result.sequence = 10;
        view.multimeter(result, false, DataStatus::Ok, &statistics);
        result.timestampUs = 2000000; result.sequence = 14;
        view.multimeter(result, false, DataStatus::Ok, &statistics);
        view.multimeterStatus(result, false, DataStatus::Ok);
        {
            char rate[48];
            i18n::format<TextId::MeterRate>(rate, sizeof rate, i18n::Integer(4));
            auto *info = view.statusInfoLabel();
            if (lv_obj_is_hidden(info) || std::strcmp(lv_label_get_text(info), rate)) {
                std::printf("%s dmm FAILED: the status bar says \"%s\", not \"%s\"\n", language.c_str(), lv_label_get_text(info), rate);
                return 1;
            }
        }
        // The DMM's key hint line shows with its first reading (the scenes below: dmm-hint...); the
        // screens themselves are shot without it, as they stand after its few seconds.
        const bool hinted = view.keyHintsShowing();
        
        shot(display);
        begin("dmm-analog");
        view.multimeter(result, false, DataStatus::Ok, ui::MeterContext{&statistics, nullptr, nullptr, 3, true, 0, 0});
        
        shot(display);
        // The high-voltage warning (GitHub #327) at 230 V AC: the bolt after the sign, the digits and
        // their unit in red, digital and analog.
        auto mains = result;
        mains.kind = dmm::Kind::Ac; mains.trueRms = true;
        mains.primary = {230.4, Quantity::Voltage, DataStatus::Ok};
        std::strcpy(mains.mainText, "230.4"); mains.rawMagnitude = 2304; mains.decimals = 1;
        ui::MeterContext warningContext;
        warningContext.voltageWarning = dmm::VoltageWarning().warns(mains, false);
        warningContext.warningColor = ColorCatalog::Red;
        begin("dmm-high-voltage");
        view.multimeter(mains, false, DataStatus::Ok, warningContext);
        
        shot(display);
        begin("dmm-high-voltage-analog"); // The default: the sign only.
        warningContext.warningColor = MeterPreferences::DefaultWarningColor;
        warningContext.display = 3;
        view.multimeter(mains, false, DataStatus::Ok, warningContext);
        
        shot(display);
        if (!meterRedesign(view, display, language, result, mains, statistics, hinted, begin)) return 1;
        begin("dmm-trend");
        dmm::History trend;
        const auto interval = trend.spanUs() / dmm::History::Columns;
        for (unsigned c = 0; c < dmm::History::Columns; ++c) {
            const auto time = c * interval;
            if (c >= 102 && c < 138) trend.overload(time);
            else trend.push(12000 + 1800 * std::sin(c * .07), time);
        }
        result.kind = dmm::Kind::Resistance;
        result.primary = {10600, Quantity::Resistance, DataStatus::Ok};
        std::strcpy(result.mainText, "10.600"); result.rawMagnitude = 10600; std::strcpy(result.unit, "kOhm");
        ui::MeterContext trendContext;
        trendContext.history = &trend;
        trendContext.display = 2;
        trendContext.nowUs = trend.spanUs() - interval;
        view.multimeter(result, false, DataStatus::Ok, trendContext);
        {   // The trend's hints: Up/Down are its window there.
            begin("dmm-hint-trend");
            shot(display);
            const auto &bar = view.keyHintBar();
            char span[16], window[48];
            ui::MeterTrend::spanText(dmm::History::SpanSeconds[trend.span()], span, sizeof span);
            i18n::format<TextId::HintWindowSpan>(window, sizeof window, span + 1);
            if (!view.keyHintsShowing() || bar.parts() != 3 || std::strcmp(bar.action(0), window) || std::strcmp(bar.action(2), tr(TextId::HintLogging))) {
                std::printf("%s dmm-hint-trend FAILED: %u hints, the first \"%s\"\n", language.c_str(), bar.parts(), bar.action(0));
                return 1;
            }
            
            begin("dmm-trend");
        }
        shot(display);
        {   // The trend's page: the plot over the hint row, the compact reading clear of the header,
            // every function's name within the header, the extrema's texts readable.
            auto &plot = view.meterTrend();
            const lv_area_t frame = plot.plot();
            lv_obj_update_layout(lv_screen_active());
            lv_area_t digits;
            lv_obj_get_coords(view.element(ElementId::Reading), &digits);
            const int header = ui::MeterScreen::TrendX + ui::MeterTrend::HeaderWidth;
            if (frame.x1 < ui::MeterScreen::TrendX + ui::MeterTrend::AxisWidth || frame.x2 > 319 || frame.y2 + ui::MeterTrend::AxisGap + ui::MeterTrend::AxisHeight >= ui::ScreenLayout::HintY ||
                digits.x1 < header || digits.y2 >= frame.y1 || lv_obj_get_style_text_font(view.element(ElementId::Reading), LV_PART_MAIN) != ui::Elements::font(32)) {
                std::printf("%s dmm-trend FAILED: plot %d..%d x %d..%d, digits from %d to row %d\n", language.c_str(), int(frame.x1), int(frame.x2),
                            int(frame.y1), int(frame.y2), int(digits.x1), int(digits.y2));
                return 1;
            }
            if (!*plot.maximum() || !*plot.minimum() || !*plot.range()) {
                std::printf("%s dmm-trend FAILED: max \"%s\", min \"%s\", range \"%s\"\n", language.c_str(), plot.maximum(), plot.minimum(), plot.range());
                return 1;
            }
            for (const auto &function : MeterFunctions) {
                const int width = ui::TextFit::width(tr(function.name), ui::Elements::font(11));
                if (width > ui::MeterTrend::HeaderWidth) {
                    std::printf("%s dmm-trend FAILED: \"%s\" takes %d px of the header's %d\n", language.c_str(), tr(function.name), width, ui::MeterTrend::HeaderWidth);
                    return 1;
                }
            }
            // A session log recording: after the pill, in the alert colour, with its interval and rows; the pill says only the state.
            begin("dmm-trend-rec");
            trendContext.recording = true;
            trendContext.log = {true, 12 * 60 + 41, 761, 1};
            view.multimeter(result, false, DataStatus::Ok, trendContext);
            shot(display);
            char rows[48], time[32];
            i18n::format<TextId::TrendLogRows>(rows, sizeof rows, "1 s", "761");
            i18n::format<TextId::TrendRecording>(time, sizeof time, "00:12:41");
            auto *alert = view.statusAlertLabel(), *info = view.statusInfoLabel();
            auto *pill = view.element(ElementId::Status);
            const uint32_t bar = rgb(lv_obj_get_style_bg_color(lv_obj_get_parent(pill), LV_PART_MAIN));
            if (!alert || lv_obj_is_hidden(alert) || std::strcmp(lv_label_get_text(alert), time) || lv_obj_is_hidden(info) ||
                std::strcmp(lv_label_get_text(info), rows) || std::strstr(lv_label_get_text(pill), " REC") ||
                lv_obj_get_x(info) <= lv_obj_get_x(alert) + lv_obj_get_width(alert) ||
                ui::ParameterBar::contrast(rgb(lv_obj_get_style_text_color(alert, LV_PART_MAIN)), bar) < 4.5f) {
                std::printf("%s dmm-trend-rec FAILED: \"%s\" then \"%s\" after the pill \"%s\"\n", language.c_str(), alert ? lv_label_get_text(alert) : "",
                            lv_label_get_text(info), lv_label_get_text(pill));
                return 1;
            }
            trendContext.log.intervalS = 0; // Events: only the rows.
            view.multimeter(result, false, DataStatus::Ok, trendContext);
            i18n::format<TextId::TrendLogEvents>(rows, sizeof rows, "761");
            if (std::strcmp(lv_label_get_text(info), rows)) {
                std::printf("%s dmm-trend-rec FAILED: events say \"%s\"\n", language.c_str(), lv_label_get_text(info));
                return 1;
            }
            trendContext.recording = false; trendContext.log = {};
            view.multimeter(result, false, DataStatus::Ok, trendContext);
            if (!lv_obj_is_hidden(alert)) { std::printf("%s dmm-trend-rec FAILED: REC stays after the log\n", language.c_str()); return 1; }
        }
        lv_font_glyph_dsc_t omega{};
        if (!lv_font_get_glyph_dsc(ui::Elements::font(12), &omega, U'Ω', 0) || !omega.resolved_font) {
            std::printf("%s: Ω is missing from the DMM trend font\n", language.c_str());
            ++failed;
        }
        // Thermocouple type selection and the out-of-range junction on both source paths.
        const dmm::TemperatureSettings junction{-100, false, dmm::JunctionSource::Manual, dmm::ThermocoupleType::B};
        ui::MeterProperties meter(result);
        meter.temperature(junction);
        begin("dmm-voltage-warning-row");
        view.properties(meter, ui::MeterProperties::VoltageWarning);
        shot(display);
        begin("dmm-voltage-warning");
        view.properties(ui::MeterVoltageWarningProperties(), ui::MeterVoltageWarningProperties::Color);
        shot(display);
        begin("dmm-thermocouple");
        view.properties(meter, ui::MeterProperties::ThermocoupleType);
        shot(display);
        begin("dmm-thermocouple-manual");
        view.properties(meter, ui::MeterProperties::ColdJunction);
        shot(display);
        auto automatic = junction;
        automatic.source = dmm::JunctionSource::McuLive;
        meter.temperature(automatic).mcuJunction(-100);
        begin("dmm-thermocouple-mcu");
        view.properties(meter, ui::MeterProperties::JunctionSource);
        shot(display);
        begin("dmm-thermocouple-warning");
        char warning[96];
        i18n::format<TextId::MsgTypeJunction>(warning, sizeof warning, "B", i18n::Integer(0), i18n::Integer(100));
        view.notify(Tooltip::Usage, warning, lv_tick_get());
        shot(display);
        view.service(lv_tick_get() + 10000);
        // The generator and its Wave panel.
        fresh();
        begin("generator");
        state.mode = MeasurementMode::Generator;
        view.measurement(state);
        generator::Snapshot output;
        output.status = DataStatus::Ok; output.applied.actualHz = {1000, 1};
        view.generator(output);
        shot(display);
        // The output on (the filled pill by the frequency), then a square at this model's limit; the
        // key hints gone, so the level line under the preview shows.
        begin("generator-on");
        output.enabled = true;
        view.generator(output);
        
        shot(display);
        begin("generator-limit");
        {
            auto limited = output;
            limited.requested.shape = generator::Shape::Square;
            const uint64_t maximum = generator::Capabilities::maximumMillihertz(limited.requested.shape, limited.requested.level, limited.timerHz);
            limited.requested.frequencyHz = generator::Frequency::rational(maximum);
            limited.applied.actualHz = {maximum, 1000};
            view.generator(limited);
            shot(display);
        }
#if OPENOSC_BOARD == 706
        // The ZT706S (scripts/test_ui_screens.py --board 706): the module's amplitude in volts and a
        // square's duty in the list, Amplitude on F3, the output off.
        begin("generator-706");
        {
            auto module = output;
            module.enabled = false;
            module.requested.shape = generator::Shape::Square;
            module.requested.amplitudeMillivolts = 2500;
            const uint64_t maximum = generator::Capabilities::maximumMillihertz(module.requested.shape, module.requested.level, module.timerHz);
            module.requested.frequencyHz = generator::Frequency::rational(maximum);
            module.applied.actualHz = {maximum, 1000};
            view.generator(module);
            shot(display);
        }
#endif
        // Every other block order (Settings > Display > Generator layout): the pill stays on the title row.
        {
            const auto stock = view.generatorArrangement();
            using B = GeneratorBlock;
            static constexpr B orders[][3] = {{B::Frequency, B::Buttons, B::Preview}, {B::Preview, B::Frequency, B::Buttons},
                                              {B::Preview, B::Buttons, B::Frequency}, {B::Buttons, B::Frequency, B::Preview},
                                              {B::Buttons, B::Preview, B::Frequency}};
            unsigned index = 0;
            for (const auto &order : orders) {
                auto arranged = stock;
                for (unsigned slot = 0; slot < 3; ++slot) arranged.place(slot, order[slot]);
                view.generatorArrangement(arranged);
                char name[40];
                std::snprintf(name, sizeof name, "generator-order%u", ++index);
                begin(name);
                view.measurement(state);
                view.generator(output);
                shot(display);
            }
            view.generatorArrangement(stock);
            view.measurement(state);
        }
        // The frequency editor: the digit under the cursor in a filled cell.
        begin("generator-frequency");
        {
            // As the controller gives it: another digit (10 Hz) and the unit stepped to MHz and back.
            ui::FrequencyEditor frequency;
            frequency.begin(1000000, 344000000);
            frequency.move(1); frequency.move(1);
            view.generatorFrequency(frequency);
            view.generator(output);
            shot(display);
        }
        begin("generator-wave");
        ui::GeneratorEditor wave;
        wave.begin(output.requested, true);
        view.properties(wave, 0);
        shot(display);
        // The instrument switcher: MODE on the Scope (the next instrument highlighted, the trace live
        // above it, the hint line under it, F1-F4 named for the tiles), then MODE again with the
        // generator on, and on the DMM.
        fresh();
        state.mode = MeasurementMode::Oscilloscope;
        view.measurement(state);
        view.capture(frame, false, 0, DataStatus::Ok);
        {
            ui::Switcher::Data tiles;
            std::snprintf(tiles.status[0], sizeof tiles.status[0], "%s", tr(TextId::MsgRun));
            std::snprintf(tiles.status[1], sizeof tiles.status[1], "DC V");
            std::snprintf(tiles.status[2], sizeof tiles.status[2], "%s", tr(TextId::OutputOff));
            std::snprintf(tiles.status[3], sizeof tiles.status[3], "%s", tr(TextId::CardAnalyze));
            const auto show = [&](const char *name) {
                begin(name);
                static constexpr const char *names[] = {"F1", "F2", "F3", "F4"};
                static constexpr TextId instruments[] = {TextId::WakeScope, TextId::WakeMeter, TextId::InstrumentGenerator, TextId::MsgBode};
                ui::SoftKeys keys;
                for (unsigned i = 0; i < 4; ++i) keys.keys[i] = {names[i], instruments[i], true};
                keys.selected = tiles.current;
                view.switcher(tiles);
                view.softKeys(&keys);
                shot(display);
                const auto *tilesObject = view.switcherView().object();
                if (!view.switcherShowing() || !view.keyHintsShowing() || lv_obj_get_y(tilesObject) + lv_obj_get_height(tilesObject) > ui::ScreenLayout::HintY) {
                    std::printf("%s %s FAILED: the switcher must show above the hint line\n", language.c_str(), screen.c_str());
                    return 1;
                }
                view.softKeys(nullptr);
                return 0;
            };
            tiles.current = 1;
            if (show("switcher-scope")) return 1;
            tiles.generatorOn = true; tiles.current = 2;
            std::snprintf(tiles.status[2], sizeof tiles.status[2], "%s 1kHz", tr(TextId::OutputOn));
            if (show("switcher-generator")) return 1;
            tiles.current = 0;
            state.mode = MeasurementMode::Multimeter;
            view.measurement(state);
            if (show("switcher-dmm")) return 1;
            view.dismissSwitcher();
        }
        // Settings: the home page (the brightness with its level, each category's summary, the bar
        // saying Saved, then Unsaved); then a Number under its digit cursor (the brightness, the gain
        // reference with its note and the rows around it, the battery offset, the generator's duty).
        fresh();
        state.mode = MeasurementMode::Oscilloscope;
        view.measurement(state);
        {
            using Note = ApplicationView::BarNote;
            ui::SettingsMenu menu;
            menu.open();
            Preferences preferences;
            ui::SettingsProperties rows(menu, preferences, 2);
            ui::PropertyNavigator navigator;
            ui::SoftKeys home;
            home.keys[0] = {TextId::KeyFiles, TextId::SettingsScreenshots, true};
            home.keys[1] = {"USB", TextId::Remote, true};
            home.keys[2] = {TextId::KeyHelp, TextId::KeyKeys, true};
            home.keys[3] = {TextId::KeyClose, TextId::Back, true};
            begin("settings-home");
            view.settings(menu, rows, navigator, tr(TextId::MsgSavedAtPowerOff));
            view.softKeys(&home);
            shot(display);
            if (!view.barNoteLabel() || std::strcmp(lv_label_get_text(view.barNoteLabel()), tr(TextId::SettingsSaved)) || lv_obj_is_hidden(view.barNoteLabel())) {
                std::printf("%s %s FAILED: the bar must say Saved\n", language.c_str(), screen.c_str());
                return 1;
            }
            begin("settings-home-unsaved");
            navigator.reset(3);
            view.settings(menu, rows, navigator, tr(TextId::MsgSavedAtPowerOff), Note::Unsaved);
            view.softKeys(&home);
            shot(display);
            if (std::strcmp(lv_label_get_text(view.barNoteLabel()), tr(TextId::SettingsUnsavedMark))) {
                std::printf("%s %s FAILED: the bar must say Unsaved\n", language.c_str(), screen.c_str());
                return 1;
            }
            // Every page of every list: no name or value cut (the diagnostics), each selected in turn.
            begin("settings-pages");
            for (unsigned page = 0; page < unsigned(ui::SettingsPage::Count); ++page) {
                menu.open(ui::SettingsPage(page), ui::SettingsAction::None);
                if (menu.information()) continue;
                ui::SettingsProperties fields(menu, preferences, 2);
                for (unsigned row = 0; row < fields.count(); row += 4) {
                    navigator.reset(row);
                    view.settings(menu, fields, navigator, tr(TextId::MsgSavedAtPowerOff));
                }
            }
            menu.open(ui::SettingsPage::Power, ui::SettingsAction::BacklightTimeout);
            {
                ui::SettingsProperties fields(menu, preferences, 2);
                navigator.reset(menu.selected());
                view.settings(menu, fields, navigator, "");
                const auto list = ui::SoftKeys::list(false);
                view.softKeys(&list);
                shot(display);
            }
            // `left` cursor moves to a coarser digit, then `up` steps of it.
            const auto edit = [&](const char *name, ui::SettingsPage page, ui::SettingsAction action, unsigned left, unsigned up) {
                begin(name);
                menu.open(page, action);
                ui::SettingsProperties fields(menu, preferences, 2);
                navigator.reset(menu.selected());
                navigator.keys(Keypad::Menu, fields);
                view.settings(menu, fields, navigator, ""); // The edit begins: the value as it was.
                for (unsigned i = 0; i < left; ++i) navigator.keys(Keypad::Left, fields);
                for (unsigned i = 0; i < up; ++i) navigator.keys(Keypad::Up, fields);
                view.settings(menu, fields, navigator, "");
                const auto keys = ui::SoftKeys::number(view.numberCursor(), true);
                view.softKeys(&keys);
                shot(display);
                const bool cursor = view.numberCursor().active;
                navigator.cancel(fields);
                view.settings(menu, fields, navigator, "");
                view.softKeys(nullptr);
                if (!cursor) { std::printf("%s %s FAILED: no digit cursor\n", language.c_str(), screen.c_str()); return 1; }
                return 0;
            };
            if (edit("number-brightness", ui::SettingsPage::Root, ui::SettingsAction::Brightness, 0, 1)) return 1;
            if (edit("number-gain", ui::SettingsPage::Gain, ui::SettingsAction::GainReference, 0, 2)) return 1;
            if (edit("number-battery", ui::SettingsPage::Power, ui::SettingsAction::BatteryOffset, 0, 1)) return 1;
        }
        // The key guide: each instrument's keys as configured, the list's top and its end.
        {
            ui::KeyGuide::Model guide;
            guide.powerHoldMs = 1500;
            const auto show = [&](const char *name) {
                begin(name);
                const auto keys = ui::KeyGuide::keys(guide.instrument);
                view.keyGuide(guide);
                view.softKeys(&keys);
                shot(display);
            };
            guide.selected = ui::KeyGuide::Auto;
            show("keys-scope");
            ui::KeyGuide::move(guide, 99);
            guide.scope.automatic = ScopeKeys::Auto::Classic; guide.scope.reset = ScopeKeys::Reset::ZoomPan; guide.scope.shortcut = ScopeKeys::Shortcut::RecordMemory;
            show("keys-scope-classic");
            guide = {}; guide.instrument = MeasurementMode::Multimeter;
            show("keys-dmm");
            ui::KeyGuide::move(guide, 99); guide.currentInput = true;
            show("keys-dmm-end");
            guide = {}; guide.instrument = MeasurementMode::Generator;
            show("keys-generator");
            ui::KeyGuide::move(guide, 99);
            show("keys-generator-end");
            view.softKeys(nullptr);
        }
        fresh();
        state.mode = MeasurementMode::Generator;
        view.measurement(state);
        {
            begin("number-duty");
            ui::GeneratorEditor params;
            generator::Settings square;
            square.shape = generator::Shape::Square;
            params.begin(square, false);
            ui::PropertyNavigator navigator;
            for (unsigned i = 0; i < params.count(); ++i) if (params.kind(i) == ui::PropertyKind::Number) { navigator.reset(i); break; }
            navigator.keys(Keypad::Menu, params);
            view.properties(params, navigator);
            navigator.keys(Keypad::Left, params);
            navigator.keys(Keypad::Up, params);
            view.properties(params, navigator);
            const auto keys = ui::SoftKeys::number(view.numberCursor(), true);
            view.softKeys(&keys);
            shot(display);
            view.softKeys(nullptr);
        }
        // Bode: the plot, its results, its table.
        fresh();
        state.mode = MeasurementMode::Oscilloscope;
        view.measurement(state);
        ui::BodeViewData bode;
        bode.points = points; bode.count = bode.measured = 21; bode.cursor.point = 7;
        bode.markers.total = 21; bode.markers.lower = bode.markers.upper = bode.markers.phase0 = bode.markers.phase180 = 21;
        bode.status = "--"; bode.startHz = 10; bode.stopHz = 100000;
        begin("bode");
        view.bodePlot(bode);
        shot(display);
        begin("bode-results");
        bode.results = true; view.bodePlot(bode);
        shot(display);
        begin("bode-table");
        bode.results = false; bode.cursor.table = true; view.bodePlot(bode);
        shot(display);
        view.bode().hide();
        // A notice of several lines over the Scope.
        fresh();
        begin("notice");
        view.measurement(state);
        char longer[512];
        std::snprintf(longer, sizeof longer, "%s %s", tr(TextId::MsgFactoryCalibrationUnavailableDefaults),
                      tr(TextId::MsgBadSettingsArchivedBackupCopyRestored));
        view.notify(Tooltip::Critical, longer, lv_tick_get());
        shot(display);
        view.service(lv_tick_get() + 10000);

        unsigned critical = 0;
        for (unsigned i = 0; i < ui::TextDiagnostics::count(); ++i) {
            const auto &r = ui::TextDiagnostics::at(i);
            const char *outcome = r.outcome == ui::TextChoice::Outcome::Overflow ? "overflow" : "ellipsis";
            std::fprintf(report, "%s\t%s\t%s\t%s\t%d\t%d\t%d\t%s\n", language.c_str(), r.screen, r.component, outcome, int(r.critical),
                         r.boxWidth, r.width, cell(r.text).c_str());
            critical += r.critical && r.outcome == ui::TextChoice::Outcome::Overflow;
        }
        for (const auto &f : findings)
            std::fprintf(report, "%s\t%s\t%s\t%s\t-\t%d\t%d\t%s\n", f.language.c_str(), f.screen.c_str(), f.component.c_str(), f.reason.c_str(),
                         f.boxWidth, f.width, cell(f.text.c_str()).c_str());
        const unsigned shortened = i18n::truncations();
        for (unsigned i = 0; i < shortened && i < i18n::TruncationCapacity; ++i)
            std::fprintf(report, "%s\t-\tbuffer\tshortened\t-\t%zu\t-\t%s\n", language.c_str(), i18n::truncation(i).capacity,
                         cell(i18n::truncation(i).pattern).c_str());
        const bool ok = !critical && !clipped && !shortened;
        std::printf("%-6s %s: %u fitting reports (%u critical overflow), %u labels clipped or outside, %u texts shortened\n",
                    language.c_str(), ok ? "passed" : "FAILED", ui::TextDiagnostics::count(), critical, clipped, shortened);
        failed += !ok;
    }
    std::fclose(report);
    std::printf("Main screens (Scope, FFT, Trigger, decoder, DMM, generator, Bode, notice) in %u languages: %s; findings in %s/report.tsv\n",
                i18n::languageCount(), failed ? "FAILED" : "passed", directory.c_str());
    return failed ? 1 : 0;
}
