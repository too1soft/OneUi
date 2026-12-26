#pragma once

#include "oneui/export.h"

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OneUiWindow OneUiWindow;
typedef struct OneUiWidget OneUiWidget;
typedef struct OneUiFocusBookmark OneUiFocusBookmark;
typedef struct OneUiStyleSheet OneUiStyleSheet;
typedef struct OneUiTray OneUiTray;

typedef enum OneUiErrorCode {
    OneUiErrorNone = 0,
    OneUiErrorInvalidArgument = 1,
    OneUiErrorOutOfMemory = 2,
    OneUiErrorOperationFailed = 3,
    OneUiErrorUnknownException = 4
} OneUiErrorCode;

/* Per-thread diagnostic for caught native exceptions and documented validation
   failures. Successful calls do not clear it. Clear before the operation being
   diagnosed, then inspect its normal return value and this diagnostic on failure.
   The UTF-8 message is at most 1023 bytes, with invalid bytes replaced by '?'.
   Its borrowed pointer is valid on this thread until another error, clear, or
   thread exit; copy before then. Query/clear never allocate or invoke callbacks.
   Legacy failure returns may have no diagnostic; None does not imply success. */
ONEUI_API const char* oneui_last_error(void);
ONEUI_API OneUiErrorCode oneui_last_error_code(void);
ONEUI_API void oneui_clear_error(void);

/* Builtin text keys: 0=minimize, 1=maximize, 2=restore, 3=close, 4=accept, 5=cancel,
   6=show main window, 7=quit application, 8=loading; code editor find bar: 9=find placeholder,
   10=replace placeholder, 11=no results, 12=invalid pattern, 13=match count ("{0}" current,
   "{1}" total), 14=replace, 15=replace all, 16=match case, 17=regular expression, 18=whole word,
   19=previous match, 20=next match, 21=close.
   UTF-8 text is copied. NULL resets to the platform default. Returns 0 for invalid input. */
ONEUI_API int oneui_set_builtin_text_utf8(int key, const char* text);

typedef void (*OneUiVoidCallback)(void* user_data);
typedef void (*OneUiDestroyCallback)(void* user_data);
typedef void (*OneUiFrameCallback)(double now_ms, void* user_data);
typedef void (*OneUiClientSizeChangedCallback)(float width, float height, void* user_data);
typedef void (*OneUiWindowActivationChangedCallback)(int active, void* user_data);
typedef void (*OneUiTextCallback)(const wchar_t* text, void* user_data);
typedef void (*OneUiUtf8TextCallback)(const char* text, size_t length, void* user_data);
typedef void (*OneUiTreeExpansionCallback)(const char* id, size_t length, int expanded, void* user_data);
typedef void (*OneUiBoolCallback)(int checked, void* user_data);
typedef void (*OneUiIntCallback)(int value, void* user_data);
typedef void (*OneUiFloatCallback)(float value, void* user_data);
typedef void (*OneUiIntArrayCallback)(const int* values, size_t count, void* user_data);
typedef void (*OneUiIndexPointCallback)(int index, float x, float y, void* user_data);
typedef void (*OneUiReorderRequestedCallback)(int source_index, int target_index, void* user_data);
// reason: 0=Enter submission, 1=cancellation, 2=focus lost. Text is borrowed for the call.
typedef void (*OneUiTabEditCallback)(int index, const char* text, size_t length, int reason, void* user_data);
typedef void (*OneUiTreeReorderRequestedCallback)(
    const char* source_id,
    size_t source_length,
    const char* target_id,
    size_t target_length,
    void* user_data);
typedef void (*OneUiGridReorderRequestedCallback)(
    const char* source_id,
    size_t source_length,
    int target_index,
    void* user_data);
typedef void (*OneUiItemDragCallback)(
    const char* source_id,
    size_t source_length,
    int phase,
    float x,
    float y,
    void* user_data);
typedef struct OneUiPointerEvent OneUiPointerEvent;
typedef void (*OneUiPointerCallback)(const OneUiPointerEvent* event, void* user_data);
/* phase: 0 started, 1 updated, 2 dropped, 3 cancelled; window coordinates. */
typedef void (*OneUiPointerDragCallback)(int phase, float origin_x, float origin_y, const OneUiPointerEvent* event, void* user_data);
typedef void (*OneUiTimeSeriesInspectionCallback)(int index, int pinned, void* user_data);

/*
 * Cross-platform string ABI. The caller owns data and it is only read during
 * the function call. Invalid UTF-8 is converted to U+FFFD by OneUI.
 */
typedef struct OneUiUtf8String {
    const char* data;
    size_t length;
} OneUiUtf8String;

typedef void (*OneUiFileDropCallback)(
    const OneUiUtf8String* paths,
    size_t count,
    float x,
    float y,
    void* user_data);

/* Additive ABI 25 interaction/text interfaces. All calls are UI-thread-only. */
typedef struct OneUiCommandRegistration OneUiCommandRegistration;
typedef int (*OneUiCommandEnabledCallback)(void* user_data);
typedef enum OneUiCommandResult {
    OneUiCommandNotFound = 0, OneUiCommandDisabled = 1,
    OneUiCommandExecuted = 2, OneUiCommandEnabled = 3
} OneUiCommandResult;
typedef enum OneUiKeyModifier {
    OneUiKeyModifierShift = 1, OneUiKeyModifierControl = 2, OneUiKeyModifierAlt = 4,
    OneUiKeyModifierMeta = 8, OneUiKeyModifierPrimary = 16
} OneUiKeyModifier;
typedef struct OneUiKeyChordUtf8 {
    OneUiUtf8String key;
    unsigned int modifiers;
} OneUiKeyChordUtf8;
typedef struct OneUiTextOptionsUtf8 {
    unsigned int direction; /* 0 auto, 1 LTR, 2 RTL */
    unsigned int wrap;      /* 0 no wrap, 1 word wrap */
    OneUiUtf8String locale; /* empty selects und */
} OneUiTextOptionsUtf8;
typedef struct OneUiTextPositionUtf8 {
    size_t utf8_offset;
    unsigned int affinity; /* 0 upstream, 1 downstream */
} OneUiTextPositionUtf8;

/* Registration takes ownership of user_data on entry. destroy is called once,
 * including failure, or after unregister/owner destruction and any active callback.
 * A null shortcut means programmatic-only. Null enabled means always enabled.
 * Null return reports invalid/duplicate registration; no C++ exceptions escape. */
ONEUI_API OneUiCommandRegistration* oneui_widget_register_command_utf8(OneUiWidget* widget,
    OneUiUtf8String id, const OneUiKeyChordUtf8* shortcut, OneUiVoidCallback execute,
    OneUiCommandEnabledCallback enabled, void* user_data, OneUiDestroyCallback destroy);
ONEUI_API OneUiCommandRegistration* oneui_window_register_command_utf8(OneUiWindow* window,
    OneUiUtf8String id, const OneUiKeyChordUtf8* shortcut, OneUiVoidCallback execute,
    OneUiCommandEnabledCallback enabled, void* user_data, OneUiDestroyCallback destroy);
ONEUI_API void oneui_command_registration_destroy(OneUiCommandRegistration* registration);
/* Queries never execute the command. Enabled differs from Executed. */
ONEUI_API OneUiCommandResult oneui_widget_query_command_utf8(OneUiWidget* widget, OneUiUtf8String id);
ONEUI_API OneUiCommandResult oneui_widget_execute_command_utf8(OneUiWidget* widget, OneUiUtf8String id);
ONEUI_API OneUiCommandResult oneui_window_query_command_utf8(OneUiWindow* window, OneUiUtf8String id);
ONEUI_API OneUiCommandResult oneui_window_execute_command_utf8(OneUiWindow* window, OneUiUtf8String id);
/* Label/TextField/TextArea only; returns zero for invalid options or wrong type. */
ONEUI_API int oneui_widget_set_text_options_utf8(OneUiWidget* widget, const OneUiTextOptionsUtf8* options);
ONEUI_API int oneui_text_field_get_position_utf8(OneUiWidget* widget, OneUiTextPositionUtf8* position);
/* Rejects offsets inside UTF-8 sequences or graphemes; old index APIs keep their units. */
ONEUI_API int oneui_text_field_set_position_utf8(OneUiWidget* widget, OneUiTextPositionUtf8 position);

/*
 * Structured UTF-8 list data. The caller owns both string buffers and the
 * array; OneUI copies every field before oneui_list_set_items_utf8 returns.
 */
typedef struct OneUiListItemUtf8 {
    OneUiUtf8String title;
    OneUiUtf8String detail;
} OneUiListItemUtf8;

/* Structured table data. OneUI copies all strings and arrays during calls. */
typedef struct OneUiTableColumnUtf8 {
    OneUiUtf8String header;
    float width;
} OneUiTableColumnUtf8;

typedef struct OneUiTableRowUtf8 {
    const OneUiUtf8String* cells;
    size_t cell_count;
} OneUiTableRowUtf8;

/*
 * Structured tree data. `id` is a stable opaque identifier; an empty
 * parent_id denotes a root. OneUI copies every field before the call returns.
 */
typedef struct OneUiTreeItemUtf8 {
    OneUiUtf8String id;
    OneUiUtf8String parent_id;
    OneUiUtf8String title;
    OneUiUtf8String detail;
    int expanded;
} OneUiTreeItemUtf8;

typedef struct OneUiWindowOptionsUtf8 {
    OneUiUtf8String title;
    int width;
    int height;
    int visible;
    int borderless;
    int fullscreen;
    int topmost;
    int resizable;
} OneUiWindowOptionsUtf8;

typedef struct OneUiWindowOptions {
    const wchar_t* title;
    int width;
    int height;
    int visible;
    int borderless;
    int fullscreen;
    int topmost;
    int resizable;
} OneUiWindowOptions;

typedef enum OneUiFileDialogMode {
    OneUiFileDialogOpenFile = 0,
    OneUiFileDialogSaveFile = 1,
    OneUiFileDialogSelectFolder = 2
} OneUiFileDialogMode;

/* OneUI copies filter text before the native dialog is shown. */
typedef struct OneUiFileDialogFilterUtf8 {
    OneUiUtf8String name;
    OneUiUtf8String pattern;
} OneUiFileDialogFilterUtf8;

/*
 * Platform-native file dialog options. Empty strings use platform defaults.
 * `initial_directory` must name an existing file-system directory. Filter
 * patterns follow the platform convention, for example "*.txt;*.log".
 */
typedef struct OneUiFileDialogOptionsUtf8 {
    OneUiFileDialogMode mode;
    OneUiUtf8String title;
    OneUiUtf8String initial_directory;
    OneUiUtf8String default_name;
    OneUiUtf8String default_extension;
    const OneUiFileDialogFilterUtf8* filters;
    size_t filter_count;
    int confirm_overwrite;
} OneUiFileDialogOptionsUtf8;

/*
 * Restored outer-frame bounds in platform screen coordinates. This structure
 * is intended for round-trip application persistence; OneUI validates and
 * clamps the bounds to a visible work area when restoring them.
 */
typedef struct OneUiWindowPlacement {
    int x;
    int y;
    int width;
    int height;
    int maximized;
} OneUiWindowPlacement;

typedef struct OneUiInsets {
    float top;
    float right;
    float bottom;
    float left;
} OneUiInsets;

typedef struct OneUiRect {
    float x;
    float y;
    float width;
    float height;
} OneUiRect;

typedef struct OneUiColor {
    unsigned char r;
    unsigned char g;
    unsigned char b;
    unsigned char a;
} OneUiColor;

/*
 * Inline label style ranges use UTF-8 byte offsets into the text supplied to
 * oneui_label_set_rich_text_utf8. Ranges must be ordered, non-overlapping and
 * aligned to UTF-8 scalar boundaries. Zero font metrics inherit the label.
 * A transparent foreground inherits the label's paint-time color.
 */
typedef struct OneUiLabelTextSpanUtf8 {
    size_t start_utf8_offset;
    size_t end_utf8_offset;
    float font_size;
    int font_weight;
    int italic;
    int monospace;
    int underline;
    int strikethrough;
    OneUiColor foreground;
    OneUiColor background;
} OneUiLabelTextSpanUtf8;

/* Rich virtual-list rows. OneUI copies every string and color before return. */
typedef struct OneUiRichListItemUtf8 {
    OneUiUtf8String title;
    OneUiUtf8String detail;
    OneUiUtf8String badge;
    OneUiUtf8String trailing;
    OneUiColor indicator_color;
    OneUiColor trailing_color;
    int indicator_visible;
} OneUiRichListItemUtf8;

typedef struct OneUiVirtualListRichMetrics {
    float indicator_space;
    float indicator_diameter;
    float badge_height;
    float badge_radius;
    float badge_horizontal_padding;
    float title_badge_gap;
    float trailing_width;
    float trailing_gap;
} OneUiVirtualListRichMetrics;

/* Multi-series chart data. OneUI copies names, values, and colors before return. */
typedef struct OneUiTimeSeriesUtf8 {
    OneUiUtf8String name;
    OneUiColor color;
    const double* values;
    size_t value_count;
} OneUiTimeSeriesUtf8;

typedef struct OneUiTimeSeriesThreshold {
    double value;
    OneUiColor color;
} OneUiTimeSeriesThreshold;

typedef struct OneUiPointerEvent {
    float x;
    float y;
    int button;
    int click_count;
    int shift;
    int control;
    int alt;
} OneUiPointerEvent;

/*
 * Terminal cells are structured so text, colors, and styles never depend on
 * delimiter encodings. OneUI copies every cell before this call returns.
 */
typedef struct OneUiTerminalCellUtf8 {
    OneUiUtf8String text;
    OneUiColor foreground;
    OneUiColor background;
    unsigned int style;
    unsigned int hyperlink_id;
    unsigned int underline_style;
    OneUiColor underline_color;
    int underline_color_set;
} OneUiTerminalCellUtf8;

typedef enum OneUiTerminalCursorStyle {
    OneUiTerminalCursorStyleBlock = 0,
    OneUiTerminalCursorStyleBar = 1,
    OneUiTerminalCursorStyleUnderline = 2
} OneUiTerminalCursorStyle;

typedef enum OneUiTerminalAuxiliaryButtonAction {
    OneUiTerminalAuxiliaryButtonIgnore = 0,
    OneUiTerminalAuxiliaryButtonCopy = 1,
    OneUiTerminalAuxiliaryButtonPaste = 2,
    OneUiTerminalAuxiliaryButtonCallback = 3
} OneUiTerminalAuxiliaryButtonAction;

