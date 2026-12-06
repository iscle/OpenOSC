#include "openosc/ui/components/meter_cards.hpp"

namespace openosc::ui {
namespace {
using F = dmm::Function;
using G = dmm::CommandGroup;
} // namespace
unsigned MeterGroups::key(F function) {
    // The diode is F2 although it reads volts; an unrecognised function belongs to no key.
    static constexpr unsigned keys[] = {0, 1, 2, 3, 3}; // Voltage, ResistanceGroup, Current, Millivolts, Milliamps.
    const auto group = unsigned(dmm::Functions::group(function));
    return function >= F::Unknown || group >= sizeof keys / sizeof *keys ? Keys : keys[group];
}
G MeterGroups::group(unsigned key, bool currentInput) {
    switch (key) {
    case 0: return G::Voltage;
    case 1: return G::ResistanceGroup;
    case 2: return G::Current;
    default: return currentInput ? G::Milliamps : G::Millivolts;
    }
}
unsigned MeterGroups::functions(unsigned key, bool currentInput, Entry (&output)[Maximum]) {
    switch (key) {
    case 0:
        output[0] = {F::VoltageDc}; output[1] = {F::VoltageAc};
        if (!dmm::Functions::VfcModel) return 2;
        output[2] = {F::VoltageAc, true};
        return 3;
    case 1: output[0] = {F::Resistance}; output[1] = {F::Continuity}; output[2] = {F::Diode}; output[3] = {F::Capacitance}; return 4;
    case 2: output[0] = {F::CurrentDc}; output[1] = {F::CurrentAc}; return 2;
    case 3:
        if (currentInput) { output[0] = {F::MilliampsDc}; output[1] = {F::MilliampsAc}; return 2; }
        output[0] = {F::MillivoltsDc}; output[1] = {F::MillivoltsAc}; output[2] = {F::Temperature};
        return 3;
    default: return 0;
    }
}
TextRef MeterGroups::title(unsigned key, bool currentInput) {
    switch (key) {
    case 0: return TextId::MeterKeyVolts;
    case 1: return TextId::MeterKeyOhms;
    case 2: return TextId::MeterKeyAmps;
    case 3: return currentInput ? TextId::MeterKeyMilliamps : TextId::MeterKeyMillivolts;
    default: return "";
    }
}
TextRef MeterGroups::word(Entry entry) {
    switch (entry.function) {
    case F::VoltageDc: return "DC V";
    case F::VoltageAc: return entry.vfc ? "AC V VFC" : "AC V";
    case F::Resistance: return TextId::FunctionResistance;
    case F::Continuity: return TextId::FunctionContinuity;
    case F::Diode: return TextId::FunctionDiode;
    case F::Capacitance: return TextId::FunctionCapacitance;
    case F::CurrentDc: return "DC A";
    case F::CurrentAc: return "AC A";
    case F::MillivoltsDc: return "DC mV";
    case F::MillivoltsAc: return "AC mV";
    case F::MilliampsDc: return "DC mA";
    case F::MilliampsAc: return "AC mA";
    case F::Temperature: return TextId::FunctionThermocouple;
    default: return "";
    }
}
void MeterCards::show(F active, bool vfc, bool currentInput, const F *remembered) {
    active_ = active; vfc_ = vfc; currentInput_ = currentInput; hasRemembered_ = remembered != nullptr;
    for (unsigned i = 0; i < MeterGroups::CommandGroups; ++i) remembered_[i] = remembered ? remembered[i] : F::Unknown;
    paint();
}
void MeterCards::candidate(unsigned key, MeterGroups::Entry entry) {
    if (key == candidateKey_ && entry == candidate_) return;
    candidateKey_ = key < MeterGroups::Keys ? key : MeterGroups::Keys;
    candidate_ = entry;
    paint();
}
void MeterCards::none() {
    if (candidateKey_ >= MeterGroups::Keys) return;
    candidateKey_ = MeterGroups::Keys;
    paint();
}
void MeterCards::paint() {
    if (!bar_) return;
    selected_ = MeterGroups::key(active_);
    for (unsigned key = 0; key < MeterGroups::Keys; ++key) {
        MeterGroups::Entry list[MeterGroups::Maximum];
        const unsigned count = MeterGroups::functions(key, currentInput_, list);
        MeterGroups::Entry shown = list[0];
        if (key == selected_) shown = {active_, vfc_ && active_ == F::VoltageAc};
        else if (hasRemembered_) {
            // Only a function this key can select here (never one of another group or input).
            const F last = remembered_[unsigned(MeterGroups::group(key, currentInput_))];
            for (unsigned i = 0; i < count; ++i) if (!list[i].vfc && list[i].function == last) shown = list[i];
        }
        if (key == candidateKey_) shown = candidate_;
        entries_[key] = shown;
        bar_->item(key, MeterGroups::title(key, currentInput_), MeterGroups::word(shown));
    }
    if (candidateKey_ < MeterGroups::Keys) selected_ = candidateKey_;
    bar_->select(selected_);
}
} // namespace openosc::ui
