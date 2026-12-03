#pragma once

#include "oneui/export.h"

#if defined(_WIN32)
#ifdef __cplusplus
extern "C" {
#endif

// Window-thread only. Pass the HWND borrowed from oneui_window_native_handle.
// mode: -1 queries capability, 0 disables, 1 enables the compositor blur.
ONEUI_API int oneui_win32_set_window_backdrop(void* hwnd, int mode);

#ifdef __cplusplus
}
#endif
#endif