typedef struct OneUiFocusRingStyle {
    OneUiColor color;
    float width;
    float offset;
    float radius;
    int visible;
} OneUiFocusRingStyle;

typedef struct OneUiButtonStateStyle {
    OneUiColor background;
    OneUiColor foreground;
    OneUiColor border;
    float border_width;
    float radius;
    OneUiFocusRingStyle focus_ring;
} OneUiButtonStateStyle;

typedef struct OneUiButtonStyle {
    OneUiButtonStateStyle normal;
    OneUiButtonStateStyle hovered;
    OneUiButtonStateStyle pressed;
    OneUiButtonStateStyle disabled;
    OneUiButtonStateStyle focus_visible;
} OneUiButtonStyle;

typedef struct OneUiInteractiveSurfaceStateStyle {
    OneUiColor background;
    OneUiColor border;
    float border_width;
    float radius;
} OneUiInteractiveSurfaceStateStyle;

typedef struct OneUiInteractiveSurfaceStyle {
    OneUiInteractiveSurfaceStateStyle normal;
    OneUiInteractiveSurfaceStateStyle hovered;
    OneUiInteractiveSurfaceStateStyle pressed;
    OneUiInteractiveSurfaceStateStyle disabled;
    OneUiInteractiveSurfaceStateStyle focus_visible;
} OneUiInteractiveSurfaceStyle;

typedef struct OneUiTextFieldStateStyle {
    OneUiColor background;
    OneUiColor foreground;
    OneUiColor placeholder_foreground;
    OneUiColor border;
    OneUiColor selection_background;
    OneUiColor caret_color;
    float border_width;
    float radius;
    OneUiInsets padding;
    OneUiFocusRingStyle focus_ring;
} OneUiTextFieldStateStyle;

typedef struct OneUiTextFieldStyle {
    OneUiTextFieldStateStyle normal;
    OneUiTextFieldStateStyle hovered;
    OneUiTextFieldStateStyle disabled;
    OneUiTextFieldStateStyle read_only;
    OneUiTextFieldStateStyle focus_visible;
} OneUiTextFieldStyle;

typedef enum OneUiStackDirection {
    OneUiStackDirectionColumn = 0,
    OneUiStackDirectionRow = 1
} OneUiStackDirection;

typedef enum OneUiStackAlign {
    OneUiStackAlignStart = 0,
    OneUiStackAlignCenter = 1,
    OneUiStackAlignEnd = 2,
    OneUiStackAlignStretch = 3
} OneUiStackAlign;

typedef enum OneUiSplitOrientation {
    OneUiSplitOrientationHorizontal = 0,
    OneUiSplitOrientationVertical = 1
} OneUiSplitOrientation;

typedef enum OneUiButtonVariant {
    OneUiButtonVariantPrimary = 0,
    OneUiButtonVariantSecondary = 1
} OneUiButtonVariant;

typedef enum OneUiPixelFormat {
    OneUiPixelFormatBgra8888 = 0,
    OneUiPixelFormatRgba8888 = 1,
    OneUiPixelFormatNv12 = 2
} OneUiPixelFormat;

typedef enum OneUiVideoScaleMode {
    OneUiVideoScaleModeActualSize = 0,
    OneUiVideoScaleModeFit = 1,
    OneUiVideoScaleModeFill = 2,
    OneUiVideoScaleModeStretch = 3
} OneUiVideoScaleMode;

typedef struct OneUiVideoFramePatch {
    const void* pixels;
    size_t pixel_bytes;
    int x;
    int y;
    int width;
    int height;
    int stride;
} OneUiVideoFramePatch;

typedef enum OneUiRemoteCursorMode {
    OneUiRemoteCursorModeDefault = 0,
    OneUiRemoteCursorModeHidden = 1,
    OneUiRemoteCursorModeBitmap = 2
} OneUiRemoteCursorMode;

typedef enum OneUiPointerButton {
    OneUiPointerButtonNone = 0,
    OneUiPointerButtonLeft = 1,
    OneUiPointerButtonRight = 2,
    OneUiPointerButtonMiddle = 3,
    OneUiPointerButtonX1 = 4,
    OneUiPointerButtonX2 = 5
} OneUiPointerButton;

typedef struct OneUiRemotePointerEvent {
    float window_x;
    float window_y;
    float content_x;
    float content_y;
    float normalized_x;
    float normalized_y;
    float remote_x;
    float remote_y;
    OneUiPointerButton button;
    int pressed;
    int wheel_delta_x;
    int wheel_delta_y;
} OneUiRemotePointerEvent;

typedef struct OneUiRawKeyEvent {
    unsigned int virtual_key;
    unsigned int scan_code;
    int pressed;
    int repeat;
    int extended;
    int alt;
    int ctrl;
    int shift;
    int win;
} OneUiRawKeyEvent;

typedef enum OneUiTerminalPointerAction {
    OneUiTerminalPointerActionPress = 0,
    OneUiTerminalPointerActionRelease = 1,
    OneUiTerminalPointerActionMove = 2,
    OneUiTerminalPointerActionWheel = 3
} OneUiTerminalPointerAction;

typedef struct OneUiTerminalPointerEvent {
    OneUiTerminalPointerAction action;
    OneUiPointerButton button;
    float x;
    float y;
    unsigned short row;
    unsigned short column;
    int wheel_delta;
    int shift;
    int control;
    int alt;
} OneUiTerminalPointerEvent;

typedef void (*OneUiRemotePointerCallback)(const OneUiRemotePointerEvent* event, void* user_data);
typedef void (*OneUiFrameReleaseCallback)(const void* pixels, void* user_data);
typedef void (*OneUiRawKeyCallback)(const OneUiRawKeyEvent* event, void* user_data);
typedef int (*OneUiWindowRawKeyCallback)(const OneUiRawKeyEvent* event, void* user_data);
typedef void (*OneUiTerminalPointerCallback)(const OneUiTerminalPointerEvent* event, void* user_data);
typedef int (*OneUiTerminalLocalPointerCallback)(const OneUiTerminalPointerEvent* event, void* user_data);
typedef void (*OneUiTerminalHyperlinkCallback)(unsigned int hyperlink_id, void* user_data);

enum {
    OneUiTerminalCellBold = 1u << 0,
    OneUiTerminalCellDim = 1u << 1,
    OneUiTerminalCellItalic = 1u << 2,
    OneUiTerminalCellUnderline = 1u << 3,
    OneUiTerminalCellInverse = 1u << 4,
    OneUiTerminalCellWide = 1u << 5,
    OneUiTerminalCellWideContinuation = 1u << 6,
    OneUiTerminalCellBlinkSlow = 1u << 7,
    OneUiTerminalCellBlinkRapid = 1u << 8,
    OneUiTerminalCellConceal = 1u << 9,
    OneUiTerminalCellStrikethrough = 1u << 10,
    OneUiTerminalCellOverline = 1u << 11,
    OneUiTerminalCellSoftWrap = 1u << 12 /* Last cell of a row continued on the next row. */
};

#define ONEUI_UTF8_ABI_VERSION 47u

/*
 * Copies and registers a process-local font under family_alias. Call before
 * creating the first window. The font is not installed into the OS. Returns
 * one on success; zero for invalid UTF-8, invalid font data, or an empty alias.
 */
ONEUI_API int oneui_font_register_memory(
    const uint8_t* data,
    size_t size,
    OneUiUtf8String family_alias);
/* No copy. data must be immutable and remain valid until process exit.
 * Other validation and return values match oneui_font_register_memory. */
ONEUI_API int oneui_font_register_static_memory(
    const uint8_t* data,
    size_t size,
    OneUiUtf8String family_alias);

/* Synchronous snapshot; callback strings are borrowed only until it returns.
 * No UI thread/window needed. A null callback queries the family count.
 * Returns total families, or -1 on failure. Callback must not throw/unwind.
 * Worker-thread use is recommended; see oneui/fonts.h for platform semantics. */
typedef void (*OneUiFontFamilyCallback)(OneUiUtf8String family, int monospaced, void* user_data);
ONEUI_API int oneui_enumerate_system_fonts(OneUiFontFamilyCallback callback, void* user_data);
/* Same callback contract, including process-local OneUI-registered fonts. */
ONEUI_API int oneui_enumerate_available_fonts(OneUiFontFamilyCallback callback, void* user_data);

/* Widget-free unwrapped shaping, in logical pixels. Empty family uses the
 * default fallback. Same shaper as Label, including complex scripts and emoji.
 * Returns 1 on success, 0 for invalid UTF-8/options/output. Does not retain inputs. */
ONEUI_API int oneui_text_measure_width_utf8(OneUiUtf8String text, OneUiUtf8String family,
    float size, int weight, float scale, float* width);

/* Populate the layout glyph metrics cache for a single registered font family.
 * UTF-8 text supplies characters, without shaping or system fallback. Size is
 * in logical pixels. No window is needed. Call from a background thread.
 * Returns 1 if the face supplies glyphs, 0 if the hint cannot be used. */
ONEUI_API int oneui_font_warm_glyph_metrics_utf8(OneUiUtf8String text, OneUiUtf8String family,
    float size, int weight);

/* Prepare horizontal glyph masks in the shared Win32 Skia cache. Size is in
 * logical pixels, scale is the device transform, and colors are 0xAARRGGBB.
 * Use small character sets on a background thread. No window is required.
 * Returns 1 if glyphs were prepared, 0 for unsupported builds or unusable hints. */
ONEUI_API int oneui_font_warm_glyph_masks_utf8(OneUiUtf8String text, OneUiUtf8String family,
    float size, int weight, float scale, const uint32_t* colors, size_t color_count);

typedef enum OneUiWindowBackend {
    OneUiWindowBackendUnknown = 0,
    OneUiWindowBackendWin32 = 1,
    OneUiWindowBackendCocoa = 2,
    OneUiWindowBackendX11 = 3,
    OneUiWindowBackendWayland = 4
} OneUiWindowBackend;
enum OneUiWindowCapability {
    OneUiWindowCapabilityClipboard = 1u << 0,
    OneUiWindowCapabilityIme = 1u << 1,
    OneUiWindowCapabilityPlacement = 1u << 2,
    OneUiWindowCapabilityActivation = 1u << 3,
    OneUiWindowCapabilityTopmost = 1u << 4,
    OneUiWindowCapabilityTray = 1u << 5,
    OneUiWindowCapabilityNativeDialogs = 1u << 6,
    OneUiWindowCapabilityFileDrop = 1u << 7,
    OneUiWindowCapabilityMenuBar = 1u << 8,
    OneUiWindowCapabilityTrayTooltip = 1u << 9
};
ONEUI_API unsigned int oneui_window_backend(OneUiWindow* window);
ONEUI_API unsigned int oneui_window_capabilities(OneUiWindow* window);

ONEUI_API const char* oneui_version(void);
ONEUI_API unsigned int oneui_utf8_abi_version(void);
ONEUI_API OneUiWindow* oneui_window_create(const OneUiWindowOptions* options);
ONEUI_API OneUiWindow* oneui_window_create_utf8(const OneUiWindowOptionsUtf8* options);
ONEUI_API void oneui_window_destroy(OneUiWindow* window);
ONEUI_API void oneui_window_initialize(OneUiWindow* window);
/* 1 on success, 0 on invalid handle or native initialization failure. */
ONEUI_API int oneui_window_initialize_checked(OneUiWindow* window);
ONEUI_API void oneui_window_show(OneUiWindow* window);
ONEUI_API int oneui_window_center_on_active_monitor(OneUiWindow* window);
ONEUI_API void oneui_window_show_with_fade(OneUiWindow* window, unsigned int duration_ms);
ONEUI_API int oneui_window_client_area_animations_enabled(OneUiWindow* window);
/* Native Windows double-click timing; portable 500ms fallback on other backends. */
ONEUI_API unsigned int oneui_double_click_interval_ms(void);
ONEUI_API void oneui_window_activate(OneUiWindow* window);
ONEUI_API int oneui_window_run(OneUiWindow* window);
ONEUI_API void oneui_window_close(OneUiWindow* window);
ONEUI_API void oneui_window_request_close(OneUiWindow* window);
ONEUI_API void oneui_window_minimize(OneUiWindow* window);
ONEUI_API void oneui_window_toggle_maximize(OneUiWindow* window);
ONEUI_API void oneui_window_set_fullscreen(OneUiWindow* window, int fullscreen);
ONEUI_API int oneui_window_is_fullscreen(OneUiWindow* window);
ONEUI_API int oneui_window_get_placement(OneUiWindow* window, OneUiWindowPlacement* placement);
ONEUI_API int oneui_window_set_placement(OneUiWindow* window, const OneUiWindowPlacement* placement);
ONEUI_API void oneui_window_set_borderless(OneUiWindow* window, int borderless);
/*
 * Defines the logical height that returns native caption hit tests and the
 * trailing width reserved for custom window buttons. Points inside the
 * reserved button strip remain client-area hits.
 */
ONEUI_API void oneui_window_set_title_bar_drag_metrics(OneUiWindow* window, float title_bar_height, float reserved_button_width);
/*
 * Marks a client-interactive span inside the logical title bar. Non-negative
 * values reserve [leading_width, window_width - trailing_width) as HTCLIENT;
 * pass a negative value for either inset to clear the span and restore caption
 * dragging outside the window-button strip.
 */
ONEUI_API void oneui_window_set_title_bar_interactive_insets(OneUiWindow* window, float leading_width, float trailing_width);
/*
 * Receives coalesced logical client dimensions on the owning UI thread. Pass
 * NULL before releasing user_data. The callback is not emitted while minimized.
 */
ONEUI_API void oneui_window_set_on_client_size_changed(
    OneUiWindow* window,
    OneUiClientSizeChangedCallback callback,
    void* user_data);
/*
 * Receives top-level native window activation changes on the owning UI thread.
 * `active` is one when the window is active and zero after deactivation or
 * minimization. Pass NULL before releasing user_data.
 */
ONEUI_API void oneui_window_set_on_activation_changed(
    OneUiWindow* window,
    OneUiWindowActivationChangedCallback callback,
    void* user_data);
/*
 * Receives copied filesystem paths and a logical client-space drop point on
 * the owning UI thread. The path views remain valid only for the callback.
 * Pass NULL before releasing user_data.
 */
