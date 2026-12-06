#pragma once
#include "openosc/ui/screens/instrument_screen.hpp"
#include "openosc/ui/components/key_hints.hpp"
#include "openosc/ui/components/soft_keys.hpp"
#include "openosc/ui/editors/frequency_editor.hpp"

namespace openosc::ui {
// What F1-F4 do on the generator screen now: its own keys (Main: Wave, Frequency being edited on
// the screen, Level or Amplitude, Output), or a panel's (Wave, Params): F1 Wave, F2 Frequency (back
// to the screen, where it is edited), F3 Params, F4 Back in a panel's list or Cancel while a field
// is edited.
struct GeneratorKeys {
    enum class Panel : uint8_t { Main, Wave, Params };
    Panel panel = Panel::Main;
    bool editing = false;      // A field in progress (Choice or Number): F4 cancels it.
};
class GeneratorScreen final : public InstrumentScreen {
public:
    using InstrumentScreen::InstrumentScreen;
    // Back to the screen's own keys, with the last output shown as it is (not placeholders).
    void activate(const ApplicationState &state) override;
    void update(const generator::Snapshot &snapshot);
    void status(const generator::Snapshot &snapshot);
    // The frequency as its editor has it (the controller's: the digit and unit the user chose), kept
    // while the output's frequency is the editor's. Another frequency in an update() (no editor
    // given for it) shows in its own unit, its first digit marked.
    void frequency(const FrequencyEditor &editor);
    const FrequencyEditor &frequency() const { return editor_; }
    // A panel's keys (ParameterBar::context) with the last output's values; the texts live here.
    const SoftKeys &keys(const GeneratorKeys &keys);
    // What the keys beside F1-F4 do on the generator's own screen (ApplicationView::keyHints):
    // Left/Right move to another digit, Up/Down change it, F2 steps the unit, HOLD switches the output.
    KeyHints keyHints() const;
    bool hintsReady() const { return shown_; } // An output state is known: the hints name real parameters.

private:
    void values(); // The cards' values from the last output: shape, frequency, duty or level.
    void cards();  // The screen's own four cards (Main).
    void digits(); // The editor's digits in the theme's colours.
    generator::Snapshot snapshot_;
    SoftKeys keys_;
    FrequencyEditor editor_;
    TextRef shape() const { return shown_ ? TextRef(shape_) : TextRef("--"); } // The card's shape: its short name.
    TextId shape_ = TextId::Count;
    char frequency_[32] = "--", params_[48] = "";
    bool shown_ = false; // snapshot_ holds an update: activate() shows it rather than placeholders.
    bool given_ = false; // editor_ holds a value (the controller's editor, or an update's).
};
} // namespace openosc::ui
