#include "openosc/ui/editors/property_navigator.hpp"
#include "openosc/platform/input.hpp"

namespace openosc::ui {
void PropertyNavigator::restore(PropertyList &list) const { list.cancelEdit(row_, saved_); }
bool PropertyNavigator::cancel(PropertyList &list) {
    // A row gone or no longer a Number keeps its value: the restore never lands on another row.
    const bool number = mode_ == Mode::Number && row_ < list.count() && list.kind(row_) == PropertyKind::Number;
    if (number) restore(list);
    mode_ = Mode::Browse;
    return number;
}
bool PropertyNavigator::backPressed(uint32_t keys) const {
    return (keys & Keypad::F4) || (!leftStep_ && !direct_ && (keys & Keypad::Left & ~repeated_));
}
// Forward wraps. Backward stops at the first option and leaves a legacy value alone.
PropertyNavigator::Outcome PropertyNavigator::next(PropertyList &list, bool previous) const {
    const unsigned current = list.option(row_);
    if (list.kind(row_) == PropertyKind::Toggle) {
        if (previous && !current) return Outcome::None;
        return list.choose(row_, current ? 0 : 1) ? Outcome::Changed : Outcome::Refused;
    }
    const unsigned options = list.options(row_);
    if (!options || (previous && (!current || current >= options))) return Outcome::None;
    const unsigned next = previous ? current - 1 : current < options ? (current + 1) % options : 0;
    if (next == current) return Outcome::None;
    return list.choose(row_, next) ? Outcome::Changed : Outcome::Refused;
}
unsigned PropertyNavigator::digit() const {
    unsigned n = 0;
    for (int32_t s = scale_; s >= 10; s /= 10) ++n;
    return n;
}
// One digit more to the left: at most one before the value's first digit (a leading zero's place),
// and never a step wider than the row's whole range.
bool PropertyNavigator::canCoarsen(const PropertyList &list) const {
    if (mode_ != Mode::Number || row_ >= list.count() || !list.digits(row_) || scale_ >= 100000000) return false;
    int32_t minimum = 0, maximum = 0;
    if (list.range(row_, minimum, maximum) && int64_t(scale_) * 10 > int64_t(maximum) - minimum) return false;
    char value[48];
    list.value(row_, value, sizeof value);
    unsigned shown = 0; // The digits of the value's number, not those of a limit named after it.
    const char *c = value;
    while (*c && (*c < '0' || *c > '9')) ++c;
    for (; (*c >= '0' && *c <= '9') || (*c == '.' && c[1] >= '0' && c[1] <= '9'); ++c) shown += *c != '.';
    return digit() < shown;
}
PropertyNavigator::Outcome PropertyNavigator::restoreDefault(PropertyList &list, const PropertyList &defaults) {
    if (row_ >= list.count() || row_ >= defaults.count() || list.kind(row_) != defaults.kind(row_)) return Outcome::None;
    if (mode_ == Mode::Number && list.kind(row_) == PropertyKind::Number) {
        if (defaults.number(row_) == list.number(row_)) return Outcome::None;
        list.setNumber(row_, defaults.number(row_));
        return Outcome::Stepped;
    }
    if (mode_ != Mode::Browse) return Outcome::None;
    switch (list.kind(row_)) {
    case PropertyKind::Choice:
    case PropertyKind::Toggle: {
        const unsigned wanted = defaults.option(row_);
        if (wanted == list.option(row_) || wanted >= list.options(row_)) return Outcome::None;
        return list.choose(row_, wanted) ? Outcome::Changed : Outcome::Refused;
    }
    case PropertyKind::Number: {
        const int32_t saved = list.number(row_);
        if (defaults.number(row_) == saved) return Outcome::None;
        list.beginEdit(row_);
        list.setNumber(row_, defaults.number(row_));
        return list.edited(row_, saved) ? Outcome::Changed : Outcome::None;
    }
    default: return Outcome::None;
    }
}
PropertyNavigator::Outcome PropertyNavigator::keys(uint32_t keys, PropertyList &list) {
    const bool back = backPressed(keys);
    const uint32_t pressed = keys & ~repeated_;
    repeated_ = 0; // This call's only.
    const unsigned count = list.count();
    if (!keys) return Outcome::None;
    if (!count) { mode_ = Mode::Browse; return Outcome::None; } // Emptied: an open list or edit closes, no row to read.
    const bool gone = row_ >= count;
    if (gone) row_ = count - 1;
    const auto kind = list.kind(row_);
    // An open list or edit whose row is gone (or now another kind): the key only closes it.
    if ((mode_ == Mode::Choice && (gone || kind != PropertyKind::Choice)) || (mode_ == Mode::Number && (gone || kind != PropertyKind::Number))) {
        mode_ = Mode::Browse; return Outcome::None;
    }
    switch (mode_) {
    case Mode::Choice: {
        const unsigned options = list.options(row_);
        if (!options) { mode_ = Mode::Browse; return Outcome::None; } // The list emptied while open.
        if (back) { mode_ = Mode::Browse; return Outcome::None; }
        if (draft_ >= options) { draft_ = 0; return Outcome::None; } // It shrank: the key shows its first option, takes none.
        if (keys & Keypad::Menu) { // Wins over a move pressed with it.
            mode_ = Mode::Browse;
            if (draft_ == list.option(row_)) return Outcome::None;
            return list.choose(row_, draft_) ? Outcome::Changed : Outcome::Refused;
        }
        if (keys & Keypad::Up) draft_ = (draft_ + options - 1) % options;
        else if (keys & Keypad::Down) draft_ = (draft_ + 1) % options;
        else if ((leftStep_ || direct_) && (pressed & Keypad::Left) && draft_) --draft_;
        else if ((leftStep_ || direct_) && (pressed & Keypad::Right) && draft_ + 1 < options) ++draft_;
        return Outcome::None;
    }
    case Mode::Number:
        if (keys & Keypad::F4) { restore(list); mode_ = Mode::Browse; return Outcome::Restored; }
        if (keys & Keypad::Menu) { mode_ = Mode::Browse; return list.edited(row_, saved_) ? Outcome::Changed : Outcome::None; }
        if (list.digits(row_)) { // The digit cursor: Up/Down the value, Left/Right (F2/F1) the digit.
            if (keys & Keypad::Up) { list.adjust(row_, scale_); return Outcome::Stepped; }
            if (keys & Keypad::Down) { list.adjust(row_, -scale_); return Outcome::Stepped; }
            if ((keys & (Keypad::Left | Keypad::F2)) && canCoarsen(list)) scale_ *= 10;
            else if ((keys & (Keypad::Right | Keypad::F1)) && scale_ >= 10) scale_ /= 10;
            return Outcome::None;
        }
        if (keys & Keypad::Right) { list.adjust(row_, 1); return Outcome::Stepped; }
        if (keys & Keypad::Up) { list.adjust(row_, list.coarseStep(row_)); return Outcome::Stepped; }
        if (keys & Keypad::Left) { list.adjust(row_, -1); return Outcome::Stepped; }
        if (keys & Keypad::Down) { list.adjust(row_, -list.coarseStep(row_)); return Outcome::Stepped; }
        return Outcome::None;
    case Mode::Browse: break;
    }
    if (back) return Outcome::Back;
    if (keys & Keypad::Up) { row_ = (row_ + count - 1) % count; return Outcome::None; }
    if (keys & Keypad::Down) { row_ = (row_ + 1) % count; return Outcome::None; }
    if ((keys & Keypad::Right) && kind == PropertyKind::Page) return Outcome::Open;
    if (kind == PropertyKind::Choice || kind == PropertyKind::Toggle) {
        if (keys & Keypad::Right) return pressed & Keypad::Right ? next(list) : Outcome::None;
        if ((leftStep_ || direct_) && (pressed & Keypad::Left) && !(keys & Keypad::Menu)) return next(list, true);
    }
    // A side panel's Number: one step in place, committed like an edit of that one step.
    if (direct_ && kind == PropertyKind::Number && (keys & (Keypad::Left | Keypad::Right)) && !(keys & Keypad::Menu)) {
        const int32_t saved = list.number(row_);
        list.beginEdit(row_);
        list.adjust(row_, keys & Keypad::Right ? 1 : -1);
        return list.edited(row_, saved) ? Outcome::Changed : Outcome::None;
    }
    if (!(keys & Keypad::Menu)) return Outcome::None;
    switch (kind) {
    case PropertyKind::Choice:
        if (!list.options(row_)) return Outcome::None;
        // A value off the list (a legacy one) starts the draft on the first option; it stays as it
        // is until an option is taken.
        mode_ = Mode::Choice; draft_ = list.option(row_) < list.options(row_) ? list.option(row_) : 0;
        return Outcome::None;
    case PropertyKind::Toggle: return next(list);
    case PropertyKind::Number:
        mode_ = Mode::Number; saved_ = list.number(row_); list.beginEdit(row_);
        // The cursor starts on the digit Up/Down used to step (the coarse step's decade).
        scale_ = 1;
        if (list.digits(row_)) while (scale_ * 10 <= list.coarseStep(row_) && canCoarsen(list)) scale_ *= 10;
        return Outcome::None;
    case PropertyKind::Action: return Outcome::Activate;
    case PropertyKind::Page: return Outcome::Open;
    case PropertyKind::Info: return Outcome::None;
    }
    return Outcome::None;
}
} // namespace openosc::ui
