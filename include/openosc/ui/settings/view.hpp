#pragma once
#include "openosc/settings/preferences.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/settings/menu.hpp"
#include "openosc/ui/components/menu_content.hpp"
#include "openosc/ui/components/property_rows.hpp"
#include "openosc/ui/settings/properties.hpp"
#include "openosc/ui/editors/property_navigator.hpp"

namespace openosc {
struct DeviceInfo {
    uint32_t jedec = 0, capacity = 0, freeBytes = 0;
    bool storageReady = false;
    unsigned storageResult = 0, layoutResult = 0;
    const char *norError = nullptr;
};
namespace ui {
class SettingsView {
public:
    SettingsView(lv_obj_t *parent, const MenuPalette &palette, MenuContent *content = nullptr) : content_(content), parent_(parent), palette_(palette) {}
    // The menu is the whole screen between the status bar (which says the page: ApplicationView::
    // settings) and the hint line: 320 wide, its rows from Top, eight to a page, seven under a
    // header line. The home page: the brightness with its level (HomeFirst rows), then HomePitch a
    // category, HomeVisible rows in all.
    static constexpr int Top = 2, X = 4, Width = 306, Pitch = 21, Header = 16, HomeFirst = 30, HomeGap = 3, HomePitch = 22;
    static constexpr unsigned Rows = 8, HomeVisible = 7;
    static constexpr PropertyRows page(int firstY) { return {firstY, Pitch, Pitch, firstY > Top ? Rows - 1 : Rows, X, Width}; }
    // The page's rows, the navigator's row on show; returns where its rows begin (for a choice list
    // and the number box).
    int menu(const SettingsMenu &menu, const SettingsProperties &rows, const PropertyNavigator &navigator, const char *persistence);
    // The home page's first row on show with `selected` in it.
    static constexpr unsigned homeFirst(unsigned selected) { return selected >= HomeVisible ? selected - HomeVisible + 1 : 0; }
    void information(const SettingsMenu &menu, const DeviceInfo &info);

private:
    lv_obj_t *text(const char *value, int x, int y, int width = 280, unsigned size = 12);
    MenuContent *content_;
    lv_obj_t *parent_;
    const MenuPalette &palette_;
};
} // namespace ui
} // namespace openosc
