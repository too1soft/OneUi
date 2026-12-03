#pragma once

#include <dwmapi.h>
#include <windows.h>

namespace oneui::win32 {

class WindowBackdrop {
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
        if (!supported()) return false;
        if (versionBuild() >= 22621 && setFrame(window, true) && set(window, Kind::System, true)) {
            kind_ = Kind::System;
            return true;
        }
        // The extended non-client frame on Windows 10 fills a resizable
        // window with glass white, hiding the accent. Only the system
        // backdrop on newer Windows needs the frame extended.
        if (setFrame(window, false) && set(window, Kind::Accent, true)) {
            kind_ = Kind::Accent;
            return true;
        }
        setFrame(window, false);
        return false;
    }

    bool active() const { return kind_ != Kind::None; }

    void extendFrame(HWND window) const { setFrame(window, kind_ == Kind::System); }

private:
    enum class Kind { None, System, Accent };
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
        // WCA_ACCENT_POLICY (19), ACCENT_ENABLE_BLURBEHIND (3) and ACCENT_DISABLED (0).
        AccentPolicy policy{enabled ? 3 : 0, 0, 0, 0};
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
