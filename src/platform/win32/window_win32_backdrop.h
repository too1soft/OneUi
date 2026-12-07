#pragma once

#include <windows.h>
#include <dwmapi.h>

namespace oneui::win32 {

namespace backdrop {
enum class Kind { None, System, Accent, Acrylic };

// Use a minimally tinted live acrylic layer on Windows 10 1903+ and Windows 11.
// The application supplies its own tint in premultiplied pixels.
// DWMSBT_TRANSIENTWINDOW adds a bright system tint underneath those pixels,
// masking changes in opacity.
template<class Try>
Kind choose(DWORD build, Try apply) {
    if (build < 10240) return Kind::None;
    if (build >= 18362 && apply(Kind::Acrylic)) return Kind::Acrylic;
    if (build >= 22621 && apply(Kind::System)) return Kind::System;
    return apply(Kind::Accent) ? Kind::Accent : Kind::None;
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
        auto tryApply = [&](Kind kind) {
            // Only the DWM system material needs the extended glass frame.
            // Clear it before an accent fallback, including after a failed DWM call.
            return setFrame(window, kind == Kind::System) && set(window, kind, true);
        };
        Kind selected = Kind::None;
        if (mode == 2) {
            // Light/soft blur mode: standard DWM BlurBehind (small crisp radius),
            // falling back to system material only if unavailable.
            if (versionBuild() >= 10240 && tryApply(Kind::Accent)) {
                selected = Kind::Accent;
            } else if (versionBuild() >= 22621 && tryApply(Kind::System)) {
                selected = Kind::System;
            }
        } else {
            selected = backdrop::choose(versionBuild(), tryApply);
        }
        if (selected == Kind::None) {
            setFrame(window, false);
            return false;
        }
        kind_ = selected;
        mode_ = mode;
        return true;
    }

    bool active() const { return kind_ != Kind::None; }

    int mode() const { return kind_ != Kind::None ? mode_ : 0; }

    void extendFrame(HWND window) const { setFrame(window, kind_ == Kind::System); }

    void restore(HWND window) const {
        if (!active()) return;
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

    static bool set(HWND window, Kind kind, bool enabled) {
        if (kind == Kind::System) {
            // DWMWA_SYSTEMBACKDROP_TYPE (38), DWMSBT_TRANSIENTWINDOW (3) and DWMSBT_NONE (1).
            const DWORD value = enabled ? 3 : 1;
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
