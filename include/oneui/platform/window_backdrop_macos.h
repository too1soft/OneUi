#pragma once

#include "oneui/export.h"

#ifdef __cplusplus
extern "C" {
#endif

// Main thread only. Pass the NSWindow borrowed from oneui_window_native_handle.
// mode: -1 queries capability, 0 disables, 1 enables frosted blur, 2 enables soft blur.
ONEUI_API int oneui_cocoa_set_window_backdrop(void* ns_window, int mode);

// Main thread only. Aligns NSWindow and behind-window NSVisualEffectView appearance
// with the application's theme polarity so dark interfaces never inherit a light wash.
// dark: 1 forces DarkAqua, 0 forces Aqua, -1 follows the system appearance.
ONEUI_API int oneui_cocoa_set_window_appearance(void* ns_window, int dark);

#ifdef __cplusplus
}
#endif
