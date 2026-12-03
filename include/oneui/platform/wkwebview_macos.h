#ifndef ONEUI_PLATFORM_WKWEBVIEW_MACOS_H
#define ONEUI_PLATFORM_WKWEBVIEW_MACOS_H

#include "oneui/export.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OneUiWkWebView OneUiWkWebView;

typedef enum OneUiWkWebViewState {
    ONEUI_WKWEBVIEW_INITIALIZING = 0,
    ONEUI_WKWEBVIEW_READY = 1,
    ONEUI_WKWEBVIEW_UNAVAILABLE = 2,
    ONEUI_WKWEBVIEW_FAILED = 3
} OneUiWkWebViewState;

typedef enum OneUiWkWebViewNavigationState {
    ONEUI_WKWEBVIEW_NAVIGATION_IDLE = 0,
    ONEUI_WKWEBVIEW_NAVIGATION_LOADING = 1,
    ONEUI_WKWEBVIEW_NAVIGATION_SUCCEEDED = 2,
    ONEUI_WKWEBVIEW_NAVIGATION_FAILED = 3
} OneUiWkWebViewNavigationState;

/* Called on the main UI thread for top-level navigation, including redirects.
 * Return nonzero to allow. The UTF-8 URI is valid only during the callback.
 * Do not mutate or destroy the view from this callback. */
typedef int (*OneUiWkWebViewNavigationFilter)(const char* uri, void* user_data);

/* Main thread only. Pass the NSWindow borrowed from oneui_window_native_handle.
 * The view starts hidden and observes parent NSWindow close automatically.
 * profile_id is an optional UTF-8 identifier used to isolate persistent storage
 * on macOS 14+ (falls back to defaultDataStore on macOS 13). */
ONEUI_API OneUiWkWebView* oneui_wkwebview_create(
    void* parent_ns_window, const char* profile_id);
ONEUI_API void oneui_wkwebview_destroy(OneUiWkWebView* view);
ONEUI_API OneUiWkWebViewState oneui_wkwebview_state(const OneUiWkWebView* view);
ONEUI_API long oneui_wkwebview_error(const OneUiWkWebView* view);

/* Bounds are logical points relative to the parent window's content area
 * (top-left origin). A zero-sized view is hidden. */
ONEUI_API void oneui_wkwebview_set_bounds(
    OneUiWkWebView* view, int x, int y, int width, int height);
/* Returns the parent container's current logical point size (nonzero on success). */
ONEUI_API int oneui_wkwebview_parent_size(
    const OneUiWkWebView* view, int* width, int* height);
ONEUI_API void oneui_wkwebview_set_visible(OneUiWkWebView* view, int visible);
ONEUI_API int oneui_wkwebview_focus(OneUiWkWebView* view);
ONEUI_API void oneui_wkwebview_set_navigation_filter(
    OneUiWkWebView* view, OneUiWkWebViewNavigationFilter filter, void* user_data);
ONEUI_API int oneui_wkwebview_navigate(OneUiWkWebView* view, const char* uri);
/* Runs trusted host script in the current document and after successful
 * top-level navigation. Pass an empty string to clear the script. */
ONEUI_API int oneui_wkwebview_set_document_script(
    OneUiWkWebView* view, const char* script);
ONEUI_API OneUiWkWebViewNavigationState oneui_wkwebview_navigation_state(
    const OneUiWkWebView* view);
/* Returns the required buffer size in UTF-8 bytes, including the terminator.
 * A null buffer queries the size. Returns 0 if the document title is unavailable. */
ONEUI_API size_t oneui_wkwebview_document_title(
    const OneUiWkWebView* view, char* buffer, size_t capacity);

#ifdef __cplusplus
}
#endif

#endif
