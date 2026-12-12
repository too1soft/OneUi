#pragma once

#include "oneui/export.h"

#if defined(_WIN32)
#ifdef __cplusplus
extern "C" {
#endif

// Window-thread only. Pass the HWND borrowed from oneui_window_native_handle.
// mode: -1 queries capability, 0 disables, 1 enables frosted blur, 2 enables soft blur.
ONEUI_API int oneui_win32_set_window_backdrop(void* hwnd, int mode);
// Window-thread only. Syncs DWMWA_USE_IMMERSIVE_DARK_MODE so Win11 system
// backdrops (Acrylic/Mica) match the application's dark/light theme.
ONEUI_API int oneui_win32_set_window_appearance(void* hwnd, int dark);

#ifdef __cplusplus
}
#endif
#endif