ONEUI_API void oneui_window_set_on_file_drop(
    OneUiWindow* window,
    OneUiFileDropCallback callback,
    void* user_data);
ONEUI_API void oneui_window_set_minimum_client_size(
    OneUiWindow* window,
    float width,
    float height);
ONEUI_API void oneui_window_set_corner_radius(OneUiWindow* window, float radius);
ONEUI_API void oneui_window_set_close_to_tray(OneUiWindow* window, int close_to_tray);
ONEUI_API int oneui_window_set_tray_enabled(OneUiWindow* window, int enabled);
typedef struct OneUiTrayMenuItem {
    int id;
    const wchar_t* text;
    int enabled;
    int separator;
} OneUiTrayMenuItem;
ONEUI_API int oneui_window_set_tray_menu(OneUiWindow* window, const OneUiTrayMenuItem* items, size_t count);
/* Tree is copied during the call. Maximum 1024 nodes / 8 levels. Duplicate
 * leaf IDs/shortcuts, invalid UTF-8 or conflicting radio selections fail
 * without replacing the current menu. Check states are application-controlled.
 * flags: enabled=1, separator=2, check=4, radio=8, checked=16.
 * shortcut_modifiers uses OneUiKeyModifier (Primary = Ctrl / macOS Command).
 * Tray shortcuts are labels, not system-wide hotkeys. Menu bar shortcuts are
 * active only in the owning application. Empty tray restores its default menu;
 * empty menu bar removes it. IDs 0xE001/0xE002 are reserved. */
typedef enum OneUiNativeMenuFlags {
    OneUiNativeMenuEnabled = 1u << 0,
    OneUiNativeMenuSeparator = 1u << 1,
    OneUiNativeMenuCheck = 1u << 2,
    OneUiNativeMenuRadio = 1u << 3,
    OneUiNativeMenuChecked = 1u << 4
} OneUiNativeMenuFlags;
typedef struct OneUiNativeMenuItemUtf8 {
    int id;
    const char* text;
    unsigned int flags;
    unsigned int radio_group;
    const char* shortcut_key;
    unsigned int shortcut_modifiers;
    const struct OneUiNativeMenuItemUtf8* children;
    size_t child_count;
} OneUiNativeMenuItemUtf8;
ONEUI_API int oneui_window_set_tray_menu_utf8(OneUiWindow* window, const OneUiNativeMenuItemUtf8* items, size_t count);
ONEUI_API int oneui_window_set_menu_bar_utf8(OneUiWindow* window, const OneUiNativeMenuItemUtf8* items, size_t count);
ONEUI_API void oneui_window_set_on_menu_action(OneUiWindow* window, OneUiIntCallback callback, void* user_data);
/* Straight-alpha RGBA8, copied; 1..256 pixels per dimension. Null data and zero
 * dimensions/stride restore the default. Template is a macOS rendering hint. */
ONEUI_API int oneui_window_set_tray_icon_rgba(OneUiWindow* window, const unsigned char* pixels,
    unsigned int width, unsigned int height, size_t row_stride, int template_image);
ONEUI_API int oneui_window_set_tray_tooltip(OneUiWindow* window, const wchar_t* text);
ONEUI_API void oneui_window_set_on_tray_action(OneUiWindow* window, OneUiIntCallback callback, void* user_data);
ONEUI_API int oneui_window_tray_icon_visible(OneUiWindow* window);
ONEUI_API int oneui_window_notify_tray(OneUiWindow* window, const wchar_t* title, const wchar_t* message);
// force_exit is 1 for tray Exit / system session ending, 0 for window close.
ONEUI_API void oneui_window_set_on_close_requested(OneUiWindow* window, OneUiIntCallback callback, void* user_data);
ONEUI_API void oneui_window_post(OneUiWindow* window, OneUiVoidCallback callback, void* user_data);
/*
 * Queues callback on the window UI thread. Returns 1 when accepted. When the
 * callback cannot run because the window is closed, cleanup receives user_data
 * exactly once. The callback owns user_data after a successful return.
 */
ONEUI_API int oneui_window_post_owned(
    OneUiWindow* window,
    OneUiVoidCallback callback,
    void* user_data,
    OneUiDestroyCallback cleanup);
/* On the Win32 UI thread during this window's left-button release, run after
 * widget dispatch and before the next native message. In other contexts this
 * queues ordinary work. Ownership and cancellation match oneui_window_post_owned. */
ONEUI_API int oneui_window_post_after_pointer_release_owned(
    OneUiWindow* window,
    OneUiVoidCallback callback,
    void* user_data,
    OneUiDestroyCallback cleanup);
ONEUI_API void oneui_window_request_animation_frame(OneUiWindow* window, OneUiFrameCallback callback, void* user_data);
ONEUI_API void oneui_window_set_title(OneUiWindow* window, const wchar_t* title);
ONEUI_API void oneui_window_set_title_utf8(OneUiWindow* window, OneUiUtf8String title);
ONEUI_API void* oneui_window_native_handle(OneUiWindow* window);
/*
 * Shows an owner-bound platform file dialog. Returns 1 when a path was
 * selected, 0 when canceled, -1 on failure, and -2 when `buffer_len` is too
 * small. `required_len` receives the required UTF-8 byte count including NUL.
 */
ONEUI_API int oneui_window_file_dialog_utf8(
    OneUiWindow* window,
    const OneUiFileDialogOptionsUtf8* options,
    char* buffer,
    size_t buffer_len,
    size_t* required_len);
/*
 * Shows an owner-bound multi-file or multi-folder open dialog. The selected UTF-8 paths are
 * returned as a double-NUL-terminated sequence. This entry point only accepts
 * OneUiFileDialogOpenFile or OneUiFileDialogSelectFolder; save mode fails with -1. Return codes and
 * required_len semantics match oneui_window_file_dialog_utf8.
 */
ONEUI_API int oneui_window_file_dialog_multiple_utf8(
    OneUiWindow* window,
    const OneUiFileDialogOptionsUtf8* options,
    char* buffer,
    size_t buffer_len,
    size_t* required_len);
ONEUI_API int oneui_window_confirm(OneUiWindow* window, const wchar_t* title, const wchar_t* message);
/*
 * Displays a platform-native modal text prompt owned by window. Returns 1 and
 * writes a null-terminated value to out when accepted; returns 0 on cancel or
 * failure. Set password to a non-zero value to mask the edit control.
 */
ONEUI_API int oneui_window_prompt_text(
    OneUiWindow* window,
    const wchar_t* title,
    const wchar_t* message,
    const wchar_t* initial_value,
    const wchar_t* placeholder,
    int password,
    wchar_t* out,
    int out_len);
// 打开系统“选择文件夹”对话框；选中写入 out(最多 outLen 个 wchar)并返回 1，取消返回 0。
ONEUI_API int oneui_window_pick_folder(OneUiWindow* window, const wchar_t* title, wchar_t* out, int outLen);
ONEUI_API int oneui_window_client_width(OneUiWindow* window);
ONEUI_API int oneui_window_client_height(OneUiWindow* window);
ONEUI_API int oneui_window_client_pixel_width(OneUiWindow* window);
ONEUI_API int oneui_window_client_pixel_height(OneUiWindow* window);
ONEUI_API float oneui_window_dpi_scale(OneUiWindow* window);
ONEUI_API void oneui_window_set_content_scale(OneUiWindow* window, float scale);
/*
 * Commits pending layout and serializes the mounted native widget tree. The snapshot is a
 * flat JSON document containing parent IDs, actual/preferred bounds,
 * accessibility text/state and the resolved CSS box for every mounted node.
 * Returns 1 on success, -2 when the output buffer is missing or too small,
 * and 0 for an invalid window. required_len includes the trailing NUL.
 */
ONEUI_API int oneui_window_layout_snapshot_utf8(
    OneUiWindow* window,
    char* buffer,
    size_t buffer_len,
    size_t* required_len);
ONEUI_API void oneui_window_set_content(OneUiWindow* window, OneUiWidget* widget);
/* Explicit renderer capture for opt-in QA builds. Call on the UI thread.
 * Returns 0 when ONEUI_ENABLE_TEST_FRAME_CAPTURE is disabled. No screen capture. */
ONEUI_API int oneui_window_capture_frame_png_utf8(OneUiWindow* window, const char* path_utf8);
/* Captures the composed client surface as opaque RGBA8888 pixels on the UI thread
 * without invoking OS screen capture. Returns 1 on success, -2 when buffer is
 * null or buffer_len < *required_len (populating *required_len, *out_width, and
 * *out_height), or 0 when unavailable. */
ONEUI_API int oneui_window_capture_client_rgba(
    OneUiWindow* window,
    uint8_t* buffer,
    size_t buffer_len,
    size_t* required_len,
    uint32_t* out_width,
    uint32_t* out_height);
/* Opt-in renderer QA input. UI thread only, coordinates in the root's space.
 * Dispatches to the supplied widget tree; never sends OS input. Returns 0 in
 * builds without ONEUI_ENABLE_TEST_FRAME_CAPTURE or for unhandled input. */
ONEUI_API int oneui_widget_test_click(OneUiWidget* root, float x, float y);
// Move through the captured widget tree; return whether a tooltip is hit.
ONEUI_API int oneui_widget_test_hover(OneUiWidget* root, float x, float y);
ONEUI_API int oneui_widget_test_modified_click(OneUiWidget* root, float x, float y,
    int control, int shift, int click_count);
ONEUI_API int oneui_widget_test_wheel(OneUiWidget* root, float x, float y, float delta);
ONEUI_API int oneui_widget_test_freeze_caret(OneUiWidget* root, int enabled);
ONEUI_API int oneui_widget_test_text_utf8(OneUiWidget* root, OneUiUtf8String text, int replace);
/* Writes the developer-tools frame report (slow paints, animation delays and
 * their hottest components) as JSON. Returns 0 when developer tools are not
 * compiled in or not enabled (ONEUI_DEVTOOLS=1). Call on the UI thread. */
ONEUI_API int oneui_window_export_developer_report_utf8(OneUiWindow* window, const char* path_utf8);
ONEUI_API int oneui_window_request_focus(OneUiWindow* window, OneUiWidget* widget, int focus_visible);
ONEUI_API void oneui_window_set_on_raw_key(
    OneUiWindow* window,
    OneUiWindowRawKeyCallback callback,
    void* user_data);
ONEUI_API void oneui_window_set_style_sheet(OneUiWindow* window, OneUiStyleSheet* style_sheet);
ONEUI_API void oneui_window_refresh_style_sheet(OneUiWindow* window);
ONEUI_API void oneui_window_set_default_font_family_utf8(
    OneUiWindow* window,
    OneUiUtf8String family);

ONEUI_API OneUiTray* oneui_tray_create(OneUiWindow* window, const wchar_t* tooltip);
ONEUI_API void oneui_tray_destroy(OneUiTray* tray);
ONEUI_API int oneui_tray_show(OneUiTray* tray);
ONEUI_API int oneui_tray_hide(OneUiTray* tray);
ONEUI_API void oneui_tray_set_tooltip(OneUiTray* tray, const wchar_t* tooltip);
ONEUI_API int oneui_tray_show_notification(OneUiTray* tray, const wchar_t* title, const wchar_t* message);

ONEUI_API void oneui_widget_destroy(OneUiWidget* widget);
ONEUI_API void oneui_widget_set_on_size_changed(OneUiWidget* widget, OneUiClientSizeChangedCallback callback, void* user_data);
ONEUI_API void oneui_widget_set_preferred_size(OneUiWidget* widget, float width, float height);
/* Returns the widget's committed logical layout rectangle. */
ONEUI_API OneUiRect oneui_widget_frame(const OneUiWidget* widget);
ONEUI_API void oneui_widget_set_disabled(OneUiWidget* widget, int disabled);
ONEUI_API void oneui_widget_set_tab_stop(OneUiWidget* widget, int tab_stop);
ONEUI_API void oneui_widget_set_visible(OneUiWidget* widget, int visible);
ONEUI_API int oneui_widget_focused(const OneUiWidget* widget);
/* Weak focus checkpoint for reparenting. Does not keep content alive, activate
   an OS window or restore focus to a hidden/disabled/unmounted descendant. */
ONEUI_API OneUiFocusBookmark* oneui_widget_capture_focus(const OneUiWidget* root);
ONEUI_API int oneui_focus_bookmark_restore(const OneUiFocusBookmark* bookmark, OneUiWidget* root);
ONEUI_API void oneui_focus_bookmark_destroy(OneUiFocusBookmark* bookmark);
ONEUI_API void oneui_widget_set_tooltip(OneUiWidget* widget, const wchar_t* tooltip);
ONEUI_API void oneui_widget_set_accessible_name(OneUiWidget* widget, const wchar_t* name);
ONEUI_API void oneui_widget_set_accessible_description(OneUiWidget* widget, const wchar_t* description);
ONEUI_API void oneui_widget_set_accessible_selected(OneUiWidget* widget, int selected);
ONEUI_API void oneui_widget_set_classes(OneUiWidget* widget, const char* classes);
ONEUI_API void oneui_widget_set_style_node(OneUiWidget* widget, const char* tag, const char* classes);
ONEUI_API void oneui_widget_apply_style_sheet(OneUiWidget* widget, OneUiStyleSheet* style_sheet);

ONEUI_API OneUiStyleSheet* oneui_style_sheet_create(void);
ONEUI_API void oneui_style_sheet_destroy(OneUiStyleSheet* style_sheet);
// Retain the transient sheet in the application; NULL clears the palette boundary.
ONEUI_API void oneui_style_sheet_set_transient_style_sheet(OneUiStyleSheet* style_sheet, OneUiStyleSheet* transient);
ONEUI_API void oneui_style_sheet_set_custom_property(OneUiStyleSheet* style_sheet, const char* name, const char* value);
ONEUI_API int oneui_style_sheet_add_css(OneUiStyleSheet* style_sheet, const char* css, char* error_buffer, int error_buffer_len);
/* Atomically replace rules while preserving the shared sheet identity. */
ONEUI_API int oneui_style_sheet_replace_css(OneUiStyleSheet* style_sheet, const char* css, char* error_buffer, int error_buffer_len);
ONEUI_API int oneui_style_sheet_load_file(OneUiStyleSheet* style_sheet, const wchar_t* path, char* error_buffer, int error_buffer_len);

