#ifndef ONEUI_WEBVIEW2_H
#define ONEUI_WEBVIEW2_H

#include <stddef.h>
#include <wchar.h>

#if defined(_WIN32)
#if defined(ONEUI_WEBVIEW2_BUILDING_DLL)
#define ONEUI_WEBVIEW2_API __declspec(dllexport)
#else
#define ONEUI_WEBVIEW2_API __declspec(dllimport)
#endif
#else
#define ONEUI_WEBVIEW2_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OneUiWebView2 OneUiWebView2;

typedef enum OneUiWebView2State {
    ONEUI_WEBVIEW2_INITIALIZING = 0,
    ONEUI_WEBVIEW2_READY = 1,
    ONEUI_WEBVIEW2_RUNTIME_UNAVAILABLE = 2,
    ONEUI_WEBVIEW2_FAILED = 3
} OneUiWebView2State;

typedef enum OneUiWebView2NavigationState {
    ONEUI_WEBVIEW2_NAVIGATION_IDLE = 0,
    ONEUI_WEBVIEW2_NAVIGATION_LOADING = 1,
    ONEUI_WEBVIEW2_NAVIGATION_SUCCEEDED = 2,
    ONEUI_WEBVIEW2_NAVIGATION_FAILED = 3
} OneUiWebView2NavigationState;

/* Called on the owning UI thread for top-level navigation, including redirects.
 * Return nonzero to allow. The URI is valid only during the callback.
 * Do not mutate or destroy the view from this callback. */
typedef int (*OneUiWebView2NavigationFilter)(const wchar_t* uri, void* user_data);

/* Use the system runtime. Call on the parent HWND's message-pumping STA thread.
 * The view starts hidden and becomes unusable if its parent HWND is destroyed.
 * Keep optional callback data alive until the filter is cleared or the view
 * is destroyed. user_data_folder is an app-owned, writable absolute path.
 * Call all functions on the same UI thread. */
ONEUI_WEBVIEW2_API OneUiWebView2* oneui_webview2_create(
    void* parent_hwnd, const wchar_t* user_data_folder);
ONEUI_WEBVIEW2_API void oneui_webview2_destroy(OneUiWebView2* view);
ONEUI_WEBVIEW2_API OneUiWebView2State oneui_webview2_state(const OneUiWebView2* view);
/* Last initialization failure (HRESULT), or 0. */
ONEUI_WEBVIEW2_API long oneui_webview2_error(const OneUiWebView2* view);

/* Bounds are physical pixels relative to the parent HWND's client area.
 * Call again after layout or DPI changes. A zero-sized view is hidden. */
ONEUI_WEBVIEW2_API void oneui_webview2_set_bounds(
    OneUiWebView2* view, int x, int y, int width, int height);
ONEUI_WEBVIEW2_API void oneui_webview2_set_visible(OneUiWebView2* view, int visible);
ONEUI_WEBVIEW2_API int oneui_webview2_focus(OneUiWebView2* view);
ONEUI_WEBVIEW2_API void oneui_webview2_set_navigation_filter(
    OneUiWebView2* view, OneUiWebView2NavigationFilter filter, void* user_data);
/* Navigation is available when state is READY. */
ONEUI_WEBVIEW2_API int oneui_webview2_navigate(OneUiWebView2* view, const wchar_t* uri);
/* Runs trusted host script in the current document and after successful
 * top-level navigation. Pass an empty string to clear the script. */
ONEUI_WEBVIEW2_API int oneui_webview2_set_document_script(
    OneUiWebView2* view, const wchar_t* script);
ONEUI_WEBVIEW2_API OneUiWebView2NavigationState oneui_webview2_navigation_state(
    const OneUiWebView2* view);
/* Returns the required buffer size in wide characters, including the terminator.
 * A null buffer queries the size. Returns 0 if the document title is unavailable. */
ONEUI_WEBVIEW2_API size_t oneui_webview2_document_title(
    const OneUiWebView2* view, wchar_t* buffer, size_t capacity);

#ifdef __cplusplus
}
#endif
#endif
