#pragma once
#include <cstdint>

namespace openosc {
// The DMM's function picker: an F1-F4 press opens the list of that key's functions with a candidate
// highlighted and sends nothing yet. The same key again moves to the next function (round the
// list), Up/Down choose (to the list's ends), MENU takes the highlighted one at once; left alone it
// is taken TakeMs after the last of these keys (the countdown the list shows). Another function key
// opens that key's list instead; the cancel key closes it with nothing sent. Only what is
// highlighted and when: the list's functions (ui::MeterGroups) and the DMM commands are the
// controller's (ApplicationController::meterKeys), the drawing ui::FunctionList's.
class MeterPicker {
public:
    static constexpr uint32_t TakeMs = 1500;
    static constexpr unsigned NoKey = 4;
    // The key that closes key's list with nothing sent: F4, or F1 for F4's own list.
    static constexpr unsigned cancelKey(unsigned key) { return key == 3 ? 0 : 3; }
    void open(unsigned key, unsigned count, unsigned highlighted, uint32_t now) {
        key_ = uint8_t(key); count_ = uint8_t(count); index_ = uint8_t(count ? highlighted % count : 0); since_ = now;
        open_ = count > 0 && key < NoKey;
    }
    void close() { open_ = false; }
    bool shown() const { return open_; }
    unsigned key() const { return open_ ? key_ : NoKey; }
    unsigned count() const { return count_; }
    unsigned index() const { return index_; }
    uint32_t since() const { return since_; } // The countdown's start: the last key that moved it.
    void next(uint32_t now) { if (open_) { index_ = uint8_t((index_ + 1) % count_); since_ = now; } }
    void move(int direction, uint32_t now) { // Up: the row above. At an end it stays (the countdown starts again).
        if (!open_) return;
        if (direction < 0 && index_) --index_;
        if (direction > 0 && index_ + 1 < count_) ++index_;
        since_ = now;
    }
    bool due(uint32_t now) const { return open_ && uint32_t(now - since_) >= TakeMs; }

private:
    uint32_t since_ = 0;
    uint8_t key_ = 0, count_ = 0, index_ = 0;
    bool open_ = false;
};
} // namespace openosc