ONEUI_API int oneui_clipboard_set_text(const wchar_t* text);
ONEUI_API int oneui_clipboard_get_text(wchar_t* buffer, int buffer_len);
/* Returns required buffer bytes including the trailing NUL; returns 0 on error. */
ONEUI_API int oneui_clipboard_set_text_utf8(OneUiUtf8String text);
ONEUI_API size_t oneui_clipboard_get_text_utf8(char* buffer, size_t buffer_len);

ONEUI_API OneUiWidget* oneui_stack_create(OneUiStackDirection direction);
ONEUI_API void oneui_stack_add(OneUiWidget* stack, OneUiWidget* child);
ONEUI_API void oneui_stack_set_direction(OneUiWidget* stack, int direction);
ONEUI_API void oneui_stack_set_gap(OneUiWidget* stack, float gap);
ONEUI_API void oneui_stack_set_padding(OneUiWidget* stack, OneUiInsets insets);
ONEUI_API void oneui_stack_set_align(OneUiWidget* stack, OneUiStackAlign align);
/* justify: 0=start, 1=center, 2=end, 3=space-between. Returns 0 for invalid input. */
// engine: 0 legacy, 1 Yoga (requires ONEUI_ENABLE_YOGA). Invalid/unavailable returns 0.
ONEUI_API int oneui_stack_set_engine(OneUiWidget* stack, int engine);
ONEUI_API int oneui_stack_set_wrap(OneUiWidget* stack, int enabled);
// Nonnegative limits, +infinity means unconstrained. Results are logical pixels.
ONEUI_API int oneui_widget_measure(OneUiWidget* widget, float max_width, float max_height, float* width, float* height);
ONEUI_API int oneui_stack_set_justify(OneUiWidget* stack, int justify);
/* basis_mode: 0=preferred, 1=explicit basis, 2=natural content. max may be +infinity. */
ONEUI_API int oneui_stack_set_flex(OneUiWidget* stack, OneUiWidget* child,
    float grow, float shrink, int basis_mode, float basis, float min, float max);
ONEUI_API void oneui_stack_clear_flex(OneUiWidget* stack, OneUiWidget* child);
ONEUI_API int oneui_widget_natural_size(OneUiWidget* widget, float* width, float* height);
ONEUI_API float oneui_stack_content_width(OneUiWidget* stack);
ONEUI_API float oneui_stack_content_height(OneUiWidget* stack);

/* Resizable two-pane layout with minimum pane constraints. */
ONEUI_API OneUiWidget* oneui_split_view_create(OneUiSplitOrientation orientation);
ONEUI_API void oneui_split_view_set_first(OneUiWidget* split_view, OneUiWidget* child);
ONEUI_API void oneui_split_view_set_second(OneUiWidget* split_view, OneUiWidget* child);
ONEUI_API void oneui_split_view_set_orientation(
    OneUiWidget* split_view,
    OneUiSplitOrientation orientation);
ONEUI_API void oneui_split_view_set_ratio(OneUiWidget* split_view, float ratio);
ONEUI_API float oneui_split_view_ratio(OneUiWidget* split_view);
ONEUI_API void oneui_split_view_set_gap(OneUiWidget* split_view, float gap);
ONEUI_API void oneui_split_view_set_divider_hit_extent(OneUiWidget* split_view, float extent);
ONEUI_API void oneui_split_view_set_divider_colors(OneUiWidget* split_view, OneUiColor normal, OneUiColor active);
ONEUI_API void oneui_split_view_set_padding(OneUiWidget* split_view, OneUiInsets insets);
ONEUI_API void oneui_split_view_set_resizable(OneUiWidget* split_view, int resizable);
ONEUI_API void oneui_split_view_set_minimum_pane_extent(
    OneUiWidget* split_view,
    float first,
    float second);
ONEUI_API void oneui_split_view_set_on_ratio_changed(
    OneUiWidget* split_view,
    OneUiFloatCallback callback,
    void* user_data);
ONEUI_API void oneui_split_view_set_on_ratio_committed(
    OneUiWidget* split_view,
    OneUiFloatCallback callback,
    void* user_data);

ONEUI_API OneUiWidget* oneui_top_bar_create(void);
ONEUI_API void oneui_top_bar_set_leading(OneUiWidget* top_bar, OneUiWidget* child);
ONEUI_API void oneui_top_bar_add_action(OneUiWidget* top_bar, OneUiWidget* child);
ONEUI_API void oneui_top_bar_clear_actions(OneUiWidget* top_bar);
ONEUI_API void oneui_top_bar_set_gap(OneUiWidget* top_bar, float gap);
ONEUI_API void oneui_top_bar_set_padding(OneUiWidget* top_bar, OneUiInsets insets);
ONEUI_API void oneui_top_bar_set_leading_width(OneUiWidget* top_bar, float width);

ONEUI_API OneUiWidget* oneui_app_shell_create(void);
ONEUI_API void oneui_app_shell_set_sidebar(OneUiWidget* shell, OneUiWidget* child);
ONEUI_API void oneui_app_shell_set_header(OneUiWidget* shell, OneUiWidget* child);
ONEUI_API void oneui_app_shell_set_content(OneUiWidget* shell, OneUiWidget* child);
ONEUI_API void oneui_app_shell_set_footer(OneUiWidget* shell, OneUiWidget* child);
ONEUI_API void oneui_app_shell_set_sidebar_width(OneUiWidget* shell, float width);
ONEUI_API void oneui_app_shell_set_header_height(OneUiWidget* shell, float height);
ONEUI_API void oneui_app_shell_set_footer_height(OneUiWidget* shell, float height);
ONEUI_API void oneui_app_shell_set_footer_span_sidebar(OneUiWidget* shell, int span);
ONEUI_API void oneui_app_shell_set_gap(OneUiWidget* shell, float gap);
ONEUI_API void oneui_app_shell_set_padding(OneUiWidget* shell, OneUiInsets insets);
ONEUI_API void oneui_app_shell_set_sidebar_visible(OneUiWidget* shell, int visible);

ONEUI_API OneUiWidget* oneui_product_shell_create(void);
ONEUI_API void oneui_product_shell_set_sidebar(OneUiWidget* shell, OneUiWidget* child);
ONEUI_API void oneui_product_shell_set_topbar(OneUiWidget* shell, OneUiWidget* child);
ONEUI_API void oneui_product_shell_set_content(OneUiWidget* shell, OneUiWidget* child);
ONEUI_API void oneui_product_shell_set_status(OneUiWidget* shell, OneUiWidget* child);
ONEUI_API void oneui_product_shell_set_sidebar_width(OneUiWidget* shell, float width);
ONEUI_API void oneui_product_shell_set_topbar_height(OneUiWidget* shell, float height);
ONEUI_API void oneui_product_shell_set_status_height(OneUiWidget* shell, float height);
ONEUI_API void oneui_product_shell_set_gap(OneUiWidget* shell, float gap);
ONEUI_API void oneui_product_shell_set_padding(OneUiWidget* shell, OneUiInsets insets);
ONEUI_API void oneui_product_shell_set_sidebar_visible(OneUiWidget* shell, int visible);

ONEUI_API OneUiWidget* oneui_overlay_host_create(void);
ONEUI_API void oneui_overlay_host_set_content(OneUiWidget* host, OneUiWidget* child);
ONEUI_API void oneui_overlay_host_add_overlay(OneUiWidget* host, OneUiWidget* child, int layer);
ONEUI_API void oneui_overlay_host_add_anchored_overlay(
    OneUiWidget* host,
    OneUiWidget* child,
    int layer,
    float width,
    float height,
    OneUiInsets margin,
    int horizontal_alignment,
    int vertical_alignment);
/* Modal overlays trap focus and block pointer events outside their bounds. */
ONEUI_API void oneui_overlay_host_add_modal_anchored_overlay(
    OneUiWidget* host,
    OneUiWidget* child,
    int layer,
    float width,
    float height,
    OneUiInsets margin,
    int horizontal_alignment,
    int vertical_alignment);
ONEUI_API int oneui_overlay_host_update_anchored_overlay(
    OneUiWidget* host,
    OneUiWidget* child,
    float width,
    float height,
    OneUiInsets margin,
    int horizontal_alignment,
    int vertical_alignment);
ONEUI_API int oneui_overlay_host_remove_overlay(OneUiWidget* host, OneUiWidget* child);

ONEUI_API OneUiWidget* oneui_popup_create(void);
ONEUI_API void oneui_popup_set_anchor(OneUiWidget* popup, OneUiWidget* anchor);
ONEUI_API void oneui_popup_set_content(OneUiWidget* popup, OneUiWidget* content);
ONEUI_API void oneui_popup_set_open(OneUiWidget* popup, int open);
ONEUI_API void oneui_popup_set_on_closed(OneUiWidget* popup, OneUiVoidCallback callback, void* user_data);
ONEUI_API int oneui_popup_is_open(OneUiWidget* popup);
ONEUI_API void oneui_popup_set_anchor_rect(
    OneUiWidget* popup,
    float x,
    float y,
    float width,
    float height);
ONEUI_API void oneui_popup_clear_anchor_rect(OneUiWidget* popup);
/* placement: 0 bottom-start, 1 bottom-end, 2 top-start, 3 top-end, 4 left-start, 5 right-start */
ONEUI_API void oneui_popup_set_preferred_placement(OneUiWidget* popup, int placement);
/* mode: 0 modeless, 1 light-dismiss, 2 modal */
ONEUI_API void oneui_popup_set_interaction_mode(OneUiWidget* popup, int mode);

ONEUI_API OneUiWidget* oneui_log_view_create(void);
ONEUI_API void oneui_log_view_append_line(OneUiWidget* view, const wchar_t* text, unsigned char r, unsigned char g, unsigned char b, unsigned char a);
ONEUI_API void oneui_log_view_clear(OneUiWidget* view);
ONEUI_API float oneui_log_view_content_height(OneUiWidget* view);
ONEUI_API void oneui_log_view_set_font_size(OneUiWidget* view, float size);
ONEUI_API void oneui_log_view_set_line_height(OneUiWidget* view, float height);

ONEUI_API OneUiWidget* oneui_scroll_view_create(void);
ONEUI_API void oneui_scroll_view_set_content(OneUiWidget* view, OneUiWidget* child);
ONEUI_API void oneui_scroll_view_set_content_height(OneUiWidget* view, float height);
ONEUI_API void oneui_scroll_view_set_content_width(OneUiWidget* view, float width);
ONEUI_API void oneui_scroll_view_set_wheel_step(OneUiWidget* view, float step);
ONEUI_API void oneui_scroll_view_set_chrome_visible(OneUiWidget* view, int visible);
ONEUI_API void oneui_scroll_view_set_scrollbar_style(OneUiWidget* view, unsigned char r, unsigned char g, unsigned char b, unsigned char a, float thickness);
ONEUI_API void oneui_scroll_view_set_scrollbar_inset(OneUiWidget* view, float inset);
ONEUI_API void oneui_scroll_view_set_scroll_offset(OneUiWidget* view, float offset);
ONEUI_API float oneui_scroll_view_scroll_offset(OneUiWidget* view);
ONEUI_API float oneui_scroll_view_max_scroll_offset(OneUiWidget* view);
ONEUI_API void oneui_scroll_view_scroll_to_bottom(OneUiWidget* view);

ONEUI_API OneUiWidget* oneui_panel_create(void);
ONEUI_API void oneui_panel_set_content(OneUiWidget* panel, OneUiWidget* child);
ONEUI_API void oneui_panel_set_background(OneUiWidget* panel, unsigned char r, unsigned char g, unsigned char b, unsigned char a);
ONEUI_API void oneui_panel_set_border(OneUiWidget* panel, unsigned char r, unsigned char g, unsigned char b, unsigned char a, float width);
ONEUI_API void oneui_panel_set_radius(OneUiWidget* panel, float radius);
ONEUI_API void oneui_panel_set_padding(OneUiWidget* panel, OneUiInsets insets);
ONEUI_API void oneui_panel_set_shadow(
    OneUiWidget* panel,
    unsigned char r,
    unsigned char g,
    unsigned char b,
    unsigned char a,
    float offset_x,
    float offset_y,
    float blur_radius,
    float spread_radius);

ONEUI_API OneUiWidget* oneui_label_create(const wchar_t* text);
ONEUI_API void oneui_label_set_text(OneUiWidget* label, const wchar_t* text);
ONEUI_API OneUiWidget* oneui_label_create_utf8(OneUiUtf8String text);
ONEUI_API void oneui_label_set_text_utf8(OneUiWidget* label, OneUiUtf8String text);
/* Atomically replaces label text and copied inline styles; returns one on success. */
ONEUI_API int oneui_label_set_rich_text_utf8(
    OneUiWidget* label,
    OneUiUtf8String text,
    const OneUiLabelTextSpanUtf8* spans,
    size_t span_count);
ONEUI_API void oneui_label_set_color(OneUiWidget* label, unsigned char r, unsigned char g, unsigned char b, unsigned char a);
ONEUI_API void oneui_label_set_status_indicator(OneUiWidget* label, float diameter, float gap);
ONEUI_API void oneui_label_set_font_size(OneUiWidget* label, float font_size);
ONEUI_API float oneui_label_natural_text_width(OneUiWidget* label);
ONEUI_API void oneui_button_set_trailing_icon(OneUiWidget* button, int symbol);
ONEUI_API void oneui_text_field_set_focused_placeholder(OneUiWidget* field, int visible);
ONEUI_API void oneui_label_set_font_weight(OneUiWidget* label, int font_weight);
/* align: 0 = left, 1 = center, 2 = right */
ONEUI_API void oneui_label_set_align(OneUiWidget* label, int align);
ONEUI_API void oneui_label_set_text_wrapping(OneUiWidget* label, int enabled);
ONEUI_API void oneui_label_set_selectable(OneUiWidget* label, int enabled);
ONEUI_API void oneui_label_set_max_lines(OneUiWidget* label, int max_lines);
ONEUI_API void oneui_label_set_line_height(OneUiWidget* label, float line_height);

/* Standard determinate progress indicator. Values are clamped to [0, 1]. */
/* Input-only slider phases: Begin=0, Update=1, Commit=2, Cancel=3.
 * Setters never dispatch these phases. Callbacks execute on the UI thread. */
