// Desktop emulator: the firmware's real views (ApplicationView, LVGL, fonts, i18n, theme.json parser)
// in an X11 window, driven by the PC keyboard. Multimeter readings are synthetic dmm::Result values and
// the scope shows a generated CH1 sine and CH2 square; nothing here talks to hardware.
// scripts/emulator.py builds and runs it.
//
//   emulator [--theme FILE]           open the window (3x scale); FILE is reloaded whenever it is saved
//   emulator --dump-theme FILE        write the stock theme as theme.json, a starting point, and exit
// Scope keys: F1-F4 (1-4) and z choose the card the arrows act on (its key hint line shows for a few
// seconds, as on the device), p opens the Trigger panel (Up/Down its rows, with the device's soft keys),
// c the decoder's table (Up/Down: its row, Left/Right: the error before or after, Return: the detail).
// DMM keys: F1-F4 (1-4) open the function picker over the key (the same key again: the next function,
// Up/Down choose, Return takes it now, F4 cancels (F1 in F4's list); left alone it is taken when its
// bar runs out, in a script only by Return), then the lead notice when the red lead has to move;
// i the DMM's current input (F4 becomes mA), n a manual range (the key hint line follows), d the display.
// Instruments: m is a MODE tap: the switcher's tiles over the screen as on the device, the next
// instrument highlighted; F1-F4 open the Scope, the DMM, the generator and a Bode plot at once, m
// again highlights the next tile, and the highlighted one opens after a second (in a script, where no
// time passes, by x); any other key takes the tiles away and acts. g is a MODE hold (the generator;
// from it the DMM), with no tiles. Generator: its screen edits the frequency (Left/Right the digit,
// Up/Down its value, F2 the unit), F1 (w) the next shape, F3 the next level, F4 (h) the output.
// Settings: e opens the home page (Up/Down, Right or Return to open or edit, Left or F4 back; on the
// home page Left/Right change the brightness on its row and F3 opens the key guide; a number is
// edited under its digit cursor: Left/Right or F2/F1 the digit, Up/Down its value, F3 the default,
// F4 the value as it was, Return keeps; a changed setting shows Unsaved in the status bar);
// k the key guide (Up/Down the key, F1 or Return its shortcut's setting, F2/F3 the other instruments).
//   emulator [--theme FILE] --script KEYS --shot OUT.png
//                                     headless: apply comma-separated keys, write the screen, no window
#include "openosc/decode/protocols/types.hpp"
#include "openosc/decode/result.hpp"
#include "openosc/decode/table_text.hpp"
#include "openosc/generator/capabilities.hpp"
#include "openosc/application/meter_picker.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/instrument/mode_policy.hpp"
#include "openosc/measurement/dmm/terminals.hpp"
#include "openosc/platform/input.hpp"
#include "openosc/settings/theme_json.hpp"
#include "openosc/ui/application_view.hpp"
#include "openosc/ui/editors/trigger_editor.hpp"
#include "openosc/ui/scope/format.hpp"
#include "openosc/ui/screens/meter_context.hpp"
#include <ArduinoJson.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

using namespace openosc;

