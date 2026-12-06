#pragma once
#include "lvgl.h"
#include "openosc/measurement/dmm/function.hpp"
#include "openosc/ui/components/parameter_bar.hpp"

namespace openosc::ui {
// What each DMM key selects, in the order its presses step through: F1 V DC, AC (and AC V.F.C. on
// the ZT706S); F2 resistance, continuity, diode, capacitance; F3 A DC, AC; F4 mV DC, AC and the
// thermocouple, or mA DC, AC while the DMM reports its current input. One table for the cards and
// the function list (FunctionList), so both always name the same functions.
struct MeterGroups {
    static constexpr unsigned Keys = ParameterBar::Count, Maximum = 4, CommandGroups = 5;
    struct Entry {
        dmm::Function function = dmm::Function::Unknown;
        bool vfc = false; // AC V.F.C.: V AC with its mark (dmm::Functions::vfc).
        bool operator==(const Entry &o) const { return function == o.function && vfc == o.vfc; }
    };
    // The key (0..3) of a function's group; Keys for an unknown function.
    static unsigned key(dmm::Function function);
    static dmm::CommandGroup group(unsigned key, bool currentInput);
    static unsigned functions(unsigned key, bool currentInput, Entry (&output)[Maximum]);
    static TextRef title(unsigned key, bool currentInput); // The card's first line: the group.
    // The function in a few letters for a card ("DC V", "AC mA": the same in every language; a word
    // with its shorter versions for the others). The picker shows the full names (MeterFunctions).
    static TextRef word(Entry entry);
};
// The DMM's F1..F4 cards in words: each card's title names its key's group, its value the function
// that key stands on: the decoded one on the card of its group, on the others the function the key
// returns to (`remembered`, per dmm::CommandGroup: DMM: remember function) or the group's first.
// The cards themselves (fill, focus, fonts, fitting) are ParameterBar's, shared with Scope and GEN.
class MeterCards {
public:
    void create(ParameterBar &bar) { bar_ = &bar; }
    // `remembered`: null, or CommandGroups entries (Unknown: none remembered for that group).
    void show(dmm::Function active, bool vfc, bool currentInput, const dmm::Function *remembered = nullptr);
    // The picker's candidate on its key's card (that card the selected one) until none(): what the
    // key will switch to. The cards as last shown are shown again with it, or without.
    void candidate(unsigned key, MeterGroups::Entry entry);
    void none();
    bool candidateShown() const { return candidateKey_ < MeterGroups::Keys; }
    unsigned selected() const { return selected_; } // The card of the decoded function's group (the candidate's); Keys: none.
    MeterGroups::Entry entry(unsigned key) const { return key < MeterGroups::Keys ? entries_[key] : MeterGroups::Entry(); } // Tests.

private:
    ParameterBar *bar_ = nullptr;
    void paint();
    MeterGroups::Entry entries_[MeterGroups::Keys], candidate_;
    unsigned selected_ = MeterGroups::Keys, candidateKey_ = MeterGroups::Keys;
    // show()'s arguments, for candidate() and none().
    dmm::Function active_ = dmm::Function::Unknown, remembered_[MeterGroups::CommandGroups]{};
    bool vfc_ = false, currentInput_ = false, hasRemembered_ = false;
};
} // namespace openosc::ui