typedef void (*OneUiSliderInteractionCallback)(int phase, double value, void* user_data);
ONEUI_API OneUiWidget* oneui_slider_create(void);
/* Shared interactive puzzle presentation. Verification remains in the host. */
ONEUI_API OneUiWidget* oneui_puzzle_slider_create(int dark);
ONEUI_API int oneui_puzzle_slider_set_challenge_utf8(OneUiWidget* slider,
    OneUiUtf8String background_png, OneUiUtf8String piece_png,
    int width, int height, int piece_size, int y, float display_width);
ONEUI_API void oneui_puzzle_slider_set_on_released(OneUiWidget* slider, OneUiIntCallback callback, void* user_data);
ONEUI_API void oneui_slider_set_range(OneUiWidget* slider, double minimum, double maximum);
ONEUI_API void oneui_slider_set_step(OneUiWidget* slider, double step);
ONEUI_API void oneui_slider_set_value(OneUiWidget* slider, double value);
ONEUI_API double oneui_slider_value(OneUiWidget* slider);
ONEUI_API int oneui_slider_is_dragging(OneUiWidget* slider);
ONEUI_API void oneui_slider_cancel_interaction(OneUiWidget* slider);
ONEUI_API void oneui_slider_set_on_interaction(OneUiWidget* slider, OneUiSliderInteractionCallback callback, void* user_data);

typedef struct OneUiProgressSegmentUtf8 {
    double fraction;
    OneUiColor color;
    OneUiUtf8String label;
} OneUiProgressSegmentUtf8;
typedef struct OneUiTableRichCellUtf8 {
    OneUiUtf8String text, detail, badge;
    int alignment, icon;
    float font_size;
    int font_weight;
    OneUiColor foreground;
    OneUiColor badge_foreground, badge_background;
    unsigned int badge_color_flags; /* bit 0: foreground, bit 1: background (including transparent) */
} OneUiTableRichCellUtf8;
typedef struct OneUiTableRichRowUtf8 {
    const OneUiTableRichCellUtf8* cells;
    size_t count;
} OneUiTableRichRowUtf8;

ONEUI_API int oneui_progress_bar_set_segments_utf8(OneUiWidget* bar, const OneUiProgressSegmentUtf8* segments, size_t count);
ONEUI_API void oneui_table_set_rich_rows_utf8(OneUiWidget* table, const OneUiTableRichRowUtf8* rows, size_t count);
ONEUI_API int oneui_table_update_rich_row_utf8(OneUiWidget* table, size_t index, const OneUiTableRichRowUtf8* row);
ONEUI_API void oneui_table_set_column_presentation(OneUiWidget* table, int column, int alignment, int action);
/* kind: 0 = text (default), 1 = percent. Unknown values are ignored. */
ONEUI_API void oneui_table_set_column_kind(OneUiWidget* table, int column, int kind);
ONEUI_API void oneui_table_set_column_dividers_visible(OneUiWidget* table, int visible);
ONEUI_API void oneui_table_set_selection_column_visible(OneUiWidget* table, int visible);
ONEUI_API void oneui_table_set_selection_column_width(OneUiWidget* table, float width);
ONEUI_API void oneui_table_set_header_sort(OneUiWidget* table, int column, int descending);
ONEUI_API void oneui_table_set_header_height(OneUiWidget* table, float height);
ONEUI_API void oneui_table_set_on_cell_action(OneUiWidget* table, OneUiReorderRequestedCallback callback, void* user_data);

ONEUI_API OneUiWidget* oneui_progress_bar_create(void);
ONEUI_API void oneui_progress_bar_set_value(OneUiWidget* progress_bar, double value);
ONEUI_API double oneui_progress_bar_value(OneUiWidget* progress_bar);
ONEUI_API void oneui_progress_bar_set_smooth(OneUiWidget* progress_bar, int enabled, double duration_ms);
ONEUI_API void oneui_progress_bar_set_indeterminate(OneUiWidget* progress_bar, int indeterminate);
ONEUI_API int oneui_progress_bar_is_indeterminate(OneUiWidget* progress_bar);
ONEUI_API void oneui_progress_bar_set_animations_enabled(OneUiWidget* progress_bar, int enabled);
ONEUI_API void oneui_progress_bar_set_colors(
    OneUiWidget* progress_bar,
    uint8_t track_r, uint8_t track_g, uint8_t track_b, uint8_t track_a,
    uint8_t fill_r, uint8_t fill_g, uint8_t fill_b, uint8_t fill_a,
    float radius);

/* Compact time-series visualization. Values are clamped to [0, 1]. */
ONEUI_API OneUiWidget* oneui_sparkline_create(void);
ONEUI_API void oneui_sparkline_set_values(OneUiWidget* sparkline, const double* values, size_t count);

/* Operational multi-series chart. Values use caller-defined display units. */
ONEUI_API OneUiWidget* oneui_time_series_chart_create(void);
ONEUI_API void oneui_time_series_chart_set_series(
    OneUiWidget* chart,
    const OneUiTimeSeriesUtf8* series,
    size_t count);
ONEUI_API void oneui_time_series_chart_set_range(OneUiWidget* chart, double minimum, double maximum);
ONEUI_API void oneui_time_series_chart_set_grid_lines(OneUiWidget* chart, int count);
ONEUI_API void oneui_time_series_chart_set_visual_style(
    OneUiWidget* chart,
    int smooth_curves,
    int area_fill,
    int dashed_grid,
    int axes_visible,
    float line_width,
    unsigned char fill_alpha);
ONEUI_API void oneui_time_series_chart_set_plot_insets(OneUiWidget* chart, OneUiInsets insets);
ONEUI_API void oneui_time_series_chart_set_grid_style(OneUiWidget* chart, int vertical_lines, float line_width);
ONEUI_API void oneui_time_series_chart_set_axis_labels_utf8(OneUiWidget* chart, const OneUiUtf8String* labels, size_t count);
ONEUI_API int oneui_time_series_chart_set_sample_positions(OneUiWidget* chart, const double* positions, size_t count);
ONEUI_API void oneui_time_series_chart_set_latest_point_visible(OneUiWidget* chart, int visible);
ONEUI_API void oneui_time_series_chart_set_latest_point_size(OneUiWidget* chart, float width, float height);
ONEUI_API void oneui_time_series_chart_set_thresholds(
    OneUiWidget* chart,
    const OneUiTimeSeriesThreshold* thresholds,
    size_t count);
ONEUI_API void oneui_time_series_chart_set_inspection(OneUiWidget* chart, int index, int pinned);
ONEUI_API int oneui_time_series_chart_inspection_index(const OneUiWidget* chart);
ONEUI_API int oneui_time_series_chart_inspection_pinned(const OneUiWidget* chart);
ONEUI_API void oneui_time_series_chart_set_on_inspection_changed(
    OneUiWidget* chart,
    OneUiTimeSeriesInspectionCallback callback,
    void* user_data);

ONEUI_API OneUiWidget* oneui_icon_create(int symbol);
ONEUI_API void oneui_icon_set_symbol(OneUiWidget* icon, int symbol);
ONEUI_API void oneui_icon_set_color(OneUiWidget* icon, unsigned char r, unsigned char g, unsigned char b, unsigned char a);
ONEUI_API void oneui_icon_set_accent(OneUiWidget* icon, unsigned char r, unsigned char g, unsigned char b, unsigned char a);
ONEUI_API void oneui_icon_set_stroke_width(OneUiWidget* icon, float width);

/* ImageView copies the RGBA buffer before returning. content_mode: 0=contain, 1=cover, 2=stretch, 3=actual size. */
ONEUI_API OneUiWidget* oneui_image_view_create(void);
ONEUI_API int oneui_image_view_set_rgba(
    OneUiWidget* image,
    const unsigned char* pixels,
    size_t length,
    int width,
    int height,
    int stride);
ONEUI_API void oneui_image_view_clear(OneUiWidget* image);
ONEUI_API void oneui_image_view_set_content_mode(OneUiWidget* image, int content_mode);
/* alignment: 0=start, 1=center, 2=end. */
ONEUI_API void oneui_image_view_set_content_alignment(
    OneUiWidget* image,
    int horizontal_alignment,
    int vertical_alignment);
ONEUI_API void oneui_image_view_set_corner_radius(OneUiWidget* image, float radius);
ONEUI_API void oneui_image_view_set_background(
    OneUiWidget* image,
    unsigned char r,
    unsigned char g,
    unsigned char b,
    unsigned char a);

ONEUI_API OneUiWidget* oneui_icon_button_create(int symbol);
ONEUI_API void oneui_icon_button_set_symbol(OneUiWidget* icon_button, int symbol);
ONEUI_API void oneui_icon_button_set_on_click(OneUiWidget* icon_button, OneUiVoidCallback callback, void* user_data);

ONEUI_API OneUiWidget* oneui_switch_create(const wchar_t* text);
ONEUI_API void oneui_switch_set_text(OneUiWidget* switch_widget, const wchar_t* text);
ONEUI_API void oneui_switch_set_checked(OneUiWidget* switch_widget, int checked);
ONEUI_API int oneui_switch_checked(OneUiWidget* switch_widget);
ONEUI_API void oneui_switch_set_on_changed(OneUiWidget* switch_widget, OneUiBoolCallback callback, void* user_data);

ONEUI_API OneUiWidget* oneui_checkbox_create(const wchar_t* text);
ONEUI_API void oneui_checkbox_set_text(OneUiWidget* checkbox, const wchar_t* text);
ONEUI_API void oneui_checkbox_set_checked(OneUiWidget* checkbox, int checked);
ONEUI_API int oneui_checkbox_checked(OneUiWidget* checkbox);
ONEUI_API void oneui_checkbox_set_on_changed(OneUiWidget* checkbox, OneUiBoolCallback callback, void* user_data);

ONEUI_API OneUiWidget* oneui_title_bar_create(const wchar_t* title);
ONEUI_API void oneui_title_bar_set_title(OneUiWidget* title_bar, const wchar_t* title);
ONEUI_API void oneui_title_bar_set_icon_symbol(OneUiWidget* title_bar, int symbol);
ONEUI_API void oneui_title_bar_set_maximized(OneUiWidget* title_bar, int maximized);
ONEUI_API void oneui_title_bar_set_variant(OneUiWidget* title_bar, const char* variant);
/* Explicit presentation types are defined in title_bar_presentation_c.h. */
typedef struct OneUiTitleBarPresentation OneUiTitleBarPresentation;
ONEUI_API int oneui_title_bar_set_presentation(OneUiWidget* title_bar, const OneUiTitleBarPresentation* presentation);
ONEUI_API void oneui_title_bar_set_leading(OneUiWidget* title_bar, OneUiWidget* leading);
ONEUI_API void oneui_title_bar_set_accessory(OneUiWidget* title_bar, OneUiWidget* accessory);
ONEUI_API void oneui_title_bar_set_on_minimize(OneUiWidget* title_bar, OneUiVoidCallback callback, void* user_data);
ONEUI_API void oneui_title_bar_set_on_maximize(OneUiWidget* title_bar, OneUiVoidCallback callback, void* user_data);
ONEUI_API void oneui_title_bar_set_on_close(OneUiWidget* title_bar, OneUiVoidCallback callback, void* user_data);

ONEUI_API OneUiWidget* oneui_nav_item_create(const wchar_t* text, int symbol, int selected);
ONEUI_API void oneui_nav_item_set_text(OneUiWidget* nav_item, const wchar_t* text);
ONEUI_API void oneui_nav_item_set_symbol(OneUiWidget* nav_item, int symbol);
ONEUI_API void oneui_nav_item_set_selected(OneUiWidget* nav_item, int selected);
ONEUI_API void oneui_nav_item_set_on_click(OneUiWidget* nav_item, OneUiVoidCallback callback, void* user_data);

ONEUI_API OneUiWidget* oneui_badge_create(const wchar_t* text, int variant);
ONEUI_API void oneui_badge_set_text(OneUiWidget* badge, const wchar_t* text);
ONEUI_API void oneui_badge_set_variant(OneUiWidget* badge, int variant);

ONEUI_API OneUiWidget* oneui_icon_badge_create(int symbol);
ONEUI_API void oneui_icon_badge_set_symbol(OneUiWidget* icon_badge, int symbol);
ONEUI_API void oneui_icon_badge_set_accent(OneUiWidget* icon_badge, unsigned char r, unsigned char g, unsigned char b, unsigned char a);
ONEUI_API void oneui_icon_badge_set_stroke_width(OneUiWidget* icon_badge, float width);

ONEUI_API OneUiWidget* oneui_menu_create(void);
ONEUI_API void oneui_menu_add_header(OneUiWidget* menu, const wchar_t* title, const wchar_t* subtitle);
/* icon_symbol: IconSymbol ordinal, negative = no icon; returns item index */
ONEUI_API int oneui_menu_add_item(OneUiWidget* menu, const wchar_t* text, int icon_symbol, int danger);
ONEUI_API void oneui_menu_add_separator(OneUiWidget* menu);
ONEUI_API void oneui_menu_clear_items(OneUiWidget* menu);
ONEUI_API void oneui_menu_set_item_disabled(OneUiWidget* menu, int index, int disabled);
ONEUI_API float oneui_menu_preferred_height(OneUiWidget* menu);
ONEUI_API void oneui_menu_set_on_activated(OneUiWidget* menu, OneUiIntCallback callback, void* user_data);

ONEUI_API OneUiWidget* oneui_dialog_create(const wchar_t* title, const wchar_t* subtitle);
ONEUI_API void oneui_dialog_set_title(OneUiWidget* dialog, const wchar_t* title);
ONEUI_API void oneui_dialog_set_subtitle(OneUiWidget* dialog, const wchar_t* subtitle);
/* symbol: IconSymbol ordinal; negative clears the header icon */
ONEUI_API void oneui_dialog_set_icon(OneUiWidget* dialog, int symbol);
ONEUI_API void oneui_dialog_set_close_visible(OneUiWidget* dialog, int visible);
ONEUI_API void oneui_dialog_set_on_close(OneUiWidget* dialog, OneUiVoidCallback callback, void* user_data);
ONEUI_API void oneui_dialog_set_content(OneUiWidget* dialog, OneUiWidget* child);
ONEUI_API void oneui_dialog_set_actions(OneUiWidget* dialog, OneUiWidget* child);

ONEUI_API OneUiWidget* oneui_segmented_control_create(void);
ONEUI_API void oneui_segmented_control_set_items(OneUiWidget* segmented_control, const wchar_t* items);
ONEUI_API void oneui_segmented_control_set_selected_index(OneUiWidget* segmented_control, int index);
ONEUI_API int oneui_segmented_control_selected_index(OneUiWidget* segmented_control);
ONEUI_API void oneui_segmented_control_set_on_changed(OneUiWidget* segmented_control, OneUiIntCallback callback, void* user_data);

