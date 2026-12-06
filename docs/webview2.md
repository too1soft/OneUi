# Optional Windows WebView2 host

OneUI can host a child WebView2 surface on a Windows desktop window using the
installed Evergreen Runtime. The host is a separate optional DLL and statically
links the Microsoft SDK loader. The application owns the runtime availability
policy and decides whether to open an external browser on failure.

## Build

Extract the official [Microsoft.Web.WebView2](https://www.nuget.org/packages/Microsoft.Web.WebView2/)
NuGet SDK package. In a Visual Studio developer shell, configure the existing
Win32 CMake output with `-DONEUI_BUILD_WEBVIEW2=ON` and point
`ONEUI_WEBVIEW2_SDK_ROOT` to that extracted package. Build target
`oneui_webview2` and place its DLL alongside the consuming executable. The
optional target requires the MSVC Windows 10 desktop configuration and ships
with its architecture-matched loader linked in. Include Microsoft's applicable
SDK redistribution notices when distributing it.

C clients include `oneui/oneui_webview2.h` and link `oneui_webview2.lib`. Win32
Rust clients enable the `webview2` feature on the `oneui` crate and set
`ONEUI_LIB_DIR` to the output containing both import libraries. Ship both
`oneui.dll` and `oneui_webview2.dll` with that executable.

## Host a page

Create the view on the OneUI window's UI thread with an app-owned absolute
profile folder. Let the window pump messages during initialization. Start
navigation after `Ready` and treat `RuntimeUnavailable` and `Failed` as
explicit fallback results. Set a navigation filter before opening content that
should stay within a chosen origin. The host disables browser popups and the
native message bridge.

Supply physical client-area bounds after layout or DPI changes. Synchronize
visibility when switching pages or showing an app overlay over the native child.
Restore focus to the app's chosen widget after hiding the view. Destroy the
handle on the UI thread when its owning page is finished.

With tests enabled, build `oneui_webview2_tests` and run the matching CTest.
It serves a loopback page and checks real HTML and JavaScript, viewport size,
focus, and rejected navigation. Without an installed runtime, CTest marks the
rendering test as skipped. A separate test uses a process-local runtime
override to check that the host reports `RuntimeUnavailable`.
