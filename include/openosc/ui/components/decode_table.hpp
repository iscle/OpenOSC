#pragma once
#include "openosc/decode/table_text.hpp"
#include "openosc/settings/theme.hpp"
#include "openosc/ui/screens/screen_layout.hpp"
#include "lvgl.h"

namespace openosc::ui {
// The decoder's table (plan §4.2, §4.3): one self-drawn LVGL object, no label per cell. From the top
// (DecoderTableRows): where no trace is drawn (Decoder only) an overview of the record, every frame a
// mark at its place in time (an error's in red), the selected one boxed, the trigger a dashed line;
// the header (the columns' names); then `rows` events from the one that keeps the selection in
// view, or in Detail one event line by line.
// An event row is drawn in columns (TableText::cells; still mono_12, a character 115/16 px): the time
// muted and right-aligned in a column as wide as the record's times, the ID in CH1's colour, the
// DATA in the text colour in all the room that leaves (an 8-byte frame with a 29-bit ID fits beside
// a 7-character time), then the status: "ok" in green, an error's code on a filled red badge (said
// by its code too, never by colour alone), any other code muted. The selected row is outlined on
// the selection fill, its texts in their own colours; a list longer than the rows has the thin
// scrollbar at the right edge. What the decoder says of itself (the protocol, its frames and
// errors, its state) is its owner's, in the status bar.
// It draws the published result it is shown through TableText at draw time, and only while that set
// is still the owner's published one at the same revision (a publish or clear since show(): nothing
// drawn until the next show, never another record's events) and keeps no text of its own. The same
// content draws nothing.
class DecodeTable {
public:
    struct Content {
        const decoding::ResultSet *set = nullptr; // The result on show (nullptr: none yet).
        const decoding::ResultSets *sets = nullptr; // Its owner: checked again when LVGL draws.
        uint32_t revision = 0;                    // ResultSets::revision of it.
        unsigned selected = 0;
        const char *empty = "";                   // A static text: why there is no event.
        const decoding::Settings *settings = nullptr; // Detail's thresholds and formats (the job's, in force).
        bool detail = false;
        unsigned detailLine = 0;                  // Detail: its first line shown.
    };
    void create(lv_obj_t *parent);
    void colors(const Theme &theme);
    void place(int y, const DecoderTableRows &rows);
    void hide();
    void show(const Content &content);
    bool visible() const { return object_ && !lv_obj_is_hidden(object_); }
    unsigned rows() const { return rows_.events; }
    const DecoderTableRows &layout() const { return rows_; }
    unsigned first() const { return first_; } // The event in the first row.
    lv_obj_t *object() const { return object_; }
    static constexpr int TextX = 2; // Plan §4.2: 2 px either side of a full row.
    // An event row's columns: CellX in from the left (inside the selection's outline), Gap between
    // them, the status StatusWidth wide (a four-letter code on its badge in the 11 px face) ending
    // before the scrollbar, which stands ScrollbarRight from the right edge.
    static constexpr int CellX = 3, Gap = 3, StatusWidth = 26, ScrollbarRight = 4, StatusRight = 7;
    static constexpr uint32_t Good = 0x22c55e, Bad = 0xef4444, OnBad = 0xffffff; // The status bar's green and red, in every theme.
    // The DATA column's characters beside a time of `time` and an ID of `id` characters.
    static unsigned dataColumns(unsigned time, unsigned id);
    // The overview: StripX in from the left, StripWidth wide (the plot's columns), StripHeight rows from the top.
    static constexpr int StripX = 10, StripWidth = 300, StripY = 1, StripHeight = 24;

private:
    static void draw(lv_event_t *event);
    lv_obj_t *object_ = nullptr;
    Content content_;
    unsigned first_ = 0;
    DecoderTableRows rows_;
    bool drawn_ = false; // The content above is on screen (a new place or theme: drawn again).
    uint32_t foreground_ = 0xFFFFFF, background_ = 0, muted_ = 0x808080, panel_ = 0;
    uint32_t id_ = 0xfacc15, selection_ = 0x243449, outline_ = 0x38bdf8;
};
} // namespace openosc::ui