/* Standard tab strip for switching between peer workspace views. */
ONEUI_API OneUiWidget* oneui_tabs_create(void);
ONEUI_API void oneui_tabs_set_items_utf8(
    OneUiWidget* tabs,
    const OneUiUtf8String* items,
    size_t count);
/* symbols contains IconSymbol ordinals; negative values leave an item without an icon. */
ONEUI_API void oneui_tabs_set_item_icons(
    OneUiWidget* tabs,
    const int* symbols,
    size_t count);
ONEUI_API void oneui_tabs_set_document_mode(OneUiWidget* tabs, int enabled);
ONEUI_API int oneui_tabs_overflow_item_count(OneUiWidget* tabs);
ONEUI_API void oneui_tabs_set_on_overflow_changed(OneUiWidget* tabs, OneUiIntCallback callback, void* user_data);
// A missing or zero-alpha entry suppresses the corresponding status indicator.
ONEUI_API void oneui_tabs_set_item_status_colors(OneUiWidget* tabs, const OneUiColor* colors, size_t count);
ONEUI_API void oneui_tabs_set_selected_index(OneUiWidget* tabs, int index);
ONEUI_API int oneui_tabs_selected_index(OneUiWidget* tabs);
ONEUI_API void oneui_tabs_set_compact(OneUiWidget* tabs, int compact);
ONEUI_API void oneui_tabs_set_item_width_range(
    OneUiWidget* tabs,
    float minimum,
    float maximum);
ONEUI_API void oneui_tabs_set_closable(OneUiWidget* tabs, int closable);
ONEUI_API void oneui_tabs_set_reorder_enabled(OneUiWidget* tabs, int enabled);
ONEUI_API int oneui_tabs_reorder_enabled(OneUiWidget* tabs);
ONEUI_API int oneui_tabs_begin_edit(OneUiWidget* tabs, int index);
ONEUI_API void oneui_tabs_cancel_edit(OneUiWidget* tabs);
ONEUI_API int oneui_tabs_editing_index(OneUiWidget* tabs);
ONEUI_API void oneui_tabs_set_on_edit_finished(OneUiWidget* tabs, OneUiTabEditCallback callback, void* user_data);
ONEUI_API void oneui_tabs_set_on_changed(
    OneUiWidget* tabs,
    OneUiIntCallback callback,
    void* user_data);
ONEUI_API void oneui_tabs_set_on_close_requested(
    OneUiWidget* tabs,
    OneUiIntCallback callback,
    void* user_data);
ONEUI_API void oneui_tabs_set_on_context_menu_requested(
    OneUiWidget* tabs,
    OneUiIndexPointCallback callback,
    void* user_data);
/* Called once a reorder gesture leaves the tab strip. Coordinates are client-local. */
ONEUI_API void oneui_tabs_set_on_detach_requested(OneUiWidget*, OneUiIndexPointCallback, void*);
/* phase: 0 started, 1 moved, 2 dropped, 3 cancelled. */
typedef void (*OneUiTabDragOutCallback)(int index, int phase, float x, float y, void* user_data);
ONEUI_API void oneui_tabs_set_on_drag_out(OneUiWidget*, OneUiTabDragOutCallback, void*);
ONEUI_API void oneui_tabs_set_on_reorder_requested(
    OneUiWidget* tabs,
    OneUiReorderRequestedCallback callback,
    void* user_data);

/* Standard compact option selector with keyboard navigation and light dismiss. */
ONEUI_API OneUiWidget* oneui_select_create(void);
ONEUI_API void oneui_select_set_items_utf8(
    OneUiWidget* select,
    const OneUiUtf8String* items,
    size_t count);
ONEUI_API void oneui_select_set_selected_index(OneUiWidget* select, int index);
ONEUI_API int oneui_select_selected_index(OneUiWidget* select);
ONEUI_API void oneui_select_set_on_changed(
    OneUiWidget* select,
    OneUiIntCallback callback,
    void* user_data);

ONEUI_API OneUiWidget* oneui_list_create(void);
ONEUI_API void oneui_list_set_items(OneUiWidget* list, const wchar_t* items);
ONEUI_API void oneui_list_set_items_utf8(OneUiWidget* list, const OneUiListItemUtf8* items, size_t count);
ONEUI_API void oneui_list_set_selection_required(OneUiWidget* list, int required);
ONEUI_API void oneui_list_set_selected_index(OneUiWidget* list, int index);
ONEUI_API int oneui_list_selected_index(OneUiWidget* list);
ONEUI_API void oneui_list_set_on_changed(OneUiWidget* list, OneUiIntCallback callback, void* user_data);

/*
 * Fixed-height viewport-virtualized list. Use this for large result sets;
 * OneUI only paints rows intersecting the current viewport.
 */
ONEUI_API OneUiWidget* oneui_virtual_list_create(void);
ONEUI_API void oneui_virtual_list_set_items_utf8(OneUiWidget* list, const OneUiListItemUtf8* items, size_t count);
ONEUI_API void oneui_virtual_list_set_rich_items_utf8(
    OneUiWidget* list,
    const OneUiRichListItemUtf8* items,
    size_t count);
ONEUI_API int oneui_virtual_list_update_item_utf8(OneUiWidget* list, size_t index, const OneUiListItemUtf8* item);
ONEUI_API int oneui_virtual_list_update_rich_item_utf8(
    OneUiWidget* list,
    size_t index,
    const OneUiRichListItemUtf8* item);
ONEUI_API void oneui_virtual_list_set_selected_index(OneUiWidget* list, int index);
ONEUI_API int oneui_virtual_list_selected_index(OneUiWidget* list);
/* mode: 0 = single, 1 = multiple */
ONEUI_API void oneui_virtual_list_set_selection_mode(OneUiWidget* list, int mode);
ONEUI_API void oneui_virtual_list_set_selected_indices(
    OneUiWidget* list,
    const int* indices,
    size_t count);
/* Returns the required number of indices and copies up to buffer_len values. */
ONEUI_API size_t oneui_virtual_list_selected_indices(
    OneUiWidget* list,
    int* buffer,
    size_t buffer_len);
ONEUI_API void oneui_virtual_list_set_row_height(OneUiWidget* list, float height);
ONEUI_API void oneui_virtual_list_set_activate_on_single_click(OneUiWidget* list, int enabled);
ONEUI_API void oneui_virtual_list_set_rich_metrics(
    OneUiWidget* list,
    float indicator_space,
    float indicator_diameter,
    float badge_height,
    float badge_radius,
    float badge_horizontal_padding,
    float title_badge_gap,
    float trailing_width,
    float trailing_gap);
ONEUI_API int oneui_virtual_list_rich_metrics(
    OneUiWidget* list,
    OneUiVirtualListRichMetrics* out_metrics);
ONEUI_API void oneui_virtual_list_set_scroll_offset(OneUiWidget* list, float offset);
ONEUI_API float oneui_virtual_list_scroll_offset(OneUiWidget* list);
ONEUI_API float oneui_virtual_list_max_scroll_offset(OneUiWidget* list);
ONEUI_API void oneui_virtual_list_set_on_changed(OneUiWidget* list, OneUiIntCallback callback, void* user_data);
ONEUI_API void oneui_virtual_list_set_on_selection_changed(
    OneUiWidget* list,
    OneUiIntArrayCallback callback,
    void* user_data);
ONEUI_API void oneui_virtual_list_set_on_activated(
    OneUiWidget* list,
    OneUiIntCallback callback,
    void* user_data);
ONEUI_API void oneui_virtual_list_set_on_edit_requested(
    OneUiWidget* list,
    OneUiIntCallback callback,
    void* user_data);
ONEUI_API void oneui_virtual_list_set_on_delete_requested(
    OneUiWidget* list,
    OneUiIntArrayCallback callback,
    void* user_data);
ONEUI_API void oneui_virtual_list_set_on_context_menu_requested(
    OneUiWidget* list,
    OneUiIndexPointCallback callback,
    void* user_data);
ONEUI_API void oneui_virtual_list_set_reorder_enabled(OneUiWidget* list, int enabled);
ONEUI_API int oneui_virtual_list_reorder_enabled(OneUiWidget* list);
ONEUI_API void oneui_virtual_list_set_on_reorder_requested(
    OneUiWidget* list,
    OneUiReorderRequestedCallback callback,
    void* user_data);
ONEUI_API int oneui_virtual_list_set_item_drag_ids_utf8(
    OneUiWidget* list,
    const OneUiUtf8String* ids,
    size_t count);
ONEUI_API void oneui_virtual_list_set_item_drag_enabled(OneUiWidget* list, int enabled);
ONEUI_API int oneui_virtual_list_item_drag_enabled(OneUiWidget* list);
ONEUI_API void oneui_virtual_list_set_on_item_drag_utf8(
    OneUiWidget* list,
    OneUiItemDragCallback callback,
    void* user_data);

ONEUI_API OneUiWidget* oneui_tree_view_create(void);
ONEUI_API void oneui_tree_view_set_items_utf8(OneUiWidget* tree_view, const OneUiTreeItemUtf8* items, size_t count);
ONEUI_API void oneui_tree_view_set_selected_id_utf8(OneUiWidget* tree_view, OneUiUtf8String id);
ONEUI_API float oneui_tree_view_content_height(OneUiWidget* tree_view);
/* Returns required bytes including the trailing NUL; returns 0 for an invalid view. */
ONEUI_API size_t oneui_tree_view_selected_id_utf8(OneUiWidget* tree_view, char* buffer, size_t buffer_len);
ONEUI_API void oneui_tree_view_set_on_selection_changed_utf8(
    OneUiWidget* tree_view,
    OneUiUtf8TextCallback callback,
    void* user_data);
ONEUI_API void oneui_tree_view_set_on_expansion_changed_utf8(
    OneUiWidget* tree_view,
    OneUiTreeExpansionCallback callback,
    void* user_data);
ONEUI_API void oneui_tree_view_set_reorder_enabled(OneUiWidget* tree_view, int enabled);
ONEUI_API int oneui_tree_view_reorder_enabled(OneUiWidget* tree_view);
ONEUI_API void oneui_tree_view_set_on_reorder_requested_utf8(
    OneUiWidget* tree_view,
    OneUiTreeReorderRequestedCallback callback,
    void* user_data);
ONEUI_API void oneui_tree_view_update_external_drop_target(
    OneUiWidget* tree_view,
    float x,
    float y);
ONEUI_API void oneui_tree_view_clear_external_drop_target(OneUiWidget* tree_view);
/* Returns required bytes including the trailing NUL; returns 0 for an invalid view. */
ONEUI_API size_t oneui_tree_view_external_drop_target_id_utf8(
    OneUiWidget* tree_view,
    char* buffer,
    size_t buffer_len);

ONEUI_API OneUiWidget* oneui_table_create(void);
ONEUI_API void oneui_table_set_columns(OneUiWidget* table, const wchar_t* columns);
ONEUI_API void oneui_table_set_rows(OneUiWidget* table, const wchar_t* rows);
ONEUI_API void oneui_table_set_columns_utf8(
    OneUiWidget* table,
    const OneUiTableColumnUtf8* columns,
    size_t count);
ONEUI_API void oneui_table_set_rows_utf8(
    OneUiWidget* table,
    const OneUiTableRowUtf8* rows,
    size_t count);
ONEUI_API int oneui_table_update_row_utf8(
    OneUiWidget* table,
    size_t index,
    const OneUiTableRowUtf8* row);
ONEUI_API void oneui_table_set_selection_mode(OneUiWidget* table, int mode);
ONEUI_API void oneui_table_set_selected_index(OneUiWidget* table, int index);
ONEUI_API int oneui_table_selected_index(OneUiWidget* table);
ONEUI_API void oneui_table_set_selected_indices(
    OneUiWidget* table,
    const int* indices,
    size_t count);
ONEUI_API size_t oneui_table_selected_indices(
    OneUiWidget* table,
    int* buffer,
    size_t buffer_len);
ONEUI_API void oneui_table_set_row_height(OneUiWidget* table, float height);
ONEUI_API void oneui_table_set_scroll_offset(OneUiWidget* table, float offset);
ONEUI_API float oneui_table_scroll_offset(OneUiWidget* table);
ONEUI_API float oneui_table_max_scroll_offset(OneUiWidget* table);
ONEUI_API void oneui_table_set_on_changed(
    OneUiWidget* table,
    OneUiIntCallback callback,
    void* user_data);
ONEUI_API void oneui_table_set_on_selection_changed(
    OneUiWidget* table,
    OneUiIntArrayCallback callback,
    void* user_data);
ONEUI_API void oneui_table_set_on_activated(
    OneUiWidget* table,
    OneUiIntCallback callback,
    void* user_data);
ONEUI_API void oneui_table_set_on_edit_requested(
    OneUiWidget* table,
    OneUiIntCallback callback,
    void* user_data);
ONEUI_API void oneui_table_set_on_delete_requested(
    OneUiWidget* table,
    OneUiIntArrayCallback callback,
    void* user_data);
ONEUI_API void oneui_table_set_on_context_menu_requested(
    OneUiWidget* table,
    OneUiIndexPointCallback callback,
    void* user_data);
ONEUI_API void oneui_table_set_reorder_enabled(OneUiWidget* table, int enabled);
ONEUI_API int oneui_table_reorder_enabled(OneUiWidget* table);
ONEUI_API void oneui_table_set_on_reorder_requested(
    OneUiWidget* table,
    OneUiReorderRequestedCallback callback,
    void* user_data);
ONEUI_API int oneui_table_set_item_drag_ids_utf8(
    OneUiWidget* table,
    const OneUiUtf8String* ids,
    size_t count);
ONEUI_API void oneui_table_set_item_drag_enabled(OneUiWidget* table, int enabled);
ONEUI_API int oneui_table_item_drag_enabled(OneUiWidget* table);
ONEUI_API void oneui_table_set_on_item_drag_utf8(
    OneUiWidget* table,
    OneUiItemDragCallback callback,
    void* user_data);

ONEUI_API OneUiWidget* oneui_card_create(void);
ONEUI_API void oneui_card_set_content(OneUiWidget* card, OneUiWidget* child);

