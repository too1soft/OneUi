#pragma once
#include "oneui/oneui_c_api.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Copied during the call. Applies to Checkbox, Switch, Select and segmented Tabs.
 * Existing controls keep their default styles until explicitly opted in.
 * NULL restores the native default. Unsupported widgets return zero. */
typedef struct OneUiControlPalette {
    size_t struct_size;
    OneUiColor surface, foreground, secondary, border, accent, on_accent, hover;
} OneUiControlPalette;
ONEUI_API int oneui_widget_set_control_palette(OneUiWidget* widget, const OneUiControlPalette* palette);

#ifdef __cplusplus
}
#endif
