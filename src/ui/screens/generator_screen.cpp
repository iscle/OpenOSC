#include "openosc/ui/screens/generator_screen.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/generator/capabilities.hpp"
#include "openosc/generator/frequency.hpp"
#include "openosc/ui/scope/format.hpp"
#include <cstdio>
#include <cstring>

namespace openosc::ui {
namespace {
// The cards' shape names: the menus' where they fit a card, shorter ones where not.
constexpr TextId Shapes[] = {TextId::ShapeSine, TextId::ShapeSquare, TextId::ShapeTriangle, TextId::ShapeHalfSine, TextId::CardShapePositiveSine,
                             TextId::ShapeSawtooth, TextId::CardShapeArbitrary};
static_assert(sizeof Shapes / sizeof *Shapes == generator::ShapeCount);
// A quantity with a space before its unit ("344 kHz"): the line under the digits is a sentence.
void spaced(double value, const char *unit, char *output, size_t capacity) {
    char text[24];
    if (!plot::Format::quantity(value, unit, text, sizeof text)) { std::snprintf(output, capacity, "--"); return; }
    size_t digits = 0;
    while (text[digits] && (text[digits] == '-' || text[digits] == '.' || (text[digits] >= '0' && text[digits] <= '9'))) ++digits;
    std::snprintf(output, capacity, "%.*s %s", int(digits), text, text + digits);
}
TextId shapeName(generator::Shape shape) { return unsigned(shape) < generator::ShapeCount ? Shapes[unsigned(shape)] : TextId::CardShapeInvalid; }
} // namespace
void GeneratorScreen::digits() {
    const auto &t = host_.theme();
    const auto *styles = t.elements[unsigned(MeasurementMode::Generator)];
    const FrequencyDigits::Colors colors{styles[unsigned(ElementId::Reading)].color, t.accent, ParameterBar::ink(t.accent),
                                         styles[unsigned(ElementId::Unit)].color};
    if (shown_) host_.frequencyDigits().show(editor_, colors);
    else host_.frequencyDigits().blank("Hz", colors);
}
void GeneratorScreen::activate(const ApplicationState &) {
    host_.elements().text(ElementId::Details, tr(TextId::FrequencyTitle)); // The frequency block's title, also on a rebuilt view.
    if (shown_) { update(snapshot_); return; } // Restore the last known output state.
    cards(); // Initial values are "--" and Off.
    host_.status(TextId::GeneratorState, StatusTone::Accent);
    host_.elements().text(ElementId::Measurements, "");
    digits();
    host_.generatorOutput("", false); // Not known yet.
}
void GeneratorScreen::frequency(const FrequencyEditor &editor) {
    editor_ = editor;
    given_ = true;
    if (host_.mode() == MeasurementMode::Generator && shown_ && !host_.overlayActive()) digits();
}
// F1 Wave, F2 Frequency (back to the screen, where its digits are edited), F3 Params, F4 Back from
// the list or Cancel of a field; the open panel's card accented.
const SoftKeys &GeneratorScreen::keys(const GeneratorKeys &keys) {
    using Panel = GeneratorKeys::Panel;
    values();
    const TextId rateLabel = snapshot_.requested.arbitrary() ? TextId::CounterSampleRate : TextId::Frequency;
    keys_ = {};
    keys_.keys[0] = {TextId::Wave, shape(), true};
    keys_.keys[1] = SoftKey{rateLabel, frequency_, true};
    keys_.keys[2] = {TextId::CardParameters, params_, true};
    keys_.keys[3] = keys.editing ? SoftKey{TextId::Cancel, TextId::Field, true} : SoftKey{TextId::Back, TextId::MsgMain, true};
    keys_.selected = keys.panel == Panel::Wave ? 0 : keys.panel == Panel::Params ? 2 : SoftKeys::None;
    return keys_;
}
void GeneratorScreen::status(const generator::Snapshot &snapshot) {
    // The ZT706S module answers asynchronously: SENDING while a frame is on the wire or waits for its
    // acknowledge, NO ACK when none came (the output state is then unknown). Else which instrument
    // this is: the output's state is the pill by the frequency and the Output key.
    const bool error = snapshot.status == DataStatus::HardwareError, silent = snapshot.status == DataStatus::Timeout;
    const bool busy = snapshot.status == DataStatus::Busy;
    const TextId state = error ? TextId::GeneratorOutputError : silent ? TextId::GeneratorNoAck : busy ? TextId::GeneratorSending : TextId::GeneratorState;
    host_.status(state, error || silent ? StatusTone::Alert : busy ? StatusTone::Neutral : StatusTone::Accent);
    // The state where the eye is, by the frequency: only one the instrument knows.
    const bool known = !error && !silent && !busy;
    host_.generatorOutput(!known ? TextRef("") : TextRef(snapshot.enabled ? TextId::GeneratorOutputOn : TextId::GeneratorOutputOff), snapshot.enabled);
}
KeyHints GeneratorScreen::keyHints() const {
    KeyHints hints;
    hints.leftRight(TextId::HintDigit).upDown(TextId::HintValue);
    return hints.press("F2", editor_.samples() ? "S/s / kS/s / MS/s" : "Hz / kHz / MHz").press("HOLD", TextId::HintOutput);
}
void GeneratorScreen::update(const generator::Snapshot &snapshot) {
    auto &elements = host_.elements();
    status(snapshot);
    const auto &requested = snapshot.requested;
    const bool arbitrary = requested.arbitrary();
    // Arbitrary: the digits are its sample rate; the line under them says the frequency that repeats
    // the loaded points at.
    elements.text(ElementId::Details, tr(arbitrary ? TextId::SampleRateTitle : TextId::FrequencyTitle));
    using Tuning = generator::Tuning;
    // The editor given (frequency()) is at this value: its digit and unit stay. Another value (no
    // editor was given, or not for this output): the value's own unit, its first digit marked.
    const uint64_t value = Tuning::value(requested), maximum = Tuning::maximum(requested, snapshot.timerHz);
    if (!given_ || value != editor_.value() || arbitrary != editor_.samples()) editor_.begin(value, maximum, Tuning::minimum(requested), arbitrary);
    else editor_.sync(value, maximum, Tuning::minimum(requested), arbitrary);
    given_ = true;
    char applied[32] = "--";
    if (snapshot.applied.actualHz.valid())
        spaced(snapshot.applied.actualHz.value(), "Hz", applied, sizeof applied);
    // One plain line under the digits: what this model can do with the shape and what it does now,
    // "at the limit" when the set frequency is that maximum. The limit comes from the driver's own
    // rule (Capabilities). Its shorter versions for a narrow language.
    const auto statement = [&](i18n::Variant variant, char *output, size_t capacity) {
        if (arbitrary && !snapshot.arbitraryPoints) { i18n::copy(output, capacity, TextId::MsgNoAwgWaveformLoaded, variant); return; }
        if (arbitrary) { // The rate that plays: the DAC timer's, or the module's ClockHz / divisor (nominal).
            char rate[24] = "--";
            if (snapshot.applied.actualHz.valid() && snapshot.applied.count)
                spaced(snapshot.applied.actualHz.value() * snapshot.applied.count, "S/s", rate, sizeof rate);
            i18n::format<TextId::GeneratorAppliedPoints>(output, capacity, variant, applied, i18n::Integer(long(snapshot.arbitraryPoints)), rate);
            return;
        }
        const uint64_t maximum = generator::Capabilities::maximumMillihertz(requested.shape, requested.level, snapshot.timerHz);
        char limit[24];
        spaced(double(maximum) / 1000, "Hz", limit, sizeof limit);
        const char *shape = tr(generator::ShapeTexts[unsigned(requested.shape) % generator::ShapeCount]);
        if (generator::Frequency::millihertz(requested.frequencyHz) >= maximum) i18n::format<TextId::GeneratorLimitReached>(output, capacity, variant, shape, limit);
        else i18n::format<TextId::GeneratorLimitApplied>(output, capacity, variant, shape, limit, applied);
    };
    char text[3][160];
    statement(i18n::Variant::Full, text[0], sizeof text[0]);
    statement(i18n::Variant::Short, text[1], sizeof text[1]);
    statement(i18n::Variant::Compact, text[2], sizeof text[2]);
    const char *const lines[] = {text[0], text[1], text[2]};
    host_.statement(lines, 3);
    snapshot_ = snapshot; shown_ = true;
    digits();
    cards();
    host_.preview().update(snapshot.requested,
        host_.theme().elements[unsigned(MeasurementMode::Generator)][unsigned(ElementId::Preview)].color,
        snapshot.arbitrarySamples, snapshot.arbitraryPoints, snapshot.arbitraryRevision);
}
void GeneratorScreen::values() {
    const auto &s = snapshot_.requested;
    shape_ = shapeName(s.shape);
    if (shown_ && s.arbitrary()) plot::Format::quantity(double(s.arbitrarySamplesPerSecond), "S/s", frequency_, sizeof frequency_);
    else if (shown_) plot::Format::quantity(s.frequencyHz.value(), "Hz", frequency_, sizeof frequency_);
    // The level's name or the amplitude, a square's too (its duty is in the list by the preview).
    if (!shown_) i18n::copy(params_, sizeof params_, TextId::GeneratorFixed);
    else if (s.arbitrary() && snapshot_.arbitraryPoints) i18n::format<TextId::GeneratorPoints>(params_, sizeof params_, i18n::Integer(long(snapshot_.arbitraryPoints)));
    else generator::LevelText::name(s, params_, sizeof params_);
}
// Wave, Frequency (its digits are being edited on the screen: the card in the highlight), Level or
// Amplitude (the Params panel), Output: filled in the generator's colour while the output is on.
void GeneratorScreen::cards() {
    values();
    auto &bar = host_.parameters();
    const auto &s = snapshot_.requested;
    bar.item(0, TextId::Wave, shape());
    bar.item(1, s.arbitrary() ? TextId::CounterSampleRate : TextId::Frequency, TextId::KeyEditing);
    bar.item(2, s.arbitrary() ? TextId::CardParameters : generator::Capabilities::Levels ? TextId::Level : TextId::Amplitude, params_);
    // The pill's own word in its short version ("ON"): the same state in the same letters.
    bar.item(3, TextId::CardOutput, tr(snapshot_.enabled ? TextId::GeneratorOutputOn : TextId::GeneratorOutputOff, i18n::Variant::Short));
    bar.tint(1, ParameterBar::Tint::Accent);
    bar.select(1);
    const auto &t = host_.theme();
    bar.lit(3, shown_ && snapshot_.enabled, t.elements[unsigned(MeasurementMode::Generator)][unsigned(ElementId::Parameters)].color);
}
} // namespace openosc::ui
