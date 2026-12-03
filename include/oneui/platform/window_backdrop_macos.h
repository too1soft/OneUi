#pragma once

#include "oneui/export.h"

#ifdef __cplusplus
extern "C" {
#endif

// Main thread only. Pass the NSWindow borrowed from oneui_window_native_handle.
// mode: -1 queries capability, 0 disables, 1 enables the compositor blur.
ONEUI_API int oneui_cocoa_set_window_backdrop(void* ns_window, int mode);

#ifdef __cplusplus
}
#endif
