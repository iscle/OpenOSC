#pragma once
#include "openosc/ui/editors/property_list.hpp"

namespace openosc::ui {
// The keys of every property list, one way (Settings, Scope, DMM and GEN panels):
// Browse: Up/Down rows; MENU opens the row (a Choice list, a Number edit), switches a Toggle,
//         runs an Action or opens a Page; Right opens a Page, and takes the next option of a Choice
//         (the first after the last) or switches a Toggle, once per press (not on its auto-repeat);
//         F4 goes back. Left defaults to Back; as Step it takes the previous choice without
//         wrapping, or turns an enabled toggle off, once per press.
// Choice: Up/Down move the draft; in Step mode Left/Right move it without wrapping or repeating.
//         MENU commits; F4 (or Left in Back mode) cancels.
// Number: with a digit cursor (PropertyList::digits) Left/Right move the cursor a digit (F2 and F1
//         too: the step x10 and /10), Up/Down change the value by that digit, at most to one digit
//         before the value's first; else Left/Right step the value and Up/Down coarseStep() steps.
//         MENU keeps it; F4 restores it; restoreDefault() (F3) sets the default, still being edited.
// One field at a time is committed: a Choice taken, a Toggle switched, a Number finished with MENU
// (Changed). A Number's steps (Stepped) and its F4 restore (Restored) are the edit in progress: an
// owner that previews live (brightness) applies them, every other owner only redraws its draft.
// The navigator changes the list only through choose(), adjust() and cancelEdit().
class PropertyNavigator {
public:
    enum class Mode : uint8_t { Browse, Choice, Number };
    enum class Outcome : uint8_t {
        None,     // Nothing to do (or only a redraw: the row or the draft moved).
        Changed,  // A field committed: a choice taken, a toggle, a number edit finished with a new value.
        Stepped,  // A number edit's step: the draft value only.
        Restored, // A number edit cancelled (F4): the value it began with is back in the list.
        Refused,  // The list refused the choice or toggle: its notice() says why.
        Back,     // F4 or Left in Browse.
        Activate, // MENU on an Action row.
        Open      // MENU or Right on a Page row.
    };
    void reset(unsigned row = 0) { row_ = row; mode_ = Mode::Browse; draft_ = 0; saved_ = 0; scale_ = 1; }
    Outcome keys(uint32_t keys, PropertyList &list);
    // Of the keys the next keys() call gets, those that are a held arrow's auto-repeat (KeyEvents::repeat);
    // that call alone uses them. Never set: every key is a press.
    void repeats(uint32_t keys) { repeated_ = keys; }
    // A Scope side panel (ui::SidePanel): its rows show their value between two carets, so Left and
    // Right change it in place whatever Menu left step says (F4 alone goes back), a Number's too:
    // each press or repeat is one step, committed at once (Changed). MENU still opens the full list
    // or the number's edit. reset() keeps it; its owner sets it with each panel it opens.
    void direct(bool enabled) { direct_ = enabled; }
    bool direct() const { return direct_; }
    // The selected row back to what `defaults` (the same list in its default state) has there, as
    // one committed field: Changed, None (already so, or a row with nothing to set) or Refused.
    // A Number being edited takes the default as its draft (Stepped): MENU still keeps, F4 restores.
    Outcome restoreDefault(PropertyList &list, const PropertyList &defaults);
    void leftStep(bool enabled) { leftStep_ = enabled; }
    bool leftSteps() const { return leftStep_; } // Left takes the previous choice (else it goes back).
    bool backPressed(uint32_t keys) const;
    // Leaves a list or number edit as if F4 were pressed (MODE, Remote, power off while a list is
    // open); true if a number was restored, which its owner then applies.
    bool cancel(PropertyList &list);
    unsigned row() const { return row_; }
    Mode mode() const { return mode_; }
    unsigned draft() const { return draft_; }
    // A Number edit's digit cursor: Up/Down take scale() adjust() steps, the digit digit() places
    // before the value's last one. canCoarsen(): the cursor has a digit to its left to go to.
    int scale() const { return scale_; }
    unsigned digit() const;
    bool canCoarsen(const PropertyList &list) const;

private:
    void restore(PropertyList &list) const;
    Outcome next(PropertyList &list, bool previous = false) const;
    unsigned row_ = 0, draft_ = 0;
    uint32_t repeated_ = 0;
    int32_t saved_ = 0, scale_ = 1;
    Mode mode_ = Mode::Browse;
    bool leftStep_ = false, direct_ = false;
};
} // namespace openosc::ui
