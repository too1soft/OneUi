#pragma once

#include <windows.h>
#include <dwmapi.h>

namespace oneui::win32 {

namespace backdrop {
enum class Kind { None, SystemAcrylic, SystemMica, Accent, Acrylic };

constexpr bool isSystemKind(Kind kind) {
    return kind == Kind::SystemAcrylic || kind == Kind::SystemMica;
}

// Windows 11 22H2+ (build 22621+) supports official DWMWA_SYSTEMBACKDROP_TYPE.
// Legacy SetWindowCompositionAttribute(ACCENT_ENABLE_ACRYLICBLURBEHIND) returns
// TRUE on Win11 22H2/23H2/24H2 while DWM frequently drops the blur or renders
// opaquely when frame margins are 0. Prefer DWMSBT_TRANSIENTWINDOW (paired with
// DWMWA_USE_IMMERSIVE_DARK_MODE and DwmExtendFrameIntoClientArea(-1)) on Win11
// 22H2+, while keeping Acrylic/BlurBehind on Windows 10 and Win11 21H2 (22000).
template<class Try>
Kind choose(DWORD build, Try apply) {
    if (build < 10240) return Kind::None;
    if (build >= 22621 && apply(Kind::SystemAcrylic)) return Kind::SystemAcrylic;
    if (build >= 18362 && apply(Kind::Acrylic)) return Kind::Acrylic;
    return apply(Kind::Accent) ? Kind::Accent : Kind::None;
}

// Soft blur must show the windows behind the client. Mica samples wallpaper
// and masks the app's opacity slider, so use it only as the last fallback.
template<class Try>
Kind chooseSoft(DWORD build, Try apply) {
    if (build < 10240) return Kind::None;
    if (apply(Kind::Accent)) return Kind::Accent;
    if (build >= 22621 && apply(Kind::SystemAcrylic)) return Kind::SystemAcrylic;
    if (build >= 22621 && apply(Kind::SystemMica)) return Kind::SystemMica;
    return Kind::None;
}

// Windows 10 (build < 22000) DWM stalls WM_MOVE while Acrylic is active and
// retains a stale cached backdrop across a direct BlurBehind(3) -> Acrylic(4)
// transition on WM_EXITSIZEMOVE until the window moves again. Step down during
// drag, then tear down via Disabled(0) across a DWM frame boundary before
// recreating Acrylic(4) after the modal move loop exits.
constexpr bool needsInteractiveMoveStepDown(DWORD build, Kind kind) {
    return kind == Kind::Acrylic && build >= 18362 && build < 22000;
}

template<class Apply, class Flush>
bool applyInteractiveMove(DWORD build, Kind kind, bool moving, Apply apply, Flush flush) {
    if (!needsInteractiveMoveStepDown(build, kind)) return false;
    if (moving) {
        apply(Kind::Accent, true);
        return true;
    }
    apply(Kind::Acrylic, false);
    flush();
    apply(Kind::Acrylic, true);
    return true;
}
} // namespace backdrop

class WindowBackdrop {
    using Kind = backdrop::Kind;
public:
    static bool supported() {
        return versionBuild() >= 10240 && (versionBuild() >= 22621 || setAttribute());
    }

    bool setDarkMode(HWND window, bool dark) {
        darkMode_ = dark ? 1 : 0;
        return applyDarkMode(window);
    }

    bool configure(HWND window, bool enabled) {
        return configure(window, enabled ? 1 : 0);
    }

    bool configure(HWND window, int mode) {
        if (mode < 0 || mode > 2) return false;
        if (mode == 0 && kind_ == Kind::None) return true;
        if (mode == 0) {
            if (!set(window, kind_, false)) return false;
            kind_ = Kind::None;
            mode_ = 0;
            setFrame(window, false);
            return true;
        }
        if (mode == mode_ && kind_ != Kind::None) return true;
        const Kind previousKind = kind_;
        auto tryApply = [&](Kind kind) {
            if (backdrop::isSystemKind(kind)) {
                // Clear any legacy accent policy so it cannot shadow Win11 system backdrop.
                clearAccentPolicy(window);
                applyDarkMode(window);
                return setFrame(window, true) && set(window, kind, true);
            }
            if (versionBuild() >= 22621) {
                clearSystemBackdrop(window);
            }
            // Only the DWM system material needs the extended glass frame.
            // Clear it before an accent fallback, including after a failed DWM call.
            return setFrame(window, false) && set(window, kind, true);
        };
        const Kind selected = mode == 2
            ? backdrop::chooseSoft(versionBuild(), tryApply)
            : backdrop::choose(versionBuild(), tryApply);
        if (selected == Kind::None) {
            if (previousKind != Kind::None) {
                set(window, previousKind, false);
            }
            kind_ = Kind::None;
            mode_ = 0;
            setFrame(window, false);
            return false;
        }
        kind_ = selected;
        mode_ = mode;
        return true;
    }

    bool active() const { return kind_ != Kind::None; }

