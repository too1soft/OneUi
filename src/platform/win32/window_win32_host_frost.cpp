#include "window_win32_host_frost.h"

#if defined(_MSC_VER) && _WIN32_WINNT >= 0x0A00 && __has_include(<winrt/Windows.UI.Composition.Desktop.h>)
#include "window_win32_gaussian.h"
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <windows.ui.composition.interop.h>
#include <dispatcherqueue.h>
#include <dwmapi.h>

#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "dxguid.lib")

namespace oneui::win32 {
namespace {
using namespace winrt::Windows::UI::Composition;
using namespace winrt::Windows::System;

void ensureDispatcher() {
    // Reuse the application's dispatcher if present. A queue belongs to the UI
    // thread, not to a window or a particular soft/frosted toggle.
    if (DispatcherQueue::GetForCurrentThread()) return;
    static thread_local DispatcherQueueController controller{nullptr};
    static const auto library = LoadLibraryExW(L"CoreMessaging.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto create = library ? reinterpret_cast<decltype(&CreateDispatcherQueueController)>(
        GetProcAddress(library, "CreateDispatcherQueueController")) : nullptr;
    if (!create) winrt::throw_hresult(E_NOTIMPL);
    DispatcherQueueOptions opts{sizeof(opts), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE};
    winrt::check_hresult(create(opts, reinterpret_cast<PDISPATCHERQUEUECONTROLLER*>(winrt::put_abi(controller))));
}

bool allowsEffects() {
    HIGHCONTRASTW hc{sizeof(hc)};
    const bool highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) &&
        (hc.dwFlags & HCF_HIGHCONTRASTON);
    auto settings = winrt::Windows::UI::ViewManagement::UISettings{};
    return frost::eligible(true, GetSystemMetrics(SM_REMOTESESSION) != 0, highContrast,
        settings.AdvancedEffectsEnabled());
}

void report(HWND host, UINT stage, HRESULT error = S_OK, UINT dpi = 0) {
    const auto set = [host](LPCWSTR key, UINT value) {
        if (value) SetPropW(host, key, reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(value)));
        else RemovePropW(host, key);
    };
    set(L"OneUI.Frost.Stage", stage);
    set(L"OneUI.Frost.Error", static_cast<UINT>(error));
    set(L"OneUI.Frost.Dpi", dpi);
}

LRESULT CALLBACK frostWindowProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg == WM_CLOSE) return 0;
    return DefWindowProcW(h, msg, wp, lp);
}

bool isWindowCloaked(HWND host) noexcept {
    DWORD cloaked = 0;
    return host && SUCCEEDED(DwmGetWindowAttribute(host, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0;
}

// DesktopWindowTarget is above a window's own WGL/GDI pixels. Use a separate
// non-activating target immediately below the main HWND, just like its shadow.
// Neither terminal glyphs nor text input ever pass through the blur effect.
HWND makeTargetWindow() {
    constexpr auto name = L"OneUI.HostFrost";
    WNDCLASSW wc{};
    wc.lpszClassName = name;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = frostWindowProc;
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) winrt::throw_last_error();
    auto window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT |
        WS_EX_NOREDIRECTIONBITMAP, name, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
    if (!window) winrt::throw_last_error();
    return window;
}
} // namespace

struct HostFrost::Surface {
    HWND window = nullptr;
    Compositor compositor{nullptr};
    Desktop::DesktopWindowTarget target{nullptr};
    SpriteVisual visual{nullptr};
    UINT dpi = 0;
    int styleMode = 1;
    DWORD cornerPref = 0;
    int lastX = INT_MIN;
    int lastY = INT_MIN;
    int lastW = -1;
    int lastH = -1;
    UINT reportedDpi = 0;

    ~Surface() {
        if (window) ShowWindow(window, SW_HIDE);
        visual = nullptr;
        target = nullptr;
        compositor = nullptr;
        if (window) DestroyWindow(window);
    }

