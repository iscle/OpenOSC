#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdint>
#include "openosc/generator/waveform.hpp"
#include "openosc/i18n/text.hpp"

namespace openosc::ui {
// What a row is, so that one navigator and one renderer serve every menu (PropertyNavigator):
// Choice: one of options() named values, picked in a list; Toggle: Off/On; Number: stepped with
// adjust(); Action: does something (or asks first); Page: opens a child list; Info: shows a value.
enum class PropertyKind : uint8_t { Choice, Toggle, Number, Action, Page, Info };
class PropertyList {
public:
    virtual ~PropertyList() = default;
    virtual const char *title() const = 0;
    // The F1..F4 card (0..3) the panel belongs to and highlights while open; -1: the screen's default.
    virtual int softKey() const { return -1; }
    virtual const char *notice() const { return nullptr; }
    // On the Scope: drawn as a side panel (ui::SidePanel) with the trace live beside it, not as a
    // menu over the whole screen. Default: a menu.
    virtual bool side() const { return false; }
    // A side panel's row drawn as the tabs in its title row (the Channel panel's CH1/CH2) and not
    // among its rows (the selection skips it); its options are the tabs. -1, the default: none.
    virtual int tabs() const { return -1; }
    virtual const generator::Settings *preview() const { return nullptr; }
    // With an Arbitrary preview: the loaded waveform's codes (null: none), their count and revision.
    virtual const uint16_t *previewSamples(unsigned &points, uint32_t &revision) const { points = 0; revision = 0; return nullptr; }
    virtual unsigned count() const = 0;
    virtual PropertyKind kind(unsigned row) const = 0;
    // The row's name: a localized text (whose shorter versions MenuRow may take), or Count when the
    // list builds it at run time in name(). By default name() writes nameId()'s text.
    virtual TextId nameId(unsigned) const { return TextId::Count; }
    virtual void name(unsigned row, char *output, size_t capacity) const;
    // The row's current (draft) value; empty for actions and pages.
    virtual void value(unsigned row, char *output, size_t capacity) const;
    // The value only sums up what the row leads to (Settings' home: "80%, Theme: Built-in"): drawn
    // small and muted, and left out where the whole name leaves it no room. Default: a setting.
    // The value as a catalogue text, where it is one: a narrow place (ui::SidePanel) takes its shorter
    // versions before it cuts anything. Count: only value() says it.
    virtual TextId valueId(unsigned) const { return TextId::Count; }
    virtual bool summary(unsigned) const { return false; }
    // Choice: how many options, which one is current, their names. Toggle: two, Off and On.
    virtual unsigned options(unsigned row) const { return kind(row) == PropertyKind::Toggle ? 2 : 0; }
    virtual unsigned option(unsigned) const { return 0; }
    virtual void optionName(unsigned row, unsigned index, char *output, size_t capacity) const;
    // Makes option `index` current; false when the list refuses it (notice() says why). By
    // default by stepping adjust() towards it.
    virtual bool choose(unsigned row, unsigned index);
    // Number (and the default choose): one step up or down; Up/Down step coarseStep() at a time
    // (Left/Right always 1). Default 1: Up/Down and Left/Right alike.
    virtual void adjust(unsigned, int) {}
    virtual int coarseStep(unsigned) const { return 1; }
    // Number: its edit has a digit cursor (PropertyNavigator, NumberBox). True where one adjust() step
    // changes the last digit of value()'s text (by one, or by the row's grid: 5 mV, 25 codes), so that
    // 10^n steps at a time change the digit n places before it: Left/Right then move the cursor,
    // Up/Down change the value by the cursor's digit. False, the default: the steps are not a
    // digit's (a series of rates, a level in pixels); Left/Right step it, Up/Down coarseStep() steps.
    virtual bool digits(unsigned) const { return false; }
    // Number: what `scale` adjust() steps are, with their unit ("10 mV", "5%"), for the edit box
    // (NumberBox). Empty, the default: the list names none, the box shows no step.
    virtual void step(unsigned, int, char *output, size_t capacity) const { if (capacity) *output = 0; }
    // Number: one line under the value being edited (what it leads to: "Expected span: 64 codes").
    // Empty, the default: none.
    virtual void editNote(unsigned, char *output, size_t capacity) const { if (capacity) *output = 0; }
    // Colour samples (ColorSwatch): option `index` of `row` is a colour, its 0xRRGGBB (Default: the
    // inherited colour when it is known); the row's value is a colour (a colour choice, the R/G/B
    // numbers: the colour they make). False, the default: no sample, the row is drawn as before.
    virtual bool optionSwatch(unsigned, unsigned, uint32_t &) const { return false; }
    virtual bool valueSwatch(unsigned, uint32_t &) const { return false; }
    // Number: its value, and setting it back to one it had (cancel); the slider range where it has one.
    virtual int32_t number(unsigned) const { return 0; }
    virtual void setNumber(unsigned, int32_t) {}
    virtual bool range(unsigned, int32_t &, int32_t &) const { return false; }
    // A Number edit finished with MENU changed the field (Changed, else nothing to commit): by
    // default its number differs from the one it began with.
    virtual bool edited(unsigned row, int32_t saved) const { return number(row) != saved; }
    // A Number edit begins, and is cancelled (F4, MODE): by default the number it began with is set
    // back; a list whose steps change other values too (GEN: frequency, level, codes) keeps all of
    // them at beginEdit and restores them at cancelEdit.
    virtual void beginEdit(unsigned) {}
    virtual void cancelEdit(unsigned row, int32_t saved) { setNumber(row, saved); }
};
} // namespace openosc::ui
