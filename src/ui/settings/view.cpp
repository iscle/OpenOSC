#include "openosc/ui/settings/view.hpp"
#include "openosc/ui/components/property_rows.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include <cstdio>
#include <cstring>

namespace openosc::ui {
lv_obj_t *SettingsView::text(const char *value, int x, int y, int width, unsigned size) {
    auto *label = content_ ? content_->text(parent_,value,x,y) : Elements::label(parent_, value, x, y);
    lv_obj_set_size(label, width, size + 5);
    lv_obj_set_style_text_font(label, Elements::font(size), 0);
    return label;
}
int SettingsView::menu(const SettingsMenu &menu, const SettingsProperties &rows, const PropertyNavigator &navigator, const char *persistence) {
    MenuContent local;
    auto &content = content_ ? *content_ : local;
    const auto shown = menu.page();
    if (shown == SettingsPage::Root) { // The brightness with its level under it, then the categories.
        const PropertyRows place{Top, HomePitch, HomePitch - 1, HomeVisible, X, Width};
        const unsigned first = homeFirst(navigator.row());
        int y = Top;
        for (unsigned i = first; i < rows.count() && i < first + HomeVisible; ++i) {
            const bool level = menu.entry(i).action == SettingsAction::Brightness;
            place.row(content, parent_, rows, navigator, palette_, i, y, level ? HomeFirst : place.height, level ? 20 : 0);
            y += level ? HomeFirst + HomeGap : HomePitch;
        }
        content.scrollbar(parent_, lv_obj_get_width(parent_) - PropertyRows::ScrollbarX, Top, HomeFirst + HomeGap + int(HomeVisible - 1) * HomePitch - 1,
                          first, HomeVisible, rows.count(), palette_);
        return Top;
    }
    int firstY = Top;
    const TextId id = shown == SettingsPage::Appearance ? (rows.preferences().useBuiltinTheme() ? TextId::ThemeBuiltIn : TextId::ThemeCustom)
        : shown == SettingsPage::Performance ? TextId::HeaderPerformance
        : shown == SettingsPage::Power ? TextId::HeaderPower
        : shown == SettingsPage::Calibration ? TextId::HeaderCalibration
        : shown == SettingsPage::Gain ? TextId::HeaderGain
        : shown == SettingsPage::Interleave ? TextId::HeaderInterleave
        : shown == SettingsPage::ScopeKeys ? TextId::HeaderScopeKeys : TextId::Count;
    const char *header = shown == SettingsPage::Files ? persistence : id != TextId::Count ? tr(id) : nullptr;
    // A number under its digit cursor has the whole page (NumberBox): no header line meanwhile.
    const bool cursor = navigator.mode() == PropertyNavigator::Mode::Number && rows.digits(navigator.row());
    if (header && header[0] && !cursor) { // One muted line: the header's shorter version, then the condensed 11, then an ellipsis.
        constexpr int HeaderWidth = Width - 12;
        auto *label = text(header, X + 6, Top, HeaderWidth);
        const auto candidates = id != TextId::Count && shown != SettingsPage::Files ? TextCandidates::of(id) : TextCandidates::of(header);
        const auto policy = TextPolicy::faces(Elements::font(12), Elements::font(11), true);
        const auto choice = TextFit::choose(candidates, policy, HeaderWidth, Header);
        TextDiagnostics::report("Settings.header", candidates, policy, choice, HeaderWidth, Header);
        TextFit::apply(label, choice);
        lv_obj_set_style_text_color(label, lv_color_hex(palette_.secondary), 0);
        firstY = Top + Header;
    }
    page(firstY).draw(content, parent_, rows, navigator, palette_);
    return firstY;
}
} // namespace openosc::ui
