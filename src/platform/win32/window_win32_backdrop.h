#pragma once

#include <windows.h>
#include <dwmapi.h>

namespace oneui::win32 {

namespace backdrop {
enum class Kind { None, System, Accent, Acrylic };

// Use a minimally tinted live acrylic layer on Windows 11. The application
// supplies its own tint in premultiplied pixels. DWMSBT_TRANSIENTWINDOW adds
// a bright system tint underneath those pixels, masking changes in opacity.
template<class Try>
Kind choose(DWORD build, Try apply) {
    if (build < 10240) return Kind::None;
    if (build >= 22000 && apply(Kind::Acrylic)) return Kind::Acrylic;
    if (build >= 22621 && apply(Kind::System)) return Kind::System;
    return apply(Kind::Accent) ? Kind::Accent : Kind::None;
}
} // namespace backdrop

class WindowBackdrop {
    using Kind = backdrop::Kind;
public:
    static bool supported() {
        return versionBuild() >= 10240 && (versionBuild() >= 22621 || setAttribute());
    }

    bool configure(HWND window, bool enabled) {
        if (!enabled && kind_ == Kind::None) return true;
        if (!enabled) {
            if (!set(window, kind_, false)) return false;
            kind_ = Kind::None;
            setFrame(window, false);
            return true;
        }
        const auto selected = backdrop::choose(versionBuild(), [&](Kind kind) {
            // Only the DWM system material needs the extended glass frame.
            // Clear it before an accent fallback, including after a failed DWM call.
            return setFrame(window, kind == Kind::System) && set(window, kind, true);
        });
        if (selected == Kind::None) {
            setFrame(window, false);
            return false;
        }
        kind_ = selected;
        return true;
    }

    bool active() const { return kind_ != Kind::None; }

    void extendFrame(HWND window) const { setFrame(window, kind_ == Kind::System); }

    void restore(HWND window) const {
        if (!active()) return;
        extendFrame(window);
        set(window, kind_, true);
    }

private:
    Kind kind_ = Kind::None;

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
};

} // namespace oneui::win32