namespace {
constexpr int Width = 320, Height = 240, Scale = 3;
uint16_t screens[2][Width * Height];
const uint16_t *front = screens[0];
mode_t outputMode;

void flush(lv_display_t *display, const lv_area_t *, uint8_t *data) {
    front = reinterpret_cast<const uint16_t *>(data);
    lv_display_flush_ready(display);
}

uint64_t nowUs() {
    using namespace std::chrono;
    static const auto start = steady_clock::now();
    return uint64_t(duration_cast<microseconds>(steady_clock::now() - start).count());
}

// ---- PNG writer: stored (uncompressed) deflate blocks, so no zlib is needed. ----
uint32_t crc32(uint32_t crc, const uint8_t *data, size_t size) {
    static uint32_t table[256];
    if (!table[1])
        for (uint32_t n = 0; n < 256; ++n) {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
            table[n] = c;
        }
    crc = ~crc;
    for (size_t i = 0; i < size; ++i) crc = table[(crc ^ data[i]) & 0xff] ^ (crc >> 8);
    return ~crc;
}
void put32(std::vector<uint8_t> &out, uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) out.push_back(uint8_t(v >> s));
}
void chunk(std::vector<uint8_t> &out, const char *type, const std::vector<uint8_t> &data) {
    put32(out, uint32_t(data.size()));
    const size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    put32(out, crc32(0, out.data() + start, out.size() - start));
}
bool writeFile(FILE *file, const void *data, size_t bytes) {
    if (!file) return false;
    if (std::fwrite(data, 1, bytes, file) == bytes) return std::fclose(file) == 0;
    const int error = errno;
    std::fclose(file);
    errno = error;
    return false;
}
// A named output only replaces the destination after the complete file has been written.
template <class Writer> bool replaceFile(const char *path, Writer write) {
    struct stat existing{};
    mode_t permissions = outputMode;
    if (lstat(path, &existing) == 0) {
        if (!S_ISREG(existing.st_mode)) { errno = EINVAL; return false; }
        permissions = existing.st_mode & 0777;
    } else if (errno != ENOENT) return false;
    const std::string destination(path);
    const size_t slash = destination.rfind('/');
    std::string temporary = slash == std::string::npos ? "" : destination.substr(0, slash + 1);
    temporary += ".openosc-output-XXXXXX";
    const int fd = mkstemp(temporary.data());
    if (fd < 0) return false;
    FILE *file = fchmod(fd, permissions) == 0 ? fdopen(fd, "wb") : nullptr;
    if (file && write(file) && std::rename(temporary.c_str(), path) == 0) return true;
    const int error = errno;
    if (!file) close(fd);
    std::remove(temporary.c_str());
    errno = error;
    return false;
}
bool writePng(FILE *file) {
    if (!file) return false;
    std::vector<uint8_t> raw; // Filter byte 0, then RGB per row.
    raw.reserve(Height * (1 + Width * 3));
    for (int y = 0; y < Height; ++y) {
        raw.push_back(0);
        for (int x = 0; x < Width; ++x) {
            const uint16_t p = front[y * Width + x];
            raw.push_back(uint8_t((p >> 11) << 3));
            raw.push_back(uint8_t(((p >> 5) & 0x3F) << 2));
            raw.push_back(uint8_t((p & 0x1F) << 3));
        }
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    uint32_t a = 1, b = 0; // Adler-32 of the raw data.
    for (uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
    for (size_t at = 0; at < raw.size();) {
        const size_t n = std::min<size_t>(65535, raw.size() - at);
        z.push_back(at + n == raw.size() ? 1 : 0);
        z.push_back(uint8_t(n)); z.push_back(uint8_t(n >> 8));
        z.push_back(uint8_t(~n)); z.push_back(uint8_t(~n >> 8));
        z.insert(z.end(), raw.begin() + long(at), raw.begin() + long(at + n));
        at += n;
    }
    put32(z, b << 16 | a);
    std::vector<uint8_t> header, png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    put32(header, Width); put32(header, Height);
    header.insert(header.end(), {8, 2, 0, 0, 0}); // 8-bit RGB.
    chunk(png, "IHDR", header);
    chunk(png, "IDAT", z);
    chunk(png, "IEND", {});
    return writeFile(file, png.data(), png.size());
}

// ---- The multimeter: one function as the DMM controller would report it. ----
struct Mode {
    const char *name;
    dmm::Kind kind;
    Quantity quantity;
    const char *baseUnit; // Without prefix.
    double initial;       // SI.
    bool ranged, current;
};
constexpr Mode Modes[] = {
    {"V DC", dmm::Kind::Dc, Quantity::Voltage, "V", 12.345, true, false},
    {"V AC", dmm::Kind::Ac, Quantity::Voltage, "V", 230.1, true, false},
    {"Ohm", dmm::Kind::Resistance, Quantity::Resistance, "Ohm", 10600, true, false},
    {"Continuity", dmm::Kind::Continuity, Quantity::Resistance, "Ohm", 12.3, false, false},
    {"Diode", dmm::Kind::Diode, Quantity::Voltage, "V", 0.612, false, false},
    {"Capacitance", dmm::Kind::Capacitance, Quantity::Capacitance, "F", 10e-9, true, false},
    {"A DC", dmm::Kind::Dc, Quantity::Current, "A", 1.234, true, false},
    {"mV DC", dmm::Kind::Dc, Quantity::Voltage, "V", 0.1234, true, false},
    {"A AC", dmm::Kind::Ac, Quantity::Current, "A", 1.234, true, false},
    {"mV AC", dmm::Kind::Ac, Quantity::Voltage, "V", 0.1234, true, false},
    // The DMM's current input (Result::currentInput): F4 is the mA key while it reports it (key i).
    {"mA DC", dmm::Kind::Dc, Quantity::Current, "A", 0.01234, true, true},
    {"mA AC", dmm::Kind::Ac, Quantity::Current, "A", 0.01234, true, true},
};
constexpr unsigned ModeCount = sizeof Modes / sizeof *Modes;
enum ModeIndex { VDc, VAc, Ohm, Continuity, Diode, Capacitance, ADc, MvDc, AAc, MvAc, MaDc, MaAc };
enum class KeyResult { Applied, Unrecognized, Quit };

// ---- The scope: a CH1 sine and a CH2 square, CH1 drifting so the trace moves. ----
constexpr unsigned Samples = 4096;

struct Emulator {
    ApplicationView view;
    Theme theme = Theme::defaults();
    ApplicationState state;
    dmm::Statistics statistics;
    dmm::History history;
    unsigned mode = VDc, display = 0, language = 0, shots = 0;
    double value[ModeCount];
    bool overload = false, held = false, jitter = true, dirty = true;
    bool manual = false;       // The range: AUTO or MANUAL (key n; the DMM's key hints follow it).
    bool currentInput = false; // The DMM reports its current input (key i): F4 selects mA.
    unsigned face = 0; // MENU > Digits on the device: IBM, Mono, Segment (MeterStyles::Face).
    // MENU > Bar graph and Statistics on the device. With both off, the digital reading grows to 72/80 px.
    bool bar = true, stats = true;
    dmm::Result shown; // The last reading: the bar and the needle move towards it between readings.
    uint64_t lastReading = 0, lastFrame = 0;
    std::mt19937 random{1};
    // Scope.
    uint16_t samples[Samples]{};
    double phase = 0, cycles = 32;
    uint32_t sequence = 0;
    // The Scope's card (F1-F4, z: its key hint line shows), the Trigger panel (p) and the decoder's
    // table over a synthetic CAN record (c; Up/Down move its selection).
    enum class Over { Nothing, Panel, Table, Settings, Keys, Bode } over = Over::Nothing;
    // The generator (g), Settings (e) and the key guide (k): the device's own models, nothing behind them.
    generator::Snapshot output;
    ui::FrequencyEditor frequency;
    MeterPicker picker; // The DMM's function picker; in a script its countdown stands still (no time passes).
    bool pickerInput = false, scripted = false;
    ui::SettingsMenu menu;
    Preferences preferences;
    ui::PropertyNavigator navigator;
    ui::KeyGuide::Model guide;
    bool unsaved = false; // A setting changed: the status bar says so, as with changes waiting for power-off.
    bool switching = false; // The switcher's tiles are up: `pick` is highlighted, opened SwitcherMs after `switchAt`.
    unsigned pick = 0;
    uint32_t switchAt = 0;
    unsigned panelRow = 0;  // The Trigger panel's selected row.
    ui::TriggerEditor trigger;
    std::unique_ptr<decoding::ResultSets> frames;
    unsigned frame = 5;
    bool detail = false; // The selected frame's detail in place of the table (Return).
    // theme.json.
    std::string themePath, shotDirectory = ".";
    int64_t themeTime = 0; // st_mtim in ns: saves within one second count.
    uint64_t lastThemePoll = 0;

    Emulator() {
        for (unsigned i = 0; i < ModeCount; ++i) value[i] = Modes[i].initial;
    }
    void rebuild() {
        i18n::select(uint8_t(language));
        if (over == Over::Table) view.decoder(false, decoding::View::Table);
        over = Over::Nothing; // A new tree: nothing over the screen.
        view.build(theme);
        view.battery({4, true, false, false, false});
        view.measurement(state);
        restart();
    }
    void restart() { statistics.reset(); history = dmm::History(); dirty = true; lastFrame = 0; }
    bool meter() const { return state.mode == MeasurementMode::Multimeter; }
    bool generator() const { return state.mode == MeasurementMode::Generator; }
    void go(MeasurementMode mode) {
        state.mode = mode;
        held = false;
        rebuild();
        tick();
    }
    // The switcher as the device's (ApplicationController::showSwitcher): the tiles over the screen,
    // F1-F4 named after them, the highlighted one accented.
    void showTiles() {
        ui::Switcher::Data tiles;
        tiles.current = uint8_t(pick);
        tiles.generatorOn = output.enabled;
        char hertz[24];
        plot::Format::quantity(output.requested.frequencyHz.value(), "Hz", hertz, sizeof hertz);
        std::snprintf(tiles.status[0], sizeof tiles.status[0], "%s", tr(TextId::MsgRun));
        std::snprintf(tiles.status[1], sizeof tiles.status[1], "%s", Modes[this->mode].name);
        if (output.enabled) std::snprintf(tiles.status[2], sizeof tiles.status[2], "%s %s", tr(TextId::OutputOn), hertz);
        else std::snprintf(tiles.status[2], sizeof tiles.status[2], "%s", tr(TextId::OutputOff));
        std::snprintf(tiles.status[3], sizeof tiles.status[3], "%s", tr(TextId::CardAnalyze));
        view.switcher(tiles);
        if (!view.switcherShowing()) { switching = false; return; }
        static constexpr const char *names[] = {"F1", "F2", "F3", "F4"};
        static constexpr TextId titles[] = {TextId::WakeScope, TextId::WakeMeter, TextId::InstrumentGenerator, TextId::MsgBode};
        ui::SoftKeys keys;
        for (unsigned i = 0; i < ui::SoftKeys::Count; ++i) keys.keys[i] = {names[i], titles[i], true};
        keys.selected = pick;
        view.softKeys(&keys);
    }
    void closeTiles() {
        switching = false;
        view.dismissSwitcher();
        if (over == Over::Table) showFrames(); else if (over == Over::Panel) showPanel(); else view.softKeys(nullptr);
    }
    void openTile() {
        closeTiles();
        if (pick == ui::Switcher::Bode) showBode(); else go(MeasurementMode(pick));
    }
    // The Trigger panel beside the trace with the soft keys the device gives a side panel
    // (ApplicationController::sidePanelSoftKeys): Level 50%, This row Default, Help Keys, Close Back.
    void showPanel() {
        trigger.calibration(scopeMetadata(sequence));
        panelRow = std::min(panelRow, trigger.count() - 1);
        view.properties(trigger, panelRow);
        auto keys = ui::SoftKeys::list(false);
        keys.keys[0] = {TextId::Level, "50%", true};
        keys.keys[1] = {TextId::KeyThisRow, TextId::KeyDefault, true};
        keys.keys[2] = {TextId::KeyHelp, TextId::KeyKeys, true};
        keys.keys[3] = {TextId::KeyClose, TextId::Back, true};
        view.softKeys(&keys);
    }
    void showBode() {
        static scope::BodePoint points[21];
        for (unsigned i = 0; i < 21; ++i) {
            points[i].frequencyHz = float(10 * std::pow(10, i / 5.0)); points[i].gainDb = float(-.5 * i); points[i].phaseDeg = float(-4.0 * i);
            points[i].ch1Vpp = 1; points[i].range[0] = points[i].range[1] = 5; points[i].flags = 0;
        }
        ui::BodeViewData bode;
        bode.points = points; bode.count = bode.measured = 21; bode.cursor.point = 7;
        bode.markers.total = 21; bode.markers.lower = bode.markers.upper = bode.markers.phase0 = bode.markers.phase180 = 21;
        bode.status = "--"; bode.startHz = 10; bode.stopHz = 100000;
        state.mode = MeasurementMode::Oscilloscope;
        rebuild();
        over = Over::Bode;
        view.bodePlot(bode);
    }
    // Settings as the device draws it, from a copy of the stock preferences (nothing is applied or saved).
    void showSettings() {
        over = Over::Settings;
        if (menu.information()) { view.information(menu, DeviceInfo{}); return; }
        ui::SettingsProperties rows(menu, preferences, 2);
        view.settings(menu, rows, navigator, "", unsaved ? ApplicationView::BarNote::Unsaved : ApplicationView::BarNote::Saved);
        // The keys as the device's (ApplicationController::refreshSoftKeys).
        const bool editing = navigator.mode() != ui::PropertyNavigator::Mode::Browse;
        ui::SoftKeys keys = ui::SoftKeys::list(editing);
        if (editing && view.numberCursor().active) keys = ui::SoftKeys::number(view.numberCursor(), true);
        else if (menu.page() == ui::SettingsPage::Root && !editing) {
            keys.keys[0] = {TextId::KeyFiles, TextId::SettingsScreenshots, true};
            keys.keys[1] = {"USB", TextId::Remote, true};
            keys.keys[2] = {TextId::KeyHelp, TextId::KeyKeys, true};
            keys.keys[3] = {TextId::KeyClose, TextId::Back, true};
        }
        view.softKeys(&keys);
    }
    void showGuide() {
        over = Over::Keys;
        guide.scope = preferences.scope.keys;
        guide.powerHoldMs = uint16_t(preferences.holdMs());
        guide.currentInput = currentInput;
        view.keyGuide(guide);
        const auto keys = ui::KeyGuide::keys(guide.instrument);
        view.softKeys(&keys);
    }
    void closeOver() { over = Over::Nothing; view.softKeys(nullptr); view.measurement(state); dirty = true; }
    static uint32_t keypad(const std::string &k) {
        return k == "Up" ? uint32_t(Keypad::Up) : k == "Down" ? uint32_t(Keypad::Down) : k == "Left" ? uint32_t(Keypad::Left)
             : k == "Right" ? uint32_t(Keypad::Right) : k == "Return" ? uint32_t(Keypad::Menu)
             : k == "F4" || k == "4" || k == "BackSpace" ? uint32_t(Keypad::F4) : k == "F1" || k == "1" ? uint32_t(Keypad::F1)
             : k == "F2" || k == "2" ? uint32_t(Keypad::F2) : k == "F3" || k == "3" ? uint32_t(Keypad::F3) : 0;
    }
    bool settingsKey(const std::string &k) {
        const uint32_t key = keypad(k);
        if (!key) return false;
        const auto back = [&] {
            if (!menu.back()) { closeOver(); return false; }
            navigator.reset(menu.selected());
            return true;
        };
        if (menu.information()) { if (back()) showSettings(); return true; }
        using Outcome = ui::PropertyNavigator::Outcome;
        ui::SettingsProperties rows(menu, preferences, 2);
        const bool browsing = navigator.mode() == ui::PropertyNavigator::Mode::Browse;
        if (browsing && menu.page() == ui::SettingsPage::Root) { // The home page's keys, as the device's settingsKeys.
            if (key & (Keypad::F1 | Keypad::F2)) { view.notify(Tooltip::Unavailable, "Not in the emulator", lv_tick_get()); return true; }
            if (key & Keypad::F3) { guide = {}; guide.instrument = state.mode; showGuide(); return true; }
            if (menu.current().action == ui::SettingsAction::Brightness && (key & (Keypad::Left | Keypad::Right))) {
                rows.adjust(navigator.row(), key & Keypad::Right ? rows.coarseStep(navigator.row()) : -rows.coarseStep(navigator.row()));
                preferences = rows.preferences();
                unsaved = true;
                showSettings();
                return true;
            }
        }
        Outcome outcome{}; // None (X11 takes the word).
        if (!browsing && (key & Keypad::F3) && view.numberCursor().active) {
            const ui::SettingsProperties defaults(menu, Preferences{}, 2);
            outcome = navigator.restoreDefault(rows, defaults);
        } else outcome = navigator.keys(key, rows);
        menu.select(navigator.row());
        const auto action = menu.current().action;
        if (outcome == Outcome::Back || (outcome == Outcome::Activate && action == ui::SettingsAction::Back)) { if (!back()) return true; }
        else if (outcome == Outcome::Open) { menu.enter(navigator.row()); navigator.reset(menu.selected()); }
        else if (outcome == Outcome::Activate && action == ui::SettingsAction::KeyGuide) { guide = {}; guide.instrument = state.mode; showGuide(); return true; }
        else if (outcome == Outcome::Activate) view.notify(Tooltip::Unavailable, "Not in the emulator", lv_tick_get());
        else if (outcome == Outcome::Changed) unsaved = true;
        preferences = rows.preferences(); // The draft too: the next key edits it further.
        if (preferences.language != language) { language = preferences.language; rebuild(); }
        showSettings();
        return true;
    }
    // As the device's keyGuideKeys: F1 (or MENU on a key with a shortcut to set) opens that setting,
    // F2 and F3 show the other instruments, F4 or Left go back to Settings.
    bool guideKey(const std::string &k) {
        using Guide = ui::KeyGuide;
        const bool first = k == "F1" || k == "1";
        if (first || (k == "Return" && Guide::configurable(guide, guide.selected))) {
            using Action = ui::SettingsAction;
            const unsigned row = first ? unsigned(Guide::Auto) : guide.selected;
            if (row == Guide::Rel) menu.open(ui::SettingsPage::Power, Action::HoldTime);
            else menu.open(ui::SettingsPage::ScopeKeys, row == Guide::F2 ? Action::ResetHold : row == Guide::F4 ? Action::ShortcutHold : Action::AutoKey);
            navigator.reset(menu.selected());
            showSettings();
            return true;
        }
        if (k == "F4" || k == "4" || k == "Left") { navigator.reset(menu.selected()); showSettings(); return true; }
        if (k == "F2" || k == "2" || k == "F3" || k == "3") {
            const auto other = Guide::other(guide.instrument, k == "F2" || k == "2" ? 0 : 1);
            guide = {}; guide.instrument = other;
        }
        else if (k == "Up") Guide::move(guide, -1);
        else if (k == "Down") Guide::move(guide, 1);
        else return false;
        showGuide();
        return true;
    }
    // The generator's screen is its frequency editor (as the device's generatorKeys): Left/Right the
    // digit, Up/Down its value, F2 the unit; F1 the next shape and F3 the next level here (the device
    // opens their panels), F4 the output.
    bool generatorKey(const std::string &k) {
        using Tuning = generator::Tuning;
        auto &s = output.requested;
        if (k == "F1" || k == "1" || k == "w") s.shape = generator::Shape((unsigned(s.shape) + 1) % (generator::ShapeCount - 1)); // Not Arbitrary: no waveform loaded.
        else if (k == "F3" || k == "3") s.level = generator::Level((unsigned(s.level) + 1) % 3);
        else if (k == "F4" || k == "4" || k == "h") output.enabled = !output.enabled;
        else if (k != "F2" && k != "2" && k != "Left" && k != "Right" && k != "Up" && k != "Down") return false;
        frequency.sync(Tuning::value(s), Tuning::maximum(s, output.timerHz), Tuning::minimum(s), s.arbitrary());
        if (k == "F2" || k == "2") frequency.nextUnit();
        else if (k == "Left" || k == "Right") frequency.move(k == "Left" ? -1 : 1);
        else if (k == "Up" || k == "Down") frequency.adjust(k == "Up" ? 1 : -1);
        Tuning::set(s, frequency.value());
        view.generatorFrequency(frequency);
        dirty = true;
        return true;
    }

    // theme.json: parsed by the firmware's ThemeParser; a rejected file keeps the theme on screen.
    bool loadTheme(bool announce) {
        auto *file = std::fopen(themePath.c_str(), "rb");
        if (!file) {
            std::fprintf(stderr, "theme: cannot open %s: %s\n", themePath.c_str(), std::strerror(errno));
            if (announce) view.notify(Tooltip::Unavailable, "Cannot open theme.json", lv_tick_get());
            return false;
        }
        static char text[ThemeParser::MaxBytes + 2];
        const size_t bytes = std::fread(text, 1, sizeof text, file);
        const bool readError = std::ferror(file) != 0;
        std::fclose(file);
        const char *problem = nullptr;
        static char reason[96];
        if (readError) problem = "Cannot read theme.json";
        else if (bytes > ThemeParser::MaxBytes) problem = "theme.json is larger than 10240 bytes";
        else {
            static auto parsed = std::make_unique<Theme>();
            if (ThemeParser::parse(text, bytes, *parsed)) {
                theme = *parsed;
                bool icons = false;
                for (auto &screen : theme.elements) {
                    auto &icon = screen[unsigned(ElementId::Icon)];
                    icons |= icon.visible;
                    icon.visible = false;
                }
                if (icons) std::fputs("theme: external BMP icons are omitted from the preview and require validation on the device\n", stderr);
                rebuild();
                std::printf("theme: loaded %s\n", themePath.c_str());
                return true;
            }
            static DynamicJsonDocument document(32768);
            const auto error = deserializeJson(document, text, bytes);
            if (error) std::snprintf(reason, sizeof reason, "theme.json syntax error: %s", error.c_str());
            else std::snprintf(reason, sizeof reason, "theme.json rejected by the firmware parser");
            problem = reason;
        }
        std::fprintf(stderr, "theme: %s (previous theme kept)\n", problem);
        if (announce) view.notify(Tooltip::Unavailable, problem, lv_tick_get());
        return false;
    }
    void pollTheme() {
        if (themePath.empty()) return;
        const uint64_t now = nowUs();
        if (now - lastThemePoll < 400000) return;
        lastThemePoll = now;
        struct stat info{};
        if (stat(themePath.c_str(), &info)) return;
        const int64_t modified = int64_t(info.st_mtim.tv_sec) * 1000000000 + info.st_mtim.tv_nsec;
        if (modified == themeTime) return;
        themeTime = modified;
        loadTheme(true);
    }

    // The reading as text with an SI prefix and the digit layout of the meter's range.
    dmm::Result reading(double si) const {
        const Mode &m = Modes[mode];
        dmm::Result r;
        r.sequence = 1;
        r.kind = m.kind;
        r.range = !m.ranged ? dmm::RangeMode::Unknown : manual ? dmm::RangeMode::Manual : dmm::RangeMode::Auto;
        r.currentInput = m.current || currentInput;
        struct Prefix { double factor; const char *text; };
        static constexpr Prefix prefixes[] = {{1e6, "M"}, {1e3, "k"}, {1, ""}, {1e-3, "m"}, {1e-6, "u"}, {1e-9, "n"}};
        Prefix chosen = {1, ""};
        if (mode == MvDc || mode == MvAc || mode == MaDc || mode == MaAc) chosen = {1e-3, "m"};
        else if (m.quantity == Quantity::Resistance) chosen = std::fabs(si) >= 1e6 ? prefixes[0] : std::fabs(si) >= 1e3 ? prefixes[1] : prefixes[2];
        else if (m.quantity == Quantity::Capacitance)
            for (const auto &p : prefixes) { chosen = p; if (std::fabs(si) >= p.factor) break; }
        const double shown = si / chosen.factor;
        const double magnitude = std::fabs(shown);
        // The ZT703S ranges end at 2.5, 25, 250 and 2500 counts of the unit: the digit layout follows them.
        const int decimals = magnitude >= 250 ? 1 : magnitude >= 25 ? 2 : magnitude >= 2.5 ? 3 : 4;
        const double counts = std::round(magnitude * std::pow(10, decimals));
        std::snprintf(r.unit, sizeof r.unit, "%s%s", chosen.text, m.baseUnit);
        std::strcpy(r.rawUnit, r.unit);
        if (overload || !std::isfinite(counts) || counts > 99999) {
            std::strcpy(r.mainText, "OL");
            r.primary = {0, m.quantity, DataStatus::Overload};
            return r;
        }
        std::snprintf(r.mainText, sizeof r.mainText, "%.*f", decimals, shown);
        r.decimals = uint8_t(decimals);
        r.rawMagnitude = uint32_t(counts);
        r.primary = {si, m.quantity, DataStatus::Ok};
        return r;
    }

    void meterTick() {
        // About 3 readings a second, like the DMM controller.
        const uint64_t now = nowUs();
        if (!dirty && now - lastReading < 330000) return;
        lastReading = now;
        dirty = false;
        double si = value[mode];
        if (jitter && !held) si *= 1 + std::uniform_real_distribution<double>(-2e-4, 2e-4)(random);
        if (!held || !shown.sequence) shown = reading(si);
        if (!held) {
            if (shown.primary.status == DataStatus::Overload) history.overload(now);
            else { statistics.push(shown.primary); history.push(si, now); }
        }
        ui::MeterContext context;
        context.statistics = &statistics;
        context.history = &history;
        context.display = display;
        context.face = face;
        context.showBar = bar;
        context.showStatistics = stats;
        context.nowUs = now;
        view.multimeter(shown, held, DataStatus::Ok, context);
        view.multimeterStatus(shown, held, DataStatus::Ok);
    }

    static scope::FrameMetadata scopeMetadata(uint32_t sequence) {
        scope::FrameMetadata metadata;
        metadata.samples = metadata.ring = Samples;
        metadata.samplesPerSecond = {2048000, 1};
        metadata.timebaseNs = 200000;
        metadata.sequence = sequence;
        metadata.triggered = true;
        metadata.layout = scope::Layout::Linear;
        for (auto &channel : metadata.channels) {
            channel.enabled = channel.calibrated = true;
            channel.voltsPerCode = .01;
            channel.millivoltsPerDivision = 500;
        }
        return metadata;
    }
    // Twenty CAN frames with 29-bit IDs and 8 data bytes, three of them in error.
    void decodeFrames() {
        if (frames) return;
        frames = std::make_unique<decoding::ResultSets>();
        auto &can = frames->building();
        can.reset({}, 1, decoding::Protocol::Can);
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
        frames->publish();
    }
    void showFrames() {
        ui::DecodeTable::Content table;
        table.set = frames->published(); table.sets = frames.get(); table.revision = frames->revision(); table.selected = frame;
        static const decoding::Settings settings = [] { decoding::Settings s; s.protocol = decoding::Protocol::Can; return s; }();
        table.settings = &settings; table.detail = detail;
        view.decoderResults(table, "CAN 500 kbit/s, 20 frames, 3 errors", nullptr);
        // The keys as the device's decoder screen: Protocol, View (the table in front), Jump, Export.
        ui::SoftKeys keys;
        keys.keys[0] = {TextId::MsgProtocol, "CAN", true};
        keys.keys[1] = {TextId::MsgView, TextId::MsgTable, true};
        keys.keys[2] = {TextId::MsgJump, held ? ui::TextRef("HOLD") : ui::TextRef(TextId::MsgHoldOnly), held};
        keys.keys[3] = detail ? ui::SoftKey{TextId::Back, TextId::MsgTable, true} : ui::SoftKey{TextId::KeyExport, "CSV", true};
        keys.selected = 1;
        view.softKeys(&keys);
    }
    // p and c: the panel or the table over the Scope; the same key again (or the other one) closes it.
    void cover(Over next) {
        const Over was = over;
        if (was == Over::Table) view.decoder(false, decoding::View::Table);
        if (was == Over::Panel) rebuild(); // No device menu to close it through: the screen anew.
        over = was == next ? Over::Nothing : next;
        detail = false;
        if (over == Over::Panel) { panelRow = 0; showPanel(); }
        else if (over == Over::Table) { decodeFrames(); view.decoder(true, decoding::View::Table); showFrames(); }
        else view.softKeys(nullptr);
        dirty = true;
    }
    void scopeTick() {
        // About 20 records a second; HOLD freezes the record on screen.
        const uint64_t now = nowUs();
        if (!dirty && (held || now - lastFrame < 50000)) return;
        lastFrame = now;
        dirty = false;
        if (!held || !sequence) {
            phase += 0.15;
            for (unsigned i = 0; i < Samples; ++i) {
                const double noise = jitter ? std::uniform_real_distribution<double>(-1.5, 1.5)(random) : 0;
                const auto ch1 = int8_t(std::lround(40 * std::sin(i * cycles * 2 * M_PI / Samples + phase) + noise));
                const auto ch2 = int8_t(i % 256 < 128 ? -35 : -75);
                samples[i] = uint8_t(ch1) | uint16_t(uint8_t(ch2)) << 8;
            }
            ++sequence;
        }
        const auto metadata = scopeMetadata(sequence);
        const uint16_t *banks[] = {samples, nullptr, nullptr, nullptr};
        view.capture(scope::FrameView(metadata, banks, Samples), held, 0, DataStatus::Ok);
    }

    void tick() {
        if (over == Over::Bode) return; // The plot is the screen.
        if (switching && !scripted && uint32_t(lv_tick_get() - switchAt) >= ApplicationView::SwitcherMs) openTile(); // Left alone: the highlighted tile.
        if (generator()) { // The output as the driver would report it: what was asked, applied.
            if (!dirty) return;
            dirty = false;
            output.status = DataStatus::Ok;
            const uint64_t millihertz = generator::Frequency::millihertz(output.requested.frequencyHz);
            output.applied.actualHz = {decltype(output.applied.actualHz.numerator)(millihertz), 1000};
            view.generator(output);
            return;
        }
        if (!meter()) { scopeTick(); return; }
        if (picker.shown() && !view.meterPickerShown()) picker.close();
        if (picker.shown() && !scripted && picker.due(lv_tick_get())) takePicker();
        meterTick();
        // The device's fast path (DataDisplay, every 8 ms or so): the bar and the analog needle's motion.
        view.multimeterBar(shown, DataStatus::Ok, nullptr, lv_tick_get());
    }

    // The function picker as the device's (MeterPicker; ApplicationController::meterKeys).
    void showPicker() {
        if (!view.meterPicker(picker.key(), picker.index(), pickerInput, false, picker.since(), MeterPicker::TakeMs)) picker.close();
    }
    void openPicker(unsigned key) {
        ui::MeterGroups::Entry entries[ui::MeterGroups::Maximum];
        pickerInput = shown.currentInput;
        const unsigned count = ui::MeterGroups::functions(key, pickerInput, entries);
        const auto current = dmm::Functions::identify(shown);
        unsigned highlighted = 0;
        for (unsigned i = 0; i < count; ++i) if (entries[i].function == current) highlighted = (i + 1) % count;
        picker.open(key, count, highlighted, lv_tick_get());
        showPicker();
    }
    void takePicker() {
        using F = dmm::Function;
        ui::MeterGroups::Entry entries[ui::MeterGroups::Maximum];
        const unsigned index = picker.index(), count = ui::MeterGroups::functions(picker.key(), pickerInput, entries);
        picker.close();
        view.dismissMeterPicker();
        static constexpr struct { F function; unsigned mode; } modes[] = {
            {F::VoltageDc, VDc}, {F::VoltageAc, VAc}, {F::Resistance, Ohm}, {F::Continuity, Continuity}, {F::Diode, Diode},
            {F::Capacitance, Capacitance}, {F::CurrentDc, ADc}, {F::CurrentAc, AAc}, {F::MillivoltsDc, MvDc}, {F::MillivoltsAc, MvAc},
            {F::MilliampsDc, MaDc}, {F::MilliampsAc, MaAc}};
        if (index >= count || entries[index].vfc) return;
        for (const auto &m : modes) if (m.function == entries[index].function && m.mode != mode) select(m.mode); // No thermocouple here.
    }
    // A function taken, as the device answers it once the DMM reports the new function: the reading
    // and the cards, then the lead notice where the red lead has to move to another jack.
    void select(unsigned next) {
        const auto before = dmm::Functions::identify(shown);
        mode = next;
        overload = held = false;
        restart();
        meterTick();
        const auto now = dmm::Functions::identify(shown);
        const bool there = shown.currentInput && dmm::Terminals::live(now) == dmm::Jack::Milliamps; // As the controller: no move asked.
        if (!there) view.leadNotice(before, now, lv_tick_get());
    }
    // The picker's keys while it shows; any other key closes it and then acts.
    bool pickerKey(const std::string &k) {
        if (!picker.shown()) return false;
        static constexpr const char *names[][2] = {{"F1", "1"}, {"F2", "2"}, {"F3", "3"}, {"F4", "4"}};
        const auto is = [&](unsigned key) { return k == names[key][0] || k == names[key][1]; };
        const unsigned key = picker.key();
        if (is(MeterPicker::cancelKey(key))) { picker.close(); view.dismissMeterPicker(); }
        else if (is(key)) { picker.next(lv_tick_get()); showPicker(); }
        else if (k == "Up" || k == "Down") { picker.move(k == "Up" ? -1 : 1, lv_tick_get()); showPicker(); }
        else if (k == "Return") takePicker();
        else { picker.close(); view.dismissMeterPicker(); return false; }
        return true;
    }
    bool screenshot() {
        std::string path;
        FILE *file;
        do {
            char name[32];
            std::snprintf(name, sizeof name, "shot-%03u.png", shots++);
            path = shotDirectory + "/" + name;
            file = std::fopen(path.c_str(), "wbx");
        } while (!file && errno == EEXIST);
        if (!file) { std::fprintf(stderr, "screenshot: cannot open %s: %s\n", path.c_str(), std::strerror(errno)); return false; }
        tick();
        lv_obj_invalidate(lv_screen_active());
        lv_refr_now(nullptr);
        if (!writePng(file)) {
            std::fprintf(stderr, "screenshot: cannot write %s: %s\n", path.c_str(), std::strerror(errno));
            std::remove(path.c_str());
            return false;
        }
        std::printf("screenshot: %s\n", path.c_str());
        return true;
    }
    KeyResult key(const std::string &k) {
        if (k == "q" || k == "Escape") return KeyResult::Quit;
        view.dismissLeadNotice(); // Any key, as on the device; the key then does what it does.
        if (switching) { // As the device's switcherKeys.
            static constexpr const char *jump[][2] = {{"F1", "1"}, {"F2", "2"}, {"F3", "3"}, {"F4", "4"}};
            for (unsigned i = 0; i < 4; ++i)
                if (k == jump[i][0] || k == jump[i][1]) { pick = i; openTile(); return KeyResult::Applied; }
            if (k == "m") { pick = (pick + 1) % ui::Switcher::Tiles; switchAt = lv_tick_get(); showTiles(); return KeyResult::Applied; }
            if (k == "x") { openTile(); return KeyResult::Applied; } // The wait is over (a script: no time passes).
            closeTiles(); // Any other key: the tiles go, and the key does what it does.
        }
        if (k == "x") {}
        else if (k == "m" && over != Over::Settings && over != Over::Keys && over != Over::Panel) { // MODE tapped: the tiles.
            switching = true; pick = unsigned(nextMode(state.mode)); switchAt = lv_tick_get();
            showTiles();
        }
        else if (k == "m") {}
        else if (k == "g") go(heldMode(state.mode)); // MODE held: the instrument at once.
        else if (k == "s") screenshot();
        else if (over == Over::Settings && settingsKey(k)) {}
        else if (over == Over::Keys && guideKey(k)) {}
        else if (k == "e") { if (over == Over::Settings) closeOver(); else { if (over != Over::Nothing) rebuild(); menu.open(); navigator.reset(); showSettings(); } }
        else if (k == "k") { if (over == Over::Keys) closeOver(); else { if (over != Over::Nothing) rebuild(); menu.open(); guide = {}; guide.instrument = state.mode; showGuide(); } }
        else if (over == Over::Settings || over == Over::Keys || over == Over::Bode) return KeyResult::Unrecognized;
        else if (generator() && generatorKey(k)) {}
        else if (generator() && k != "l" && k != "t" && k != "j") return KeyResult::Unrecognized;
        else if (k == "l") { language = (language + 1) % i18n::languageCount(); rebuild(); }
        else if (k == "t" && !themePath.empty()) loadTheme(true);
        else if (k == "h") { held = !held; dirty = true; }
        else if (k == "j") jitter = !jitter;
        else if (!meter()) {
            static constexpr struct { const char *key, *digit; plot::Focus focus; } cards[] = {
                {"F1", "1", plot::Focus::Scale}, {"F2", "2", plot::Focus::Position}, {"F3", "3", plot::Focus::Trigger},
                {"F4", "4", plot::Focus::Cursor}, {"z", "z", plot::Focus::Zoom}};
            for (const auto &card : cards)
                if (k == card.key || k == card.digit) { // The card the arrows act on: its key hint line shows.
                    if (over != Over::Nothing) cover(over);
                    auto cursors = view.waveform().options().cursors;
                    cursors.time = cursors.voltage = card.focus == plot::Focus::Cursor;
                    view.waveform().cursorLines(cursors);
                    view.waveform().cursorFocus(card.focus == plot::Focus::Cursor ? plot::CursorLine::TimeA : plot::CursorLine(0));
                    view.scopeContext(0, card.focus);
                    dirty = true;
                    return KeyResult::Applied;
                }
            if (k == "p") cover(Over::Panel);
            else if (k == "c") cover(Over::Table);
            else if (over == Over::Table && k == "Return") { detail = !detail; showFrames(); }
            else if (over == Over::Table && (k == "Up" || k == "Down" || k == "Left" || k == "Right")) {
                const bool back = k == "Up" || k == "Left";
                const bool errors = !detail && (k == "Left" || k == "Right"); // The table: the error before or after.
                if (!detail || k == "Left" || k == "Right") {
                    unsigned next = frame;
                    do {
                        if (back ? !next : next >= 19u) { next = errors ? frame : next; break; }
                        next = back ? next - 1 : next + 1;
                    } while (errors && !decoding::TableText::error(frames->published()->event(next)));
                    frame = next;
                }
                showFrames();
            }
            else if (over == Over::Panel && (k == "Up" || k == "Down")) {
                panelRow = k == "Up" ? (panelRow ? panelRow - 1 : 0) : std::min(panelRow + 1, trigger.count() - 1);
                showPanel();
            }
            else if (k == "Up") cycles = std::min(512.0, cycles * 1.25);
            else if (k == "Down") cycles = std::max(2.0, cycles / 1.25);
            else return KeyResult::Unrecognized;
            dirty = true;
        }
        else if (pickerKey(k)) {}
        else if (k == "F1" || k == "1") openPicker(0);
        else if (k == "F2" || k == "2") openPicker(1);
        else if (k == "F3" || k == "3") openPicker(2);
        else if (k == "F4" || k == "4") openPicker(3);
        else if (k == "i") { currentInput = !currentInput; dirty = true; }
        else if (k == "n") { manual = !manual; dirty = true; }
        else if (k == "Up") { value[mode] *= 1.25; dirty = true; }
        else if (k == "Down") { value[mode] /= 1.25; dirty = true; }
        else if (k == "o") { overload = !overload; dirty = true; }
        else if (k == "d") { display = (display + 1) % 4; dirty = true; }
        else if (k == "f") { face = (face + 1) % ui::MeterStyles::Faces; dirty = true; }
        else if (k == "b") { bar = !bar; dirty = true; }
        else if (k == "a") { stats = !stats; dirty = true; }
        else if (k == "r") restart();
        else return KeyResult::Unrecognized;
        return KeyResult::Applied;
    }
};

std::string keyName(KeySym sym) {
    switch (sym) {
    case XK_F1: return "F1";
    case XK_F2: return "F2";
    case XK_F3: return "F3";
    case XK_F4: return "F4";
    case XK_Up: return "Up";
    case XK_Down: return "Down";
    case XK_Left: return "Left";
    case XK_Right: return "Right";
    case XK_Return: return "Return";
    case XK_BackSpace: return "BackSpace";
    case XK_Escape: return "Escape";
    default: break;
    }
    const char *name = XKeysymToString(sym);
    return name ? name : "";
}

int window(Emulator &emulator, lv_display_t *display) {
    Display *x = XOpenDisplay(nullptr);
    if (!x) { std::fputs("No X display: set DISPLAY, or use --script/--shot\n", stderr); return 2; }
    const int screen = DefaultScreen(x);
    Visual *visual = DefaultVisual(x, screen);
    if (DefaultDepth(x, screen) != 24 || visual->c_class != TrueColor ||
        visual->red_mask != 0xFF0000 || visual->green_mask != 0x00FF00 || visual->blue_mask != 0x0000FF) {
        std::fputs("Needs an X11 display with 24-bit RGB TrueColor\n", stderr);
        XCloseDisplay(x);
        return 2;
    }
    const Window w = XCreateSimpleWindow(x, RootWindow(x, screen), 0, 0, Width * Scale, Height * Scale, 0, 0, 0);
    XStoreName(x, w, "OpenOSC emulator - m scope/meter, F1-F4 or 1-4 function, Up/Down, o OL, h HOLD, d display, f digits, b bar, a stats, l language, s screenshot, q quit");
    XSizeHints hints{};
    hints.flags = PMinSize | PMaxSize;
    hints.min_width = hints.max_width = Width * Scale;
    hints.min_height = hints.max_height = Height * Scale;
    XSetWMNormalHints(x, w, &hints);
    Atom close = XInternAtom(x, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(x, w, &close, 1);
    XSelectInput(x, w, KeyPressMask | ExposureMask);
    XMapWindow(x, w);
    const GC gc = DefaultGC(x, screen);
    static uint32_t pixels[Width * Scale * Height * Scale];
    XImage *image = XCreateImage(x, visual, 24, ZPixmap, 0, reinterpret_cast<char *>(pixels), Width * Scale, Height * Scale, 32, 0);
    if (!image || image->bits_per_pixel != 32) {
        std::fputs("Cannot create the X11 image buffer\n", stderr);
        if (image) { image->data = nullptr; XDestroyImage(image); }
        XCloseDisplay(x);
        return 2;
    }

    uint64_t lastTick = nowUs();
    for (bool running = true; running;) {
        while (running && XPending(x)) {
            XEvent event;
            XNextEvent(x, &event);
            if (event.type == KeyPress) running = emulator.key(keyName(XLookupKeysym(&event.xkey, 0))) != KeyResult::Quit;
            else if (event.type == ClientMessage && Atom(event.xclient.data.l[0]) == close) running = false;
        }
        const uint64_t now = nowUs();
        lv_tick_inc(uint32_t((now - lastTick) / 1000));
        lastTick = now - (now - lastTick) % 1000;
        emulator.pollTheme();
        emulator.tick();
        emulator.view.service(lv_tick_get());
        lv_timer_handler();
        lv_refr_now(display);
        for (int y = 0; y < Height * Scale; ++y)
            for (int xPos = 0; xPos < Width * Scale; ++xPos) {
                const uint16_t p = front[(y / Scale) * Width + xPos / Scale];
                pixels[y * Width * Scale + xPos] = uint32_t((p >> 11) << 3) << 16 | uint32_t(((p >> 5) & 0x3F) << 2) << 8 | uint32_t((p & 0x1F) << 3);
            }
        XPutImage(x, w, gc, image, 0, 0, 0, 0, Width * Scale, Height * Scale);
        XFlush(x);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
    image->data = nullptr; // Static storage, not XDestroyImage's to free.
    XDestroyImage(image);
    XCloseDisplay(x);
    return 0;
}

int headless(Emulator &emulator, lv_display_t *display, const std::string &script, const char *shot) {
    emulator.scripted = true;
    size_t start = 0;
    while (start <= script.size()) {
        const size_t end = script.find(',', start);
        const std::string k = script.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (!k.empty()) {
            const auto result = emulator.key(k);
            if (result == KeyResult::Quit) break;
            if (result == KeyResult::Unrecognized) {
                std::fprintf(stderr, "Unknown key for the current screen: %s\n", k.c_str());
                return 2;
            }
        }
        emulator.tick();
        if (end == std::string::npos) break;
        start = end + 1;
    }
    emulator.dirty = true;
    for (int i = 0; i < 100; ++i) { lv_tick_inc(20); emulator.tick(); } // 2 s: the needle settles.
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(display);
    if (!replaceFile(shot, writePng)) {
        std::fprintf(stderr, "Cannot write %s: %s\n", shot, std::strerror(errno));
        return 2;
    }
    std::printf("%s: %s\n", shot, emulator.meter() ? Modes[emulator.mode].name : "Scope");
    return 0;
}

int dumpTheme(const char *path) {
    static char text[ThemeParser::MaxBytes + 1];
    const size_t bytes = ThemeJson::encode(Theme::defaults(), text, sizeof text);
    if (!bytes) { std::fputs("theme: encode failed\n", stderr); return 2; }
    if (!replaceFile(path, [bytes](FILE *file) { return writeFile(file, text, bytes); })) {
        std::fprintf(stderr, "theme: cannot write %s: %s\n", path, std::strerror(errno));
        return 2;
    }
    std::printf("theme: stock theme written to %s (%zu bytes)\n", path, bytes);
    return 0;
}
} // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 0); // Status lines appear at once, also through a pipe.
    const mode_t mask = umask(0);
    umask(mask);
    outputMode = 0666 & ~mask;
    std::string script;
    const char *shot = nullptr, *dump = nullptr, *themePath = nullptr, *shotDirectory = nullptr;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--script")) script = argv[i + 1];
        else if (!std::strcmp(argv[i], "--shot")) shot = argv[i + 1];
        else if (!std::strcmp(argv[i], "--dump-theme")) dump = argv[i + 1];
        else if (!std::strcmp(argv[i], "--theme")) themePath = argv[i + 1];
        else if (!std::strcmp(argv[i], "--shots")) shotDirectory = argv[i + 1];
    }
    if (dump) return dumpTheme(dump);
    lv_init();
    auto *display = lv_display_create(Width, Height);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, screens[0], screens[1], sizeof screens[0], LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, flush);
    static Emulator emulator;
    emulator.state.mode = MeasurementMode::Multimeter;
    if (shotDirectory) emulator.shotDirectory = shotDirectory;
    emulator.rebuild();
    if (themePath) {
        emulator.themePath = themePath;
        struct stat info{};
        if (!stat(themePath, &info)) emulator.themeTime = int64_t(info.st_mtim.tv_sec) * 1000000000 + info.st_mtim.tv_nsec;
        if (!emulator.loadTheme(!shot) && shot) return 2;
    }
    return shot ? headless(emulator, display, script, shot) : window(emulator, display);
}