ONEUI_API OneUiWidget* oneui_reorderable_grid_create(void);
ONEUI_API void oneui_reorderable_grid_clear_items(OneUiWidget* grid);
ONEUI_API void oneui_reorderable_grid_add_item_utf8(
    OneUiWidget* grid,
    OneUiUtf8String id,
    OneUiWidget* child);
ONEUI_API int oneui_reorderable_grid_move_item_utf8(
    OneUiWidget* grid,
    OneUiUtf8String source_id,
    int target_index);
ONEUI_API void oneui_reorderable_grid_set_column_count(OneUiWidget* grid, int columns);
ONEUI_API void oneui_reorderable_grid_set_gaps(
    OneUiWidget* grid,
    float column_gap,
    float row_gap);
ONEUI_API void oneui_reorderable_grid_set_item_height(OneUiWidget* grid, float height);
ONEUI_API float oneui_reorderable_grid_content_height(OneUiWidget* grid);
ONEUI_API void oneui_reorderable_grid_set_reorder_enabled(OneUiWidget* grid, int enabled);
ONEUI_API int oneui_reorderable_grid_reorder_enabled(OneUiWidget* grid);
ONEUI_API void oneui_reorderable_grid_set_on_reorder_requested_utf8(
    OneUiWidget* grid,
    OneUiGridReorderRequestedCallback callback,
    void* user_data);
ONEUI_API void oneui_reorderable_grid_set_item_drag_enabled(OneUiWidget* grid, int enabled);
ONEUI_API int oneui_reorderable_grid_item_drag_enabled(OneUiWidget* grid);
ONEUI_API void oneui_reorderable_grid_set_on_item_drag_utf8(
    OneUiWidget* grid,
    OneUiItemDragCallback callback,
    void* user_data);

ONEUI_API OneUiWidget* oneui_interactive_surface_create(void);
ONEUI_API void oneui_interactive_surface_set_content(OneUiWidget* surface, OneUiWidget* child);
ONEUI_API void oneui_interactive_surface_set_padding(OneUiWidget* surface, OneUiInsets padding);
ONEUI_API void oneui_interactive_surface_set_style(OneUiWidget* surface, const OneUiInteractiveSurfaceStyle* style);
ONEUI_API void oneui_interactive_surface_set_on_click(OneUiWidget* surface, OneUiVoidCallback callback, void* user_data);
ONEUI_API void oneui_interactive_surface_set_on_pointer_activated(
    OneUiWidget* surface,
    OneUiPointerCallback callback,
    void* user_data);
ONEUI_API void oneui_interactive_surface_set_on_pointer_moved(
    OneUiWidget* surface,
    OneUiPointerCallback callback,
    void* user_data);
ONEUI_API void oneui_interactive_surface_set_on_drag(OneUiWidget* surface, OneUiPointerDragCallback callback, float threshold, void* user_data);
/* CursorKind ordinal; 5 grab, 6 horizontal resize, 7 vertical resize. */
ONEUI_API void oneui_interactive_surface_set_pointer_cursor(OneUiWidget* surface, int cursor);
ONEUI_API void oneui_interactive_surface_set_on_hover_changed(
    OneUiWidget* surface,
    OneUiBoolCallback callback,
    void* user_data);
ONEUI_API void oneui_interactive_surface_set_on_focus_changed(
    OneUiWidget* surface,
    OneUiBoolCallback callback,
    void* user_data);
ONEUI_API void oneui_interactive_surface_set_on_context_menu_requested(
    OneUiWidget* surface,
    OneUiPointerCallback callback,
    void* user_data);

ONEUI_API OneUiWidget* oneui_realtime_frame_view_create(void);
ONEUI_API void oneui_realtime_frame_view_set_scale_mode(OneUiWidget* frame_view, OneUiVideoScaleMode scale_mode);
ONEUI_API void oneui_realtime_frame_view_set_source_rect(
    OneUiWidget* frame_view,
    float x,
    float y,
    float width,
    float height);
ONEUI_API void oneui_realtime_frame_view_set_content_alignment(
    OneUiWidget* frame_view,
    int horizontal_alignment,
    int vertical_alignment);
ONEUI_API void oneui_realtime_frame_view_set_background(OneUiWidget* frame_view, unsigned char r, unsigned char g, unsigned char b, unsigned char a);
ONEUI_API void oneui_realtime_frame_view_submit_frame(
    OneUiWidget* frame_view,
    const void* pixels,
    int width,
    int height,
    int stride,
    OneUiPixelFormat pixel_format,
    unsigned long long frame_id,
    unsigned long long timestamp_us);
// Submits an immutable caller-owned frame without copying it. OneUI invokes
// `release_callback` exactly once when the frame is rejected, replaced,
// cleared, or the view is destroyed. The callback may run during this call.
// Returns 1 when accepted, otherwise 0. A null release callback is rejected.
ONEUI_API int oneui_realtime_frame_view_submit_frame_owned(
    OneUiWidget* frame_view,
    const void* pixels,
    size_t pixel_bytes,
    int width,
    int height,
    int stride,
    OneUiPixelFormat pixel_format,
    unsigned long long frame_id,
    unsigned long long timestamp_us,
    OneUiFrameReleaseCallback release_callback,
    void* user_data);
// Applies up to 64 copied dirty rectangles to the current compatible frame.
// Returns 1 on success. Invalid or out-of-bounds batches are rejected without
// modifying the current frame.
ONEUI_API int oneui_realtime_frame_view_submit_damage(
    OneUiWidget* frame_view,
    int frame_width,
    int frame_height,
    OneUiPixelFormat pixel_format,
    const OneUiVideoFramePatch* patches,
    size_t patch_count,
    unsigned long long frame_id,
    unsigned long long timestamp_us);

ONEUI_API OneUiWidget* oneui_remote_input_region_create(void);
ONEUI_API void oneui_remote_input_region_set_remote_size(OneUiWidget* region, float width, float height);
ONEUI_API void oneui_remote_input_region_set_scale_mode(OneUiWidget* region, OneUiVideoScaleMode scale_mode);
ONEUI_API void oneui_remote_input_region_set_source_rect(
    OneUiWidget* region,
    float x,
    float y,
    float width,
    float height);
ONEUI_API void oneui_remote_input_region_set_cursor_mode(OneUiWidget* region, OneUiRemoteCursorMode cursor_mode);
ONEUI_API void oneui_remote_input_region_set_cursor_position(OneUiWidget* region, float remote_x, float remote_y);
ONEUI_API int oneui_remote_input_region_set_cursor_bitmap_rgba(
    OneUiWidget* region,
    const void* pixels,
    size_t pixel_bytes,
    int width,
    int height,
    int stride,
    int hotspot_x,
    int hotspot_y);
ONEUI_API void oneui_remote_input_region_set_on_pointer(
    OneUiWidget* region,
    OneUiRemotePointerCallback callback,
    void* user_data);
ONEUI_API void oneui_remote_input_region_set_on_raw_key(
    OneUiWidget* region,
    OneUiRawKeyCallback callback,
    void* user_data);
ONEUI_API void oneui_remote_input_region_set_on_text_input_utf8(
    OneUiWidget* region,
    OneUiUtf8TextCallback callback,
    void* user_data);
ONEUI_API void oneui_remote_input_region_release_all_inputs(OneUiWidget* region);

typedef void (*OneUiTerminalViewportCallback)(unsigned short rows, unsigned short columns, void* user_data);

ONEUI_API OneUiWidget* oneui_terminal_view_create(void);
ONEUI_API void oneui_terminal_view_set_font_size(OneUiWidget* view, float size);
ONEUI_API void oneui_terminal_view_set_font_family_utf8(
    OneUiWidget* view,
    OneUiUtf8String family);
ONEUI_API void oneui_terminal_view_set_line_height(OneUiWidget* view, float multiplier);
ONEUI_API void oneui_terminal_view_set_letter_spacing(OneUiWidget* view, float pixels);
ONEUI_API void oneui_terminal_view_set_line_numbers_visible(OneUiWidget* view, int visible);
ONEUI_API void oneui_terminal_view_set_scrollback(OneUiWidget* view, unsigned long long history_rows, unsigned long long offset);
ONEUI_API void oneui_terminal_view_set_first_visible_line_number(
    OneUiWidget* view,
    unsigned long long line_number);
ONEUI_API void oneui_terminal_view_set_row_line_numbers(
    OneUiWidget* view,
    const unsigned long long* numbers,
    size_t count);
ONEUI_API void oneui_terminal_view_set_cursor_style(
    OneUiWidget* view,
    OneUiTerminalCursorStyle style);
ONEUI_API void oneui_terminal_view_set_cursor_blinking(OneUiWidget* view, int enabled);
/* Visual bell: a short fading tint over the terminal. */
ONEUI_API void oneui_terminal_view_flash_bell(OneUiWidget* view);
ONEUI_API void oneui_terminal_view_set_copy_on_select(OneUiWidget* view, int enabled);
ONEUI_API void oneui_terminal_view_set_right_button_action(
    OneUiWidget* view,
    OneUiTerminalAuxiliaryButtonAction action);
ONEUI_API void oneui_terminal_view_set_middle_button_action(
    OneUiWidget* view,
    OneUiTerminalAuxiliaryButtonAction action);
ONEUI_API void oneui_terminal_view_set_palette(
    OneUiWidget* view,
    OneUiColor background,
    OneUiColor foreground,
    OneUiColor cursor);
ONEUI_API void oneui_terminal_view_set_grid_utf8(
    OneUiWidget* view,
    unsigned short rows,
    unsigned short columns,
    const OneUiTerminalCellUtf8* cells,
    size_t cell_count);
ONEUI_API void oneui_terminal_view_update_cells_utf8(
    OneUiWidget* view,
    size_t first_cell,
    const OneUiTerminalCellUtf8* cells,
    size_t cell_count);
ONEUI_API void oneui_terminal_view_set_cursor(
    OneUiWidget* view,
    unsigned short row,
    unsigned short column,
    int visible);
/* Returns the terminal's IME/text-input caret rectangle in window coordinates. */
ONEUI_API int oneui_terminal_view_text_input_caret_rect(
    OneUiWidget* view,
    OneUiRect* out_rect);
ONEUI_API void oneui_terminal_view_select_all(OneUiWidget* view);
ONEUI_API int oneui_terminal_view_copy_selection(OneUiWidget* view);
ONEUI_API int oneui_terminal_view_paste_clipboard(OneUiWidget* view);
ONEUI_API int oneui_terminal_view_paste_utf8(OneUiWidget* view, OneUiUtf8String text);
ONEUI_API void oneui_terminal_view_set_selection(
    OneUiWidget* view,
    unsigned short start_row,
    unsigned short start_column,
    unsigned short end_row,
    unsigned short end_column);
ONEUI_API void oneui_terminal_view_clear_selection(OneUiWidget* view);
ONEUI_API int oneui_terminal_view_has_selection(OneUiWidget* view);
ONEUI_API size_t oneui_terminal_view_get_selected_text_utf8(
    OneUiWidget* view,
    char* buffer,
    size_t buffer_len);
ONEUI_API void oneui_terminal_view_set_on_text_input_utf8(
    OneUiWidget* view,
    OneUiUtf8TextCallback callback,
    void* user_data);
ONEUI_API void oneui_terminal_view_set_on_paste_utf8(
    OneUiWidget* view,
    OneUiUtf8TextCallback callback,
    void* user_data);
ONEUI_API void oneui_terminal_view_set_on_raw_key(
    OneUiWidget* view,
    OneUiRawKeyCallback callback,
    void* user_data);
ONEUI_API void oneui_terminal_view_set_scroll_rows_per_wheel(OneUiWidget* view, float rows);
ONEUI_API void oneui_terminal_view_set_on_scroll(
    OneUiWidget* view,
    OneUiIntCallback callback,
    void* user_data);
ONEUI_API void oneui_terminal_view_set_mouse_reporting(OneUiWidget* view, int enabled);
ONEUI_API void oneui_terminal_view_set_on_pointer(
    OneUiWidget* view,
    OneUiTerminalPointerCallback callback,
    void* user_data);
// Return nonzero to consume local left-button input before native selection.
// A hover outside the terminal has row/column UINT16_MAX.
ONEUI_API void oneui_terminal_view_set_on_local_pointer(
    OneUiWidget* view, OneUiTerminalLocalPointerCallback callback, void* user_data);
ONEUI_API void oneui_terminal_view_set_on_hyperlink(
    OneUiWidget* view,
    OneUiTerminalHyperlinkCallback callback,
    void* user_data);
ONEUI_API void oneui_terminal_view_set_on_cursor_changed(OneUiWidget* view, OneUiVoidCallback callback, void* user_data);
ONEUI_API void oneui_terminal_view_set_on_viewport_changed(
    OneUiWidget* view,
    OneUiTerminalViewportCallback callback,
    void* user_data);
ONEUI_API void oneui_terminal_view_set_on_focus_changed(
    OneUiWidget* view,
    OneUiBoolCallback callback,
    void* user_data);

ONEUI_API OneUiWidget* oneui_tile_create(const wchar_t* title, const wchar_t* subtitle);
ONEUI_API void oneui_tile_set_title(OneUiWidget* tile, const wchar_t* title);
ONEUI_API void oneui_tile_set_subtitle(OneUiWidget* tile, const wchar_t* subtitle);
ONEUI_API void oneui_tile_set_leading_symbol(OneUiWidget* tile, int symbol);
ONEUI_API void oneui_tile_clear_leading_symbol(OneUiWidget* tile);
ONEUI_API void oneui_tile_set_trailing_symbol(OneUiWidget* tile, int symbol);
ONEUI_API void oneui_tile_clear_trailing_symbol(OneUiWidget* tile);
ONEUI_API void oneui_tile_set_on_click(OneUiWidget* tile, OneUiVoidCallback callback, void* user_data);

