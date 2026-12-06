#include "openosc/ui/components/property_rows.hpp"
#include "openosc/i18n/text.hpp"
#include <cstdio>

namespace openosc::ui {
void PropertyRows::row(MenuContent &content, lv_obj_t *parent, const PropertyList &list, const PropertyNavigator &navigator,
                       const MenuPalette &palette, unsigned i, int y, int height, int band) const {
    char name[96], current[96], value[104];
    list.name(i, name, sizeof name);
    list.value(i, current, sizeof current);
    const auto kind = list.kind(i);
    const bool editing = i == navigator.row() && navigator.mode() == PropertyNavigator::Mode::Number;
    std::snprintf(value, sizeof value, "%s", current);
    int32_t minimum = 0, maximum = 0;
    uint32_t rgb = 0;
    const bool ranged = kind == PropertyKind::Number && !editing && list.range(i, minimum, maximum), slider = ranged && !band;
    const bool swatch = list.valueSwatch(i, rgb); // Colour rows only.
    // The arrow keys that act on the row (PropertyNavigator): Right opens a Page and takes a
    // Choice's next option, Left its previous one where Left steps (else Left goes back: no mark);
    // both step a Number being edited, and one whose level stands under it (Left/Right act at once).
    using Marks = MenuRow::Trail::Marks;
    const Marks marks = kind == PropertyKind::Page ? Marks::Right
        : kind == PropertyKind::Number ? (editing || band ? Marks::Both : Marks::None)
        : kind == PropertyKind::Choice && list.options(i) > 1 ? (navigator.leftSteps() ? Marks::Both : Marks::Right) : Marks::None;
    // What stands in the value's place, so that the name is fitted to the room left.
    const MenuRow::Trail trail{kind == PropertyKind::Toggle ? MenuRow::ToggleWidth : slider ? MenuRow::SliderWidth : 0, swatch, false, marks,
                               list.summary(i), band};
    const TextId id = list.nameId(i);
    auto &row = content.nextRow();
    row.update(parent, y, height, id != TextId::Count ? TextCandidates::of(id) : TextCandidates::of(name),
               kind == PropertyKind::Toggle ? "" : value, i == navigator.row(), palette, x, width, trail);
    if (kind == PropertyKind::Toggle) row.toggle(list.option(i));
    else if (slider) row.slider(unsigned(list.number(i) - minimum), 0, unsigned(maximum - minimum));
    else if (ranged) row.bar(unsigned(list.number(i) - minimum), 0, unsigned(maximum - minimum));
    if (swatch) row.valueSwatch(rgb);
}
void PropertyRows::draw(MenuContent &content, lv_obj_t *parent, const PropertyList &list, const PropertyNavigator &navigator,
                        const MenuPalette &palette) const {
    const unsigned start = first(navigator.row());
    for (unsigned i = start; i < list.count() && i < start + visible; ++i)
        row(content, parent, list, navigator, palette, i, top + int(i - start) * pitch, height);
    // Where the page stands in the list: a thin bar at the menu's right edge, beside the rows
    // (not beside a number under its digit cursor: ui::NumberBox stands over the rows then).
    if (navigator.mode() == PropertyNavigator::Mode::Number && navigator.row() < list.count() && list.digits(navigator.row())) return;
    content.scrollbar(parent, lv_obj_get_width(parent) - ScrollbarX, top, int(visible - 1) * pitch + height, start, visible, list.count(), palette);
}
} // namespace openosc::ui
