#pragma once
#include "openosc/instrument/mode.hpp"
#include "openosc/settings/theme.hpp"
#include "lvgl.h"

namespace openosc::ui {
// The instrument switcher: MODE opens it over the bottom of the screen in front, which stays live
// and undimmed above it: four compact tiles above F1..F4 (Scope, DMM, Generator, Bode), each a small
// drawn sign, its name and one line of state, the highlighted one framed in the accent. The keys
// are its owner's (F1-F4 open a tile, MODE highlights the next, a second's wait opens the
// highlighted one): the hint line under it and the soft keys say so. One self-drawn object, created
// with the first show, then only shown, redrawn or hidden; it keeps a copy of the four state lines
// and nothing else.
class Switcher {
public:
    static constexpr unsigned Tiles = 4, Bode = 3; // The tiles: MeasurementMode's three, then Bode.
    static constexpr int Width = 320, Height = 67;
    struct Data {
        uint8_t current = 0;          // The highlighted tile: the one a wait opens.
        bool generatorOn = false;     // The generator's state line in its colour.
        char status[Tiles][28] = {};  // One line each ("ON 1kHz", "DC V"); empty: none.
    };
    struct Colors {
        uint32_t panel = 0, rule = 0, text = 0, muted = 0, accent = 0, tile = 0, signs[Tiles] = {};
        static Colors of(const Theme &theme);
    };
    void clear() { if (object_) lv_obj_delete(object_); } // Before its parent is rebuilt.
    void show(lv_obj_t *parent, int y, const Data &data, const Colors &colors);
    void hide() { if (object_ && !lv_obj_is_hidden(object_)) lv_obj_set_hidden(object_, true); }
    bool visible() const { return object_ && !lv_obj_is_hidden(object_); }
    lv_obj_t *object() const { return object_; }
    const Data &data() const { return data_; }

private:
    static void draw(lv_event_t *event);
    lv_obj_t *object_ = nullptr;
    Data data_;
    Colors colors_;
};
} // namespace openosc::ui