ONEUI_API OneUiWidget* oneui_status_strip_create(const wchar_t* title, const wchar_t* message);
ONEUI_API void oneui_status_strip_set_title(OneUiWidget* status_strip, const wchar_t* title);
ONEUI_API void oneui_status_strip_set_message(OneUiWidget* status_strip, const wchar_t* message);
ONEUI_API void oneui_status_strip_set_icon(OneUiWidget* status_strip, int symbol);
ONEUI_API void oneui_status_strip_set_primary_action(OneUiWidget* status_strip, const wchar_t* text);
/* presentation: 0 = button, 1 = link */
ONEUI_API void oneui_status_strip_set_primary_action_presentation(OneUiWidget* status_strip, int presentation);
/* symbol < 0 clears the trailing icon. */
ONEUI_API void oneui_status_strip_set_primary_action_trailing_icon(OneUiWidget* status_strip, int symbol);
ONEUI_API void oneui_status_strip_set_secondary_action(OneUiWidget* status_strip, const wchar_t* text);
ONEUI_API void oneui_status_strip_set_on_primary_action(OneUiWidget* status_strip, OneUiVoidCallback callback, void* user_data);
ONEUI_API void oneui_status_strip_set_on_secondary_action(OneUiWidget* status_strip, OneUiVoidCallback callback, void* user_data);

ONEUI_API OneUiWidget* oneui_state_view_create(const wchar_t* title, const wchar_t* message);
ONEUI_API void oneui_state_view_set_title(OneUiWidget* state_view, const wchar_t* title);
ONEUI_API void oneui_state_view_set_message(OneUiWidget* state_view, const wchar_t* message);
ONEUI_API void oneui_state_view_set_icon(OneUiWidget* state_view, int symbol);
ONEUI_API void oneui_state_view_set_action(OneUiWidget* state_view, const wchar_t* text);
ONEUI_API void oneui_state_view_set_on_action(OneUiWidget* state_view, OneUiVoidCallback callback, void* user_data);

ONEUI_API OneUiWidget* oneui_toast_create(const wchar_t* title, const wchar_t* message);
ONEUI_API void oneui_toast_set_title(OneUiWidget* toast, const wchar_t* title);
ONEUI_API void oneui_toast_set_message(OneUiWidget* toast, const wchar_t* message);
ONEUI_API void oneui_toast_set_primary_action(OneUiWidget* toast, const wchar_t* text);
ONEUI_API void oneui_toast_set_secondary_action(OneUiWidget* toast, const wchar_t* text);
ONEUI_API void oneui_toast_set_icon_symbol(OneUiWidget* toast, int symbol);
ONEUI_API void oneui_toast_clear_icon_symbol(OneUiWidget* toast);
ONEUI_API void oneui_toast_set_close_visible(OneUiWidget* toast, int visible);
ONEUI_API void oneui_toast_set_on_primary_action(OneUiWidget* toast, OneUiVoidCallback callback, void* user_data);
ONEUI_API void oneui_toast_set_on_secondary_action(OneUiWidget* toast, OneUiVoidCallback callback, void* user_data);
ONEUI_API void oneui_toast_set_on_close(OneUiWidget* toast, OneUiVoidCallback callback, void* user_data);

ONEUI_API OneUiWidget* oneui_radio_group_create(void);
ONEUI_API void oneui_radio_group_set_items(OneUiWidget* radio_group, const wchar_t* items);
ONEUI_API void oneui_radio_group_set_selected_index(OneUiWidget* radio_group, int index);
ONEUI_API int oneui_radio_group_selected_index(OneUiWidget* radio_group);
ONEUI_API void oneui_radio_group_set_orientation(OneUiWidget* radio_group, int orientation);
ONEUI_API void oneui_radio_group_set_on_changed(OneUiWidget* radio_group, OneUiIntCallback callback, void* user_data);

ONEUI_API OneUiWidget* oneui_text_field_create(const wchar_t* placeholder);
ONEUI_API void oneui_text_field_set_text(OneUiWidget* text_field, const wchar_t* text);
ONEUI_API OneUiWidget* oneui_text_field_create_utf8(OneUiUtf8String placeholder);
ONEUI_API void oneui_text_field_set_text_utf8(OneUiWidget* text_field, OneUiUtf8String text);
ONEUI_API int oneui_text_field_undo(OneUiWidget* text_field);
ONEUI_API int oneui_text_field_redo(OneUiWidget* text_field);
ONEUI_API void oneui_text_field_set_read_only(OneUiWidget* text_field, int read_only);
ONEUI_API void oneui_text_field_set_password_mode(OneUiWidget* text_field, int enabled);
ONEUI_API void oneui_text_field_set_password_mask(OneUiWidget* text_field, unsigned int codepoint);
ONEUI_API void oneui_text_field_set_multiline(OneUiWidget* text_field, int multiline);
ONEUI_API void oneui_text_field_set_submit_on_enter(OneUiWidget* text_field, int submit_on_enter);
ONEUI_API void oneui_text_field_set_line_height(OneUiWidget* text_field, float line_height);
ONEUI_API void oneui_text_field_set_font_size(OneUiWidget* text_field, float font_size);
ONEUI_API OneUiWidget* oneui_text_area_create_utf8(OneUiUtf8String placeholder);
ONEUI_API void oneui_text_area_set_vertical_scroll_offset(OneUiWidget* text_area, float offset);
ONEUI_API float oneui_text_area_vertical_scroll_offset(OneUiWidget* text_area);
ONEUI_API float oneui_text_area_max_vertical_scroll_offset(OneUiWidget* text_area);
ONEUI_API void oneui_text_area_scroll_to_top(OneUiWidget* text_area);
ONEUI_API void oneui_text_field_set_prefix_icon(OneUiWidget* text_field, int symbol);
ONEUI_API void oneui_text_field_clear_prefix_icon(OneUiWidget* text_field);
ONEUI_API void oneui_text_field_set_suffix_icon(OneUiWidget* text_field, int symbol);
ONEUI_API void oneui_text_field_clear_suffix_icon(OneUiWidget* text_field);
ONEUI_API void oneui_text_field_set_on_changed(OneUiWidget* text_field, OneUiTextCallback callback, void* user_data);
ONEUI_API void oneui_text_field_set_on_changed_utf8(OneUiWidget* text_field, OneUiUtf8TextCallback callback, void* user_data);
ONEUI_API void oneui_text_field_set_on_submitted(OneUiWidget* text_field, OneUiTextCallback callback, void* user_data);
ONEUI_API void oneui_text_field_set_on_submitted_utf8(OneUiWidget* text_field, OneUiUtf8TextCallback callback, void* user_data);
ONEUI_API void oneui_text_field_set_style(OneUiWidget* text_field, const OneUiTextFieldStyle* style);
ONEUI_API void oneui_text_field_clear_style(OneUiWidget* text_field);

ONEUI_API OneUiWidget* oneui_search_box_create(const wchar_t* placeholder);
ONEUI_API OneUiWidget* oneui_search_box_create_utf8(OneUiUtf8String placeholder);

ONEUI_API OneUiWidget* oneui_button_create(const wchar_t* text);
ONEUI_API void oneui_button_set_text(OneUiWidget* button, const wchar_t* text);
ONEUI_API OneUiWidget* oneui_button_create_utf8(OneUiUtf8String text);
ONEUI_API void oneui_button_set_text_utf8(OneUiWidget* button, OneUiUtf8String text);
/* symbol: IconSymbol ordinal; negative clears the leading icon */
ONEUI_API void oneui_button_set_icon(OneUiWidget* button, int symbol);
/* align: 0 = left, 1 = center, 2 = right */
ONEUI_API void oneui_button_set_content_align(OneUiWidget* button, int align);
ONEUI_API void oneui_button_set_trailing_text_utf8(OneUiWidget* button, OneUiUtf8String text);
ONEUI_API void oneui_button_set_variant(OneUiWidget* button, OneUiButtonVariant variant);
ONEUI_API void oneui_button_set_on_click(OneUiWidget* button, OneUiVoidCallback callback, void* user_data);
ONEUI_API void oneui_button_set_style(OneUiWidget* button, const OneUiButtonStyle* style);
ONEUI_API void oneui_button_clear_style(OneUiWidget* button);

/* Desktop lifecycle API. New structures do not extend legacy window options.
 * UI-thread only unless explicitly stated. Registered windows stay caller-owned.
 * Callback data is owned by the callee on every path, including failure. */
typedef struct OneUiApplication OneUiApplication;
typedef struct OneUiCloseDecision OneUiCloseDecision;
typedef struct OneUiWindowSubscription OneUiWindowSubscription;
typedef struct OneUiModalSession OneUiModalSession;
typedef struct OneUiWindowState {
    uint32_t known_fields, flags;
    float width, height, pixel_width, pixel_height, dpi_scale;
} OneUiWindowState;
/* bits: visible=1, active=2, minimized=4, maximized=8, fullscreen=16,
 * topmost=32, resizable=64. Unknown fields must not be treated as false. */
typedef void (*OneUiWindowStateCallback)(const OneUiWindowState*, void*);
typedef void (*OneUiCloseGuardCallback)(OneUiCloseDecision*, void*);
typedef void (*OneUiApplicationActivationCallback)(OneUiUtf8String notification_id, OneUiUtf8String action_id, OneUiUtf8String parameter, void*);
ONEUI_API OneUiApplication* oneui_application_create_utf8(OneUiUtf8String id, OneUiUtf8String name);
ONEUI_API void oneui_application_destroy(OneUiApplication* application);
ONEUI_API int oneui_application_add_window(OneUiApplication*, OneUiWindow*, int main_window);
ONEUI_API int oneui_application_remove_window(OneUiApplication*, OneUiWindow*);
/* 0=last window closes, 1=main window closes, 2=explicit quit. */
ONEUI_API int oneui_application_set_quit_policy(OneUiApplication*, int policy);
ONEUI_API int oneui_application_run(OneUiApplication*);
ONEUI_API int oneui_application_request_quit(OneUiApplication*);
ONEUI_API int oneui_application_set_close_guard(OneUiApplication*, OneUiWindow*, OneUiCloseGuardCallback, void*, OneUiDestroyCallback);
ONEUI_API int oneui_application_set_on_activation(OneUiApplication*, OneUiApplicationActivationCallback, void*, OneUiDestroyCallback);
/* A guard owns its decision. Resolve consumes it; destroy rejects and consumes it. */
ONEUI_API void oneui_close_decision_resolve(OneUiCloseDecision*, int accept);
ONEUI_API void oneui_close_decision_destroy(OneUiCloseDecision*);
ONEUI_API int oneui_window_get_state(OneUiWindow*, OneUiWindowState*);
ONEUI_API int oneui_window_hide(OneUiWindow*);
ONEUI_API int oneui_window_restore(OneUiWindow*);
ONEUI_API int oneui_window_maximize(OneUiWindow*);
ONEUI_API int oneui_window_set_topmost(OneUiWindow*, int enabled);
ONEUI_API int oneui_window_set_resizable(OneUiWindow*, int enabled);
ONEUI_API int oneui_window_set_client_size(OneUiWindow*, float width, float height);
ONEUI_API int oneui_window_set_maximum_client_size(OneUiWindow*, float width, float height);
ONEUI_API int oneui_window_set_owner(OneUiWindow*, OneUiWindow* owner);
ONEUI_API OneUiWindowSubscription* oneui_window_observe_state(OneUiWindow*, OneUiWindowStateCallback, void*, OneUiDestroyCallback);
ONEUI_API void oneui_window_subscription_destroy(OneUiWindowSubscription*);
ONEUI_API OneUiModalSession* oneui_modal_show(OneUiWindow* child, OneUiWindow* parent, OneUiIntCallback, void*, OneUiDestroyCallback);
ONEUI_API void oneui_modal_finish(OneUiModalSession*, int result);
ONEUI_API void oneui_modal_destroy(OneUiModalSession*);

typedef struct OneUiNotificationService OneUiNotificationService;
typedef struct OneUiNotificationActionUtf8 { OneUiUtf8String id, title; } OneUiNotificationActionUtf8;
typedef struct OneUiNotificationUtf8 {
    OneUiUtf8String id, title, body, parameter;
    const OneUiNotificationActionUtf8* actions;
    size_t action_count;
} OneUiNotificationUtf8;
/* Status: 0 accepted, 1 permission denied, 2 service unavailable, 3 unsupported,
 * 4 failed. Permission: 0 unknown, 1 not determined, 2 granted, 3 denied, 4 unsupported.
 * Callback strings are borrowed only for the callback. Cleanup runs exactly once,
 * including invalid input, cancelled callbacks, service destruction and shutdown. */
typedef void (*OneUiNotificationResultCallback)(int status, OneUiUtf8String id, OneUiUtf8String detail, void*);
typedef void (*OneUiNotificationPermissionCallback)(int permission, int status, OneUiUtf8String detail, void*);
ONEUI_API OneUiNotificationService* oneui_notification_service_create(OneUiApplication*);
ONEUI_API void oneui_notification_service_destroy(OneUiNotificationService*);
ONEUI_API int oneui_notification_permission(OneUiNotificationService*, int request, OneUiNotificationPermissionCallback, void*, OneUiDestroyCallback);
ONEUI_API int oneui_notification_send_utf8(OneUiNotificationService*, const OneUiNotificationUtf8*, OneUiNotificationResultCallback, void*, OneUiDestroyCallback);
ONEUI_API int oneui_notification_withdraw_utf8(OneUiNotificationService*, OneUiUtf8String id, OneUiNotificationResultCallback, void*, OneUiDestroyCallback);
ONEUI_API int oneui_application_is_primary(OneUiApplication*);
/* Installer operation: reports its result synchronously; no Application is required. */
ONEUI_API int oneui_application_register_desktop_utf8(OneUiUtf8String id, OneUiUtf8String name, OneUiUtf8String executable, int install, OneUiNotificationResultCallback, void*, OneUiDestroyCallback);
typedef struct OneUiToastMessageUtf8 {
    OneUiUtf8String id, title, message, primary_action, secondary_action;
    double timeout_ms;
} OneUiToastMessageUtf8;
ONEUI_API OneUiWidget* oneui_toast_host_create(size_t capacity);
ONEUI_API int oneui_toast_host_push_utf8(OneUiWidget*, const OneUiToastMessageUtf8*, OneUiUtf8TextCallback, void*, OneUiDestroyCallback);
ONEUI_API int oneui_toast_host_dismiss_utf8(OneUiWidget*, OneUiUtf8String id);
ONEUI_API int oneui_toast_host_clear(OneUiWidget*);
ONEUI_API int oneui_toast_host_set_active(OneUiWidget*, int active);
ONEUI_API size_t oneui_toast_host_pending_count(OneUiWidget*);

#ifdef __cplusplus
}
#endif

#include "oneui/title_bar_presentation_c.h"
#include "oneui/dock_model_c.h"
#include "oneui/dock_session_c.h"

#include "oneui/oneui_view_c_api.h"
