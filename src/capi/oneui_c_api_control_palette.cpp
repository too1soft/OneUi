#include "oneui/control_palette_c.h"
#include "oneui_c_api_controls_internal.h"
#include "oneui/controls/checkbox.h"
#include "oneui/controls/switch.h"
#include "oneui/controls/tabs.h"
#include "oneui/controls/select.h"

using namespace oneui;
using namespace oneui::capi;

int oneui_widget_set_control_palette(OneUiWidget* widget, const OneUiControlPalette* palette) {
    if (palette && palette->struct_size < sizeof(OneUiControlPalette)) return 0;
    auto* check = asWidget<Checkbox>(widget);
    auto* toggle = asWidget<Switch>(widget);
    auto* tabs = asWidget<Tabs>(widget);
    auto* select = asWidget<Select>(widget);
    if (!check && !toggle && !tabs && !select) return 0;
    if (!palette) {
        if (check) check->clearStyleOverride();
        if (toggle) toggle->clearStyleOverride();
        if (tabs) tabs->clearStyleOverride();
        if (select) select->clearStyleOverride();
        return 1;
    }
    const auto surface = toNativeColor(palette->surface);
    const auto text = toNativeColor(palette->foreground);
    const auto secondary = toNativeColor(palette->secondary);
    const auto border = toNativeColor(palette->border);
    const auto accent = toNativeColor(palette->accent);
    const auto onAccent = toNativeColor(palette->on_accent);
    const auto hover = toNativeColor(palette->hover);
    const auto focus = FocusRingStyleOverride{accent, 2.0f, 2.0f, 6.0f, true};
    if (check) {
        CheckboxStateStyleOverride normal;
        normal.boxBackground = surface;
        normal.boxBorder = border;
        normal.labelColor = secondary;
        normal.checkColor = onAccent;
        normal.radius = 4;
        normal.focusRing = focus;
        auto selected = normal; selected.boxBackground = accent; selected.boxBorder = accent;
        CheckboxStateStyleOverride hovered; hovered.boxBorder = accent;
        auto disabled = normal; disabled.boxBackground = hover; disabled.labelColor = secondary;
        CheckboxStyleOverride style;
        style.normal = normal; style.selected = selected; style.hovered = hovered;
        // Only alter the outline on hover: selection can change without
        // reinstalling the palette and must retain its selected background.
        style.pressed = hovered;
        style.disabled = disabled;
        check->setStyleOverride(style);
    }
    if (toggle) {
        SwitchStateStyleOverride normal;
        normal.trackBackground = border;
        normal.thumbBackground = Color{255,255,255};
        normal.labelColor = secondary;
        normal.radius = 12;
        normal.focusRing = focus;
        auto selected = normal; selected.trackBackground = accent;
        auto disabled = normal; disabled.trackBackground = hover;
        SwitchStyleOverride style;
        style.normal = normal; style.selected = selected; style.disabled = disabled;
        toggle->setStyleOverride(style);
    }
    if (tabs) {
        TabsStateStyleOverride normal;
        normal.background = hover;
        normal.border = border;
        normal.itemBackground = Color{0,0,0,0};
        normal.itemForeground = secondary;
        normal.selectedItemBackground = surface;
        normal.selectedItemForeground = text;
        normal.selectedItemBorder = border;
        normal.borderWidth = 0;
        normal.itemBorderWidth = 0;
        normal.radius = 7;
        normal.itemRadius = 5;
        normal.fontSize = 12;
        normal.focusRing = focus;
        auto hovered = normal; hovered.itemBackground = surface;
        TabsStyleOverride style;
        style.normal = normal; style.hovered = hovered;
        tabs->setStyleOverride(style);
    }
    if (select) {
        SelectStateStyleOverride normal;
        normal.background = surface;
        normal.foreground = text;
        normal.border = border;
        normal.arrowColor = secondary;
        normal.popupBackground = surface;
        normal.popupBorder = border;
        normal.optionForeground = text;
        normal.optionBackground = Color{0,0,0,0};
        normal.selectedOptionBackground = hover;
        normal.selectedOptionForeground = accent;
        normal.radius = 8;
        normal.fontSize = 13;
        normal.focusRing = focus;
        auto hovered = normal; hovered.border = accent;
        auto disabled = normal; disabled.foreground = secondary;
        SelectStyleOverride style;
        style.normal = normal; style.hovered = hovered; style.disabled = disabled;
        select->setStyleOverride(style);
    }
    return 1;
}