    void initialize(UINT& stage) {
        stage = 3;
        ensureDispatcher();
        compositor = Compositor{};
        stage = 4;
        window = makeTargetWindow();
        constexpr DWORD useHostBackdropBrush = 17; // DWMWA_USE_HOSTBACKDROPBRUSH, Win11 22000+
        const BOOL enabled = TRUE;
        winrt::check_hresult(DwmSetWindowAttribute(window, useHostBackdropBrush, &enabled, sizeof(enabled)));
        DwmSetWindowAttribute(window, DWMWA_EXCLUDED_FROM_PEEK, &enabled, sizeof(enabled));
        stage = 5;
        namespace interop = ABI::Windows::UI::Composition::Desktop;
        winrt::check_hresult(compositor.as<interop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
            window, FALSE, reinterpret_cast<interop::IDesktopWindowTarget**>(winrt::put_abi(target))));
        visual = compositor.CreateSpriteVisual();
        visual.RelativeSizeAdjustment({1.0f, 1.0f});
        target.Root(visual);
    }

    bool place(HWND host, UINT& stage, bool squareCorners, bool skipCloakCheck = false) {
        RECT rc{};
        POINT origin{};
        if (!IsWindowVisible(host) || IsIconic(host) || (!skipCloakCheck && isWindowCloaked(host)) || !GetClientRect(host, &rc) ||
            !ClientToScreen(host, &origin) || rc.right <= 0 || rc.bottom <= 0) {
            ShowWindow(window, SW_HIDE);
            lastW = -1;
            lastH = -1;
            return false;
        }
        stage = 6;
        using DpiQuery = UINT(WINAPI*)(HWND);
        static auto query = reinterpret_cast<DpiQuery>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
        const UINT current = query ? query(host) : 96;
        if (!dpi || current != dpi) {
            auto source = compositor.CreateHostBackdropBrush();
            if (styleMode == 2) {
                try {
                    visual.Brush(frost::liquidGlassBrush(compositor, source, frost::liquidGlassSigmaForDpi(current)));
                } catch (...) {
                    // Fall back to pure optical Gaussian blur if chained D2D Saturation is rejected.
                    visual.Brush(frost::gaussianBrush(compositor, source, frost::liquidGlassSigmaForDpi(current)));
                }
            } else {
                visual.Brush(frost::gaussianBrush(compositor, source, frost::sigmaForDpi(current)));
            }
            dpi = current;
        }
        stage = 7;
        constexpr DWORD windowCornerPreference = 33; // DWMWA_WINDOW_CORNER_PREFERENCE
        const DWORD desiredCorner = (squareCorners || IsZoomed(host))
            ? 1u /* DWMWCP_DONOTROUND */ : 2u /* DWMWCP_ROUND */;
        if (desiredCorner != cornerPref) {
            DwmSetWindowAttribute(window, windowCornerPreference, &desiredCorner, sizeof(desiredCorner));
            cornerPref = desiredCorner;
        }
        // Do not change band or steal activation when the host is pinned.
        const auto hostTop = GetWindowLongPtrW(host, GWL_EXSTYLE) & WS_EX_TOPMOST;
        const bool topChanged = hostTop != (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST);
        if (topChanged) {
            if (!SetWindowPos(window, hostTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                    SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_HIDEWINDOW)) winrt::throw_last_error();
        }
        const bool alreadyBelow = !topChanged && IsWindowVisible(window) && GetWindow(host, GW_HWNDNEXT) == window;
        const bool sameBounds = origin.x == lastX && origin.y == lastY && rc.right == lastW && rc.bottom == lastH;
        if (!alreadyBelow || !sameBounds) {
            const UINT posFlags = SWP_NOACTIVATE | SWP_NOOWNERZORDER
                | (alreadyBelow ? (SWP_NOZORDER | SWP_NOREDRAW) : SWP_SHOWWINDOW);
            if (!SetWindowPos(window, alreadyBelow ? nullptr : host, origin.x, origin.y, rc.right, rc.bottom,
                posFlags)) winrt::throw_last_error();
            lastX = origin.x;
            lastY = origin.y;
            lastW = rc.right;
            lastH = rc.bottom;
        }
        // A sibling can be inserted in the gap by the shell: if the frost
        // surface transiently lands above the host during a Z-order or focus
        // race, hide it safely instead of destroying the WinRT surface and
        // permanently degrading to SystemAcrylic.
        if (GetWindow(host, GW_HWNDPREV) == window) {
            ShowWindow(window, SW_HIDE);
            lastW = -1;
            lastH = -1;
            return true;
        }
        if (reportedDpi != dpi) {
            report(host, 1, S_OK, dpi);
            reportedDpi = dpi;
        }
        return false;
    }
};

HostFrost::HostFrost() noexcept = default;
HostFrost::~HostFrost() = default;

void HostFrost::configure(HWND host, int mode, bool squareCorners) noexcept {
    const bool requested = mode == 1 || mode == 2;
    if (updating_) return;
    if (!host || (!requested && !surface_ && !GetPropW(host, L"OneUI.Frost.Stage"))) return;
    updating_ = true;
    zOrderDeferred_ = false;
    surface_.reset();
    report(host, 0);
    UINT stage = 2;
    try {
        if (requested && !allowsEffects()) report(host, stage);
        else if (requested) {
            auto surface = std::make_unique<Surface>();
            surface->styleMode = mode;
            surface->initialize(stage);
            zOrderDeferred_ = surface->place(host, stage, squareCorners);
            surface_ = std::move(surface);
        }
    } catch (...) { report(host, stage, winrt::to_hresult()); }
    updating_ = false;
}

void HostFrost::reposition(HWND host, bool squareCorners, bool skipCloakCheck) noexcept {
    if (!surface_ || updating_) return;
    updating_ = true;
    zOrderDeferred_ = false;
    UINT stage = 7;
    try { zOrderDeferred_ = surface_->place(host, stage, squareCorners, skipCloakCheck); }
    catch (...) {
        report(host, stage, winrt::to_hresult());
        surface_.reset();
    }
    updating_ = false;
}

bool HostFrost::ready() const noexcept {
    return surface_ != nullptr;
}

bool HostFrost::visible() const noexcept {
    return surface_ && IsWindowVisible(surface_->window);
}

bool HostFrost::zOrderDeferred() const noexcept {
    return zOrderDeferred_;
}

void HostFrost::hide() noexcept {
    zOrderDeferred_ = false;
    if (surface_) {
        surface_->lastW = -1;
        surface_->lastH = -1;
        ShowWindow(surface_->window, SW_HIDE);
    }
}
} // namespace oneui::win32
#else
namespace oneui::win32 {
struct HostFrost::Surface {};
HostFrost::HostFrost() noexcept = default;
HostFrost::~HostFrost() = default;
void HostFrost::configure(HWND, int, bool) noexcept {}
void HostFrost::reposition(HWND, bool, bool) noexcept {}
void HostFrost::hide() noexcept {}
bool HostFrost::ready() const noexcept { return false; }
bool HostFrost::visible() const noexcept { return false; }
bool HostFrost::zOrderDeferred() const noexcept { return false; }
} // namespace oneui::win32
#endif
