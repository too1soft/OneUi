#include "oneui/platform/window.h"
#include "oneui/platform/window_backdrop_win32.h"
#include "platform/win32/window_win32_backdrop.h"
#include "platform/win32/window_win32_host_frost.h"
#include "platform/win32/window_win32_gpu_warmup.h"
#include <cstdio>
#include <string>
#include <vector>

int main() {
    using namespace oneui::win32::backdrop;
    int failures = 0;
    auto check = [&](bool ok, const char* message) {
        if (!ok) {
            std::fprintf(stderr, "%s\n", message);
            ++failures;
        }
    };
    namespace frost = oneui::win32::frost;
    check(frost::sigmaForDpi(96) == 18.0f && frost::sigmaForDpi(144) == 27.0f &&
          frost::sigmaForDpi(192) == 36.0f && frost::sigmaForDpi(500) == 72.0f, "physical blur spread follows display DPI");
    check(frost::liquidGlassSigmaForDpi(96) == 10.0f && frost::liquidGlassSigmaForDpi(192) == 20.0f,
          "liquid glass optical blur spread follows display DPI");
    check(frost::eligible(true, false, false, true) && !frost::eligible(false, false, false, true) &&
          !frost::eligible(true, true, false, true) && !frost::eligible(true, false, true, true) &&
          !frost::eligible(true, false, false, false), "host effects respect system settings and remote sessions");
    auto policy = [&](DWORD build, Kind accepted, std::vector<Kind> expected) {
        std::vector<Kind> attempts;
        const auto selected = choose(build, [&](Kind kind) {
            attempts.push_back(kind);
            return kind == accepted;
        });
        check(selected == accepted && attempts == expected, "unexpected compositor fallback order");
    };
    auto softPolicy = [&](DWORD build, Kind accepted, std::vector<Kind> expected) {
        std::vector<Kind> attempts;
        const auto selected = chooseSoft(build, [&](Kind kind) {
            attempts.push_back(kind);
            return kind == accepted;
        });
        check(selected == accepted && attempts == expected, "unexpected soft compositor fallback order");
    };
    PIXELFORMATDESCRIPTOR format{};
    format.iPixelType = PFD_TYPE_RGBA;
    check(!oneui::win32::supportsWindowAlpha(format), "never adopt opaque WGL fallback");
    format.cAlphaBits = 8;
    check(oneui::win32::supportsWindowAlpha(format), "accept RGBA8 drawable");
    policy(9600, Kind::None, {});
    policy(17763, Kind::Accent, {Kind::Accent});
    policy(19045, Kind::Acrylic, {Kind::Acrylic});
    policy(19045, Kind::Accent, {Kind::Acrylic, Kind::Accent});
    policy(22000, Kind::ClientAlpha, {Kind::ClientAlpha});
    policy(22000, Kind::Accent, {Kind::ClientAlpha, Kind::Accent});
    policy(22000, Kind::None, {Kind::ClientAlpha, Kind::Accent});
    policy(22621, Kind::ClientAlpha, {Kind::ClientAlpha});
    policy(22621, Kind::SystemAcrylic, {Kind::ClientAlpha, Kind::SystemAcrylic});
    policy(26100, Kind::ClientAlpha, {Kind::ClientAlpha});
    policy(26100, Kind::SystemAcrylic, {Kind::ClientAlpha, Kind::SystemAcrylic});
    policy(26100, Kind::Accent, {Kind::ClientAlpha, Kind::SystemAcrylic, Kind::Accent});
    policy(26100, Kind::SystemMica, {Kind::ClientAlpha, Kind::SystemAcrylic, Kind::Accent, Kind::SystemMica});
    policy(26100, Kind::None, {Kind::ClientAlpha, Kind::SystemAcrylic, Kind::Accent, Kind::SystemMica});
    check(!useFrostLayer(19045, 1) && !useFrostLayer(19045, 2), "Win10 uses native acrylic without WinRT frost");
    check(!needsClientAlpha(19045, Kind::Acrylic), "Win10 keeps legacy client frame");
    for (DWORD build : {22000u, 22621u, 26100u}) {
        check(useFrostLayer(build, 1) && useFrostLayer(build, 2) && !useFrostLayer(build, 0),
              "Win11 frosted and liquid glass both use HostFrost composition");
        check(choose(build, [](Kind) { return true; }) == Kind::ClientAlpha,
              "Win11 frosted must keep pure per-pixel ClientAlpha for single-pass HostFrost");
        check(chooseSoft(build, [](Kind) { return true; }) == Kind::ClientAlpha,
              "Win11 liquid glass must keep pure per-pixel ClientAlpha for single-pass HostFrost");
        check(needsClientAlpha(build, Kind::ClientAlpha) && !usesExtendedFrame(Kind::ClientAlpha),
              "ClientAlpha opts WGL surface into per-pixel alpha without extended glass frame");
        check(needsClientAlpha(build, Kind::Accent) && !usesExtendedFrame(Kind::Accent),
              "Accent opts WGL surface into per-pixel alpha without extended glass frame");
        check(!needsClientAlpha(build, Kind::SystemAcrylic) && usesExtendedFrame(Kind::SystemAcrylic),
              "system acrylic owns extended frame composition");
        check(!needsClientAlpha(build, Kind::SystemMica) && usesExtendedFrame(Kind::SystemMica),
              "system mica owns extended frame composition");
        check(!needsClientAlpha(build, Kind::None) && !usesExtendedFrame(Kind::None),
              "disabled restores normal frame");
        for (Kind k : {Kind::None, Kind::SystemAcrylic, Kind::SystemMica, Kind::Accent, Kind::Acrylic, Kind::ClientAlpha}) {
            check(!(usesExtendedFrame(k) && needsClientAlpha(build, k)),
                  "Win11 extended glass frame and per-pixel client alpha must never overlap");
        }
    }

    softPolicy(9600, Kind::None, {});
    softPolicy(19045, Kind::Acrylic, {Kind::Acrylic});
    softPolicy(19045, Kind::Accent, {Kind::Acrylic, Kind::Accent});
    softPolicy(22000, Kind::ClientAlpha, {Kind::ClientAlpha});
    softPolicy(22000, Kind::Accent, {Kind::ClientAlpha, Kind::Accent});
    softPolicy(22000, Kind::None, {Kind::ClientAlpha, Kind::Accent});
    softPolicy(22621, Kind::ClientAlpha, {Kind::ClientAlpha});
    softPolicy(22621, Kind::SystemAcrylic, {Kind::ClientAlpha, Kind::SystemAcrylic});
    softPolicy(26100, Kind::ClientAlpha, {Kind::ClientAlpha});
    softPolicy(26100, Kind::SystemAcrylic, {Kind::ClientAlpha, Kind::SystemAcrylic});
    softPolicy(26100, Kind::Accent, {Kind::ClientAlpha, Kind::SystemAcrylic, Kind::Accent});
    softPolicy(26100, Kind::SystemMica, {Kind::ClientAlpha, Kind::SystemAcrylic, Kind::Accent, Kind::SystemMica});
    softPolicy(26100, Kind::None, {Kind::ClientAlpha, Kind::SystemAcrylic, Kind::Accent, Kind::SystemMica});

    check(needsInteractiveMoveStepDown(18362, Kind::Acrylic), "Win10 1903 Acrylic needs step-down");
    check(needsInteractiveMoveStepDown(19045, Kind::Acrylic), "Win10 22H2 Acrylic needs step-down");
    check(!needsInteractiveMoveStepDown(17763, Kind::Acrylic), "pre-1903 does not use Acrylic step-down");
    check(!needsInteractiveMoveStepDown(19045, Kind::Accent), "Win10 Soft mode skips step-down");
    check(!needsInteractiveMoveStepDown(22000, Kind::Acrylic), "Win11 skips step-down");
    check(!needsInteractiveMoveStepDown(26100, Kind::SystemAcrylic), "Win11 24H2 system acrylic skips step-down");
    check(!needsInteractiveMoveStepDown(26100, Kind::SystemMica), "Win11 24H2 system mica skips step-down");

    auto recordInteractive = [&](DWORD build, Kind kind, bool moving, std::vector<std::string> expected, bool expectApplied) {
        std::vector<std::string> events;
        const bool applied = applyInteractiveMove(
            build,
            kind,
            moving,
            [&](Kind k, bool enabled) {
                std::string label = k == Kind::Acrylic ? "acrylic:" : (k == Kind::Accent ? "accent:" : "other:");
                label += enabled ? "on" : "off";
                events.push_back(std::move(label));
            },
            [&]() { events.emplace_back("flush"); });
        check(applied == expectApplied && events == expected, "unexpected interactive move backdrop sequence");
    };
    recordInteractive(19045, Kind::Acrylic, true, {"accent:on"}, true);
    recordInteractive(19045, Kind::Acrylic, false, {"acrylic:off", "flush", "acrylic:on"}, true);
    recordInteractive(19045, Kind::Accent, false, {}, false);
    recordInteractive(22621, Kind::Acrylic, true, {}, false);
    recordInteractive(22621, Kind::Acrylic, false, {}, false);

    oneui::WindowOptions options;
    options.visible = false;
    options.borderless = true;
    auto window = oneui::Window::create(options);
    window->initialize();
    auto hwnd = static_cast<HWND>(window->nativeHandle());
    auto pumpMessages = [hwnd]() {
        MSG msg{};
        while (PeekMessageW(&msg, hwnd, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    };
    const auto apply = [hwnd](int mode) { return oneui_win32_set_window_backdrop(hwnd, mode); };
    check(!apply(3), "invalid backdrop mode");
    if (apply(-1)) {
        check(oneui_win32_set_window_appearance(hwnd, 1) != 0, "sync dark appearance on Win32");
        check(apply(1) && apply(1), "enable frosted backdrop twice");
        SendMessageW(hwnd, WM_ENTERSIZEMOVE, 0, 0);
        SendMessageW(hwnd, WM_EXITSIZEMOVE, 0, 0);
        pumpMessages();
        // Re-entering a drag before the deferred restore runs must cancel the stale restore cleanly.
        SendMessageW(hwnd, WM_ENTERSIZEMOVE, 0, 0);
        SendMessageW(hwnd, WM_EXITSIZEMOVE, 0, 0);
        SendMessageW(hwnd, WM_ENTERSIZEMOVE, 0, 0);
        pumpMessages();
        SendMessageW(hwnd, WM_EXITSIZEMOVE, 0, 0);
        pumpMessages();
        check(oneui_win32_set_window_appearance(hwnd, 0) != 0, "sync light appearance on Win32");
        check(apply(2) && apply(2), "switch to liquid glass backdrop");
        check(reinterpret_cast<UINT_PTR>(GetPropW(hwnd, L"OneUI.Backdrop.Mode")) == 2, "liquid glass diagnostics");
        check(apply(1), "switch back to frosted backdrop");
        check(reinterpret_cast<UINT_PTR>(GetPropW(hwnd, L"OneUI.Backdrop.Mode")) == 1, "frosted diagnostics");
        SendMessageW(hwnd, WM_DWMCOMPOSITIONCHANGED, 0, 0);
        const auto flags = reinterpret_cast<UINT_PTR>(GetPropW(hwnd, L"OneUI.Backdrop.Status"));
        const auto build = reinterpret_cast<UINT_PTR>(GetPropW(hwnd, L"OneUI.Backdrop.Build"));
        check(build >= 10240 && (flags & 0x40), "material restored after DWM reset");
        if (build < 22000) check(!GetPropW(hwnd, L"OneUI.Frost.Stage"), "Win10 must never activate WinRT frost");
        if (build >= 22000) {
            const bool frameGlass = usesExtendedFrame(static_cast<Kind>(flags & 15));
            check((flags & 0x30) == (frameGlass ? 0x10 : 0x20), "glass and live client alpha must not overlap");
        }
        // Disabling blur before a queued move-restore must leave blur disabled safely.
        SendMessageW(hwnd, WM_ENTERSIZEMOVE, 0, 0);
        SendMessageW(hwnd, WM_EXITSIZEMOVE, 0, 0);
        check(apply(0) && apply(0), "disable after compositor reset");
        pumpMessages();
        check(!GetPropW(hwnd, L"OneUI.Frost.Stage") && !GetPropW(hwnd, L"OneUI.Frost.Error") &&
              !GetPropW(hwnd, L"OneUI.Frost.Dpi"), "disabled releases frost and clears diagnostics");
        check(!GetPropW(hwnd, L"OneUI.Backdrop.Status") && !GetPropW(hwnd, L"OneUI.Backdrop.Mode"),
              "disable clears diagnostics");
        check(apply(2) && apply(0), "soft blur toggle");
    }
    // Fullscreen regression: borderless fullscreen must keep WS_THICKFRAME (never bare WS_POPUP
    // which promotes WGL OpenGL windows into Exclusive Direct Flip and hides the cursor on
    // external primary displays), and WM_SETCURSOR must always keep a visible OS cursor.
    window->setFullscreen(true);
    pumpMessages();
    const LONG_PTR fullscreenStyle = GetWindowLongPtrW(hwnd, GWL_STYLE);
    check((fullscreenStyle & WS_THICKFRAME) != 0,
          "borderless fullscreen must retain WS_THICKFRAME to stay in DWM composition");
    SetCursor(nullptr);
    const LRESULT setCursorResult =
        SendMessageW(hwnd, WM_SETCURSOR, reinterpret_cast<WPARAM>(hwnd), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
    check(setCursorResult == TRUE && GetCursor() != nullptr,
          "WM_SETCURSOR in fullscreen must restore a visible cursor even before layout");
    window->setFullscreen(false);
    pumpMessages();
    window->close();
    return failures != 0;
}
