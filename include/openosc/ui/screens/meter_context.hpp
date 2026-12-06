#pragma once
#include "openosc/measurement/dmm/session.hpp"
#include "openosc/settings/meter_appearance.hpp"

namespace openosc::ui {
// A recording session log for the status bar: "REC 00:12:41" and "1 s, 761 rows" (events: "12 rows").
struct MeterLog {
    bool session = false;  // The session log records (else, with MeterContext::recording, only the per-reading CSV).
    uint32_t seconds = 0, rows = 0, intervalS = 0; // Elapsed; written; the interval (0: events).
};
struct MeterContext {
    const dmm::Statistics *statistics = nullptr;
    const dmm::History *history = nullptr;
    const dmm::RelativeReading *relative = nullptr;
    unsigned display = 0;
    bool showStatistics = true;
    unsigned face = 0, palette = 0; // MeterStyles: the reading's typeface and the DMM colours.
    const MeterAppearance *appearance = nullptr; // Per-element overrides (null: none).
    // The hold mode's word for the state pill ("DELAY 5", "WAIT", "A-HOLD": HoldDetector::indicator);
    // null or empty: none (Manual, idle, or the manual/DMM HOLD, which reads "HOLD").
    const char *hold = nullptr;
    bool showBar = true;
    bool recording = false; // CSV or session logging: "REC" after the state pill.
    dmm::Function selecting = dmm::Function::Unknown; // Being selected (boot, restart): its sign over an empty reading.
    // The ampere-hour counter (Session::charge): shown in the meta row's secondary slot on DC current.
    const dmm::ChargeCounter *charge = nullptr;
    bool showBarUnit = true; // The unit after the bar scale's last number (MeterBar::unit).
    bool largeReading = true;
    uint64_t nowUs = 0; // The packets' clock: the trend's window ends here.
    // The high-voltage warning (GitHub #327, dmm::VoltageWarningState on the reading on the probes now,
    // also under HOLD), and the reading's colour while it shows (MeterPreferences::voltageWarningColor:
    // a named colour, or ColorValue::Inherit for its own).
    bool voltageWarning = false;
    uint8_t warningColor = ColorValue::Inherit;
    const dmm::Result *gauge = nullptr; // Bar, dial and range when Auto-Hold keeps older digits.
    // DMM: remember function (GitHub #228): per dmm::CommandGroup (Voltage .. Milliamps, five entries)
    // the function its key returns to, Unknown where none is remembered; null: every other key
    // enters its group at the first function. Only the idle cards' value lines read it.
    const dmm::Function *remembered = nullptr;
    MeterLog log{};
};
} // namespace openosc::ui
