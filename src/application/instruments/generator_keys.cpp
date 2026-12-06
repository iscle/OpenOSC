#include "openosc/application/controller.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/generator/capabilities.hpp"
#include "openosc/generator/frequency.hpp"
#include "openosc/platform/input.hpp"
#include <algorithm>

namespace openosc {
// The editor on the generator's screen at the value in force (a limit changed with the shape, the
// level or the clock, an Arbitrary waveform chosen): its digit and unit stay the user's.
void ApplicationController::syncGeneratorFrequency() {
    using Tuning = generator::Tuning;
    const auto &settings = data_.generator().settings();
    frequencyEditor_.sync(Tuning::value(settings), Tuning::maximum(settings, data_.generator().snapshot().timerHz), Tuning::minimum(settings),
                          settings.arbitrary());
    view_.generatorFrequency(frequencyEditor_);
}
// The generator's own screen is its frequency editor: Left/Right move to another digit, Up/Down
// change it (applied at once; refused, the value in force stays on show with a notice), F2 steps
// the unit the digits are shown in. F1 and F3 open the Wave and Params panels, F4 or HOLD switch the
// output.
void ApplicationController::generatorKeys(uint32_t keys, uint32_t now) {
    auto &output = data_.generator();
    if (keys & (Keypad::F1 | Keypad::F3)) { openGeneratorEditor(keys & Keypad::F1); return; }
    if (keys & (Keypad::HoldSave | Keypad::F4)) {
        if (!requestGeneratorOutput(!output.enabled(), now) && !output.enabled()) // After a restart an AWG has nothing loaded.
            view_.notify(Tooltip::Critical, output.settings().arbitrary() && !output.snapshot().arbitraryPoints ? tr(TextId::MsgNoAwgWaveformLoaded) : tr(TextId::MsgCannotEnableOutput), now);
    }
    if (!(keys & (Keypad::F2 | Keypad::Left | Keypad::Right | Keypad::Up | Keypad::Down))) return;
    syncGeneratorFrequency();
    if (keys & Keypad::F2) frequencyEditor_.nextUnit();
    if (keys & Keypad::Left) frequencyEditor_.move(-1);
    if (keys & Keypad::Right) frequencyEditor_.move(1);
    if (keys & Keypad::Up) frequencyEditor_.adjust(1);
    if (keys & Keypad::Down) frequencyEditor_.adjust(-1);
    if (keys & (Keypad::Up | Keypad::Down)) {
        using Caps = generator::Capabilities;
        auto settings = output.settings();
        const auto before = settings;
        generator::Tuning::set(settings, frequencyEditor_.value());
        // The module's amplitude follows its limit at the new frequency.
        if (Caps::Amplitude && !settings.arbitrary())
            settings.amplitudeMillivolts = std::min(settings.amplitudeMillivolts,
                Caps::amplitudeLimitMillivolts(settings.shape, generator::Frequency::millihertz(settings.frequencyHz)));
        if (!settings.same(before) && !applyGenerator(settings, now)) {
            view_.notify(Tooltip::Unavailable, settings.arbitrary() ? tr(TextId::MsgUnsupportedSampleRate) : tr(TextId::MsgUnsupportedOutputFrequency), now);
            syncGeneratorFrequency(); // The value in force again.
            return;
        }
    }
    view_.generatorFrequency(frequencyEditor_);
}
} // namespace openosc
