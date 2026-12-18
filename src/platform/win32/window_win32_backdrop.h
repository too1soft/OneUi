#pragma once

#include <windows.h>
#include <dwmapi.h>

namespace oneui::win32 {

namespace backdrop {
enum class Kind { None, SystemAcrylic, SystemMica, Accent, Acrylic, ClientAlpha };

constexpr bool isSystemKind(Kind kind) {
    return kind == Kind::SystemAcrylic || kind == Kind::SystemMica;
}

constexpr bool needsClientAlpha(DWORD build, Kind kind) {
    return build >= 22000 && (kind == Kind::ClientAlpha || kind == Kind::Accent);
}

constexpr bool usesExtendedFrame(Kind kind) {
    return isSystemKind(kind);
}

constexpr bool useFrostLayer(DWORD build, int mode) {
    return build >= 22000 && (mode == 1 || mode == 2);
}

// Win11 live backdrop order: prefer Kind::ClientAlpha (DWMSBT_NONE + MARGINS{0}
// + DwmEnableBlurBehindWindow(TRUE, (-1,-1)) with NO legacy Accent double-blur),
// paired with OneUI.HostFrost underneath for single-pass GPU Gaussian / Liquid
// Glass optical blur. If HostFrost is unavailable (e.g. RDP) or ClientAlpha is
// rejected, fall back to native SystemAcrylic, Accent, then SystemMica.
template<class Try>
Kind chooseWin11(DWORD build, Try apply) {
    if (apply(Kind::ClientAlpha)) return Kind::ClientAlpha;
    if (build >= 22621 && apply(Kind::SystemAcrylic)) return Kind::SystemAcrylic;
    if (apply(Kind::Accent)) return Kind::Accent;
    if (build >= 22621 && apply(Kind::SystemMica)) return Kind::SystemMica;
    return Kind::None;
}

// Liquid Glass (mode 2): on Win11, pair live per-pixel Accent with the vibrant
// HostFrost optical blur + saturation pipeline (keeping live DWM blur even if
// HostFrost is unavailable). On Win10 1903+, use real Acrylic blur instead of
// thin legacy BlurBehind so Liquid Glass has genuine optical blur.
template<class Try>
Kind chooseSoft(DWORD build, Try apply) {
    if (build >= 22000) return chooseWin11(build, apply);
    if (build < 10240) return Kind::None;
    if (build >= 18362 && apply(Kind::Acrylic)) return Kind::Acrylic;
    return apply(Kind::Accent) ? Kind::Accent : Kind::None;
}

// Frosted (mode 1): on Win11, pair the independent HostFrost matte Gaussian
// blur surface with live per-pixel Accent. Win10 retains native Acrylic.
template<class Try>
Kind choose(DWORD build, Try apply) {
    if (build >= 22000) return chooseWin11(build, apply);
    if (build < 10240) return Kind::None;
    if (build >= 18362 && apply(Kind::Acrylic)) return Kind::Acrylic;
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
    static bool setFullscreenDwmComposition(HWND window, bool enable) {
        if (!window) return false;
        // Opt an opaque fullscreen / full-monitor WGL window into DWM composition
        // using an empty blur region (zero visual blur, zero border). This prevents
        // NVIDIA/Intel/AMD WGL ICDs from promoting a borderless fullscreen OpenGL
        // window to Exclusive Fullscreen / Direct Flip bypass, which hides the
        // hardware mouse cursor on hybrid-GPU laptops with an external primary display.
        return setClientAlpha(window, enable);
    }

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
            reset(window);
            return true;
        }
        if (mode == mode_ && active()) return true;
        const auto tryApply = [&](Kind kind) {
            // A style-only switch must not tear down a working ClientAlpha/Accent
            // blur surface, but should allow recovering from SystemAcrylic fallback.
            if (versionBuild() >= 22000 && kind_ == kind &&
                (kind == Kind::Accent || kind == Kind::ClientAlpha)) {
                return true;
            }
            return applyMaterial(window, kind);
        };
        const Kind selected = mode == 2
            ? backdrop::chooseSoft(versionBuild(), tryApply)
            : backdrop::choose(versionBuild(), tryApply);
        if (selected == Kind::None) {
            // A failed style change must leave the previous preference usable.
            if (!active() || !applyMaterial(window, kind_)) reset(window);
            return false;
        }
        kind_ = selected;
        mode_ = mode;
        SetPropW(window, L"OneUI.Backdrop.Mode", reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(mode)));
        return true;
    }

    static void clearDiagnostics(HWND window) {
        RemovePropW(window, L"OneUI.Backdrop.Mode");
        RemovePropW(window, L"OneUI.Backdrop.Status");
        RemovePropW(window, L"OneUI.Backdrop.Build");
    }

    bool active() const { return kind_ != Kind::None; }

    bool frostedLayer() const {
        return (kind_ == Kind::ClientAlpha || kind_ == Kind::Accent) &&
            backdrop::useFrostLayer(versionBuild(), mode());
    }
    bool dark() const { return darkMode_ == 1; }

    int mode() const { return kind_ != Kind::None ? mode_ : 0; }

    void fallbackWithoutFrost(HWND window) {
        if (!active() || kind_ != Kind::ClientAlpha || versionBuild() < 22000) return;
        const DWORD build = versionBuild();
        if (build >= 22621 && applyMaterial(window, Kind::SystemAcrylic)) {
            kind_ = Kind::SystemAcrylic;
            return;
        }
        if (applyMaterial(window, Kind::Accent)) {
            kind_ = Kind::Accent;
        }
    }

    void extendFrame(HWND window) const {
        setFrame(window, backdrop::usesExtendedFrame(kind_));
    }

    void restore(HWND window) const {
        if (!active()) return;
        applyDarkMode(window);
        if (versionBuild() >= 22000) {
            applyMaterial(window, kind_);
            return;
        }
        if (backdrop::needsInteractiveMoveStepDown(versionBuild(), kind_)) {
            set(window, kind_, false);
            flushComposition(window);
        }
        set(window, kind_, true);
    }

    void rebindFrostSource(HWND window) const {
        // Changing the HWND underneath a live accent can leave a cached, flat
        // surface. Re-applying the same accent does not invalidate that cache.
        // Only cross this frame boundary when the backing surface changes.
        if ((kind_ != Kind::ClientAlpha && kind_ != Kind::Accent) || versionBuild() < 22000) return;
        set(window, kind_, false);
        setClientAlpha(window, false);
        flushComposition(window);
        if (!applyMaterial(window, kind_)) restore(window);
    }

    void syncPresenter(HWND window, bool hardware) {
        if (hardware == hardware_) return;
        hardware_ = hardware;
        // The startup raster can be replaced by a WGL drawable after WM_SHOWWINDOW.
        // Rebind only on a presenter transition, never once per frame.
        if (active() && versionBuild() >= 22000) restore(window);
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
    bool hardware_ = false;

    static bool setClientAlpha(HWND window, bool enable) {
        // Opt the redirected WGL client into per-pixel alpha. On modern Windows
        // this call alone does not blur anything. The material is applied last.
        DWM_BLURBEHIND blur{};
        blur.dwFlags = DWM_BB_ENABLE;
        blur.fEnable = enable;
        if (enable) {
            blur.hRgnBlur = CreateRectRgn(0, 0, -1, -1);
            if (!blur.hRgnBlur) return false;
            blur.dwFlags |= DWM_BB_BLURREGION;
        }
        const HRESULT result = DwmEnableBlurBehindWindow(window, &blur);
        if (blur.hRgnBlur) DeleteObject(blur.hRgnBlur);
        return SUCCEEDED(result);
    }

    bool applyMaterial(HWND window, Kind kind) const {
        const DWORD build = versionBuild();
        const bool alpha = backdrop::needsClientAlpha(build, kind);
        if (backdrop::isSystemKind(kind) || kind == Kind::ClientAlpha) {
            clearAccentPolicy(window);
            if (!alpha) setClientAlpha(window, false);
        }
        if (build >= 22000) {
            applyDarkMode(window);
        }
        if (!backdrop::isSystemKind(kind) && build >= 22621) {
            clearSystemBackdrop(window);
        }
        // Full extended glass frame and per-pixel client alpha compete for the
        // same redirected WGL surface on Win11: overlapping both makes DWM paint
        // an opaque frame sheet. Keep them strictly mutually exclusive.
        const bool glass = backdrop::usesExtendedFrame(kind);
        if (kind == Kind::Acrylic && kind_ == Kind::Accent) {
            clearAccentPolicy(window);
            flushComposition(window);
        }
        const bool frame = setFrame(window, glass);
        const bool optedIn = alpha && setClientAlpha(window, true);
        const bool applied = frame && set(window, kind, true);
        // Non-owning flags for support diagnostics. These indicate accepted
        // calls, never a guarantee that Windows displayed a material.
        const UINT_PTR status = static_cast<UINT_PTR>(kind) |
            (glass && frame ? 0x10 : 0) | (optedIn ? 0x20 : 0) | (applied ? 0x40 : 0);
        SetPropW(window, L"OneUI.Backdrop.Status", reinterpret_cast<HANDLE>(status));
        SetPropW(window, L"OneUI.Backdrop.Build", reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(build)));
        return applied;
    }

    void reset(HWND window) {
        if (versionBuild() >= 22000) setClientAlpha(window, false);
        setFrame(window, false);
        clearDiagnostics(window);
        kind_ = Kind::None;
        mode_ = 0;
    }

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
        if (kind == Kind::ClientAlpha) {
            if (!enabled) clearAccentPolicy(window);
            return window != nullptr;
        }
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