    int mode() const { return kind_ != Kind::None ? mode_ : 0; }

    void extendFrame(HWND window) const { setFrame(window, backdrop::isSystemKind(kind_)); }

    void restore(HWND window) const {
        if (!active()) return;
        applyDarkMode(window);
        extendFrame(window);
        if (backdrop::needsInteractiveMoveStepDown(versionBuild(), kind_)) {
            set(window, kind_, false);
            flushComposition(window);
        }
        set(window, kind_, true);
    }

    bool needsInteractiveMoveStepDown() const {
        return backdrop::needsInteractiveMoveStepDown(versionBuild(), kind_);
    }

    bool setInteractiveMove(HWND window, bool moving) const {
        return backdrop::applyInteractiveMove(
            versionBuild(),
            kind_,
            moving,
            [window](Kind kind, bool enabled) { set(window, kind, enabled); },
            [window]() { flushComposition(window); });
    }

private:
    Kind kind_ = Kind::None;
    int mode_ = 0;
    int darkMode_ = -1;

    static DWORD versionBuild() {
        static const DWORD build = []() -> DWORD {
            using VersionQuery = LONG(WINAPI*)(OSVERSIONINFOW*);
            auto query = reinterpret_cast<VersionQuery>(
                GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
            OSVERSIONINFOW version{};
            version.dwOSVersionInfoSize = sizeof(version);
            return query && query(&version) == 0 && version.dwMajorVersion >= 10
                ? version.dwBuildNumber : 0;
        }();
        return build;
    }

    struct AccentPolicy { int state; int flags; DWORD gradient; int animation; };
    struct CompositionAttribute { int kind; void* value; SIZE_T size; };
    using SetAttribute = BOOL(WINAPI*)(HWND, const CompositionAttribute*);

    static SetAttribute setAttribute() {
        // Windows 10 exposes blur through this export. There is no import library.
        static auto fn = reinterpret_cast<SetAttribute>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute"));
        return fn;
    }

    bool applyDarkMode(HWND window) const {
        if (!window || darkMode_ < 0 || versionBuild() < 17763) return false;
        const BOOL value = darkMode_ != 0 ? TRUE : FALSE;
        // DWMWA_USE_IMMERSIVE_DARK_MODE = 20 (Win10 20H1+ / Win11), 19 (Win10 1809-1909).
        if (SUCCEEDED(DwmSetWindowAttribute(window, 20, &value, sizeof(value)))) {
            return true;
        }
        return SUCCEEDED(DwmSetWindowAttribute(window, 19, &value, sizeof(value)));
    }

    static void clearAccentPolicy(HWND window) {
        auto fn = setAttribute();
        if (!fn) return;
        AccentPolicy policy{};
        const CompositionAttribute data{19, &policy, sizeof(policy)};
        fn(window, &data);
    }

    static void clearSystemBackdrop(HWND window) {
        const DWORD value = 1; // DWMSBT_NONE
        DwmSetWindowAttribute(window, 38, &value, sizeof(value));
    }

    static bool set(HWND window, Kind kind, bool enabled) {
        if (kind == Kind::SystemAcrylic) {
            // DWMWA_SYSTEMBACKDROP_TYPE (38), DWMSBT_TRANSIENTWINDOW (3) and DWMSBT_NONE (1).
            const DWORD value = enabled ? 3 : 1;
            return SUCCEEDED(DwmSetWindowAttribute(window, 38, &value, sizeof(value)));
        }
        if (kind == Kind::SystemMica) {
            // DWMWA_SYSTEMBACKDROP_TYPE (38), DWMSBT_TABBEDWINDOW (4, Mica Alt) and DWMSBT_NONE (1).
            const DWORD value = enabled ? 4 : 1;
            return SUCCEEDED(DwmSetWindowAttribute(window, 38, &value, sizeof(value)));
        }
        auto fn = setAttribute();
        if (!fn) return false;
        // WCA_ACCENT_POLICY (19). A zero gradient alpha can suppress the
        // acrylic blur itself. Keep one alpha step, with no accent borders.
        AccentPolicy policy{};
        if (enabled) {
            policy = kind == Kind::Acrylic ? AccentPolicy{4, 2, 0x01000000u, 0}
                                           : AccentPolicy{3, 0, 0, 0};
        }
        const CompositionAttribute data{19, &policy, sizeof(policy)};
        return fn(window, &data) != FALSE;
    }

    static bool setFrame(HWND window, bool enabled) {
        const int margin = enabled ? -1 : 0;
        const MARGINS margins{margin, margin, margin, margin};
        return SUCCEEDED(DwmExtendFrameIntoClientArea(window, &margins));
    }

    static void flushComposition(HWND window) {
        if (!window || !IsWindowVisible(window) || IsIconic(window)) return;
        BOOL compositionEnabled = FALSE;
        if (SUCCEEDED(DwmIsCompositionEnabled(&compositionEnabled)) && compositionEnabled) {
            DwmFlush();
        }
    }
};

} // namespace oneui::win32
