#include "oneui/platform/window.h"
#include "oneui/platform/window_backdrop_win32.h"
#include "platform/win32/window_win32_backdrop.h"
#include <cstdio>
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
    auto policy = [&](DWORD build, Kind accepted, std::vector<Kind> expected) {
        std::vector<Kind> attempts;
        const auto selected = choose(build, [&](Kind kind) {
            attempts.push_back(kind);
            return kind == accepted;
        });
        check(selected == accepted && attempts == expected, "unexpected compositor fallback order");
    };
    policy(9600, Kind::None, {});
    policy(17763, Kind::Accent, {Kind::Accent});
    policy(19045, Kind::Acrylic, {Kind::Acrylic});
    policy(19045, Kind::Accent, {Kind::Acrylic, Kind::Accent});
    policy(22000, Kind::Acrylic, {Kind::Acrylic});
    policy(22000, Kind::Accent, {Kind::Acrylic, Kind::Accent});
    policy(22621, Kind::Acrylic, {Kind::Acrylic});
    policy(26100, Kind::System, {Kind::Acrylic, Kind::System});
    policy(26100, Kind::None, {Kind::Acrylic, Kind::System, Kind::Accent});

    oneui::WindowOptions options;
    options.visible = false;
    options.borderless = true;
    auto window = oneui::Window::create(options);
    window->initialize();
    auto hwnd = static_cast<HWND>(window->nativeHandle());
    const auto apply = [hwnd](int mode) { return oneui_win32_set_window_backdrop(hwnd, mode); };
    check(!apply(3), "invalid backdrop mode");
    if (apply(-1)) {
        check(apply(1) && apply(1), "enable frosted backdrop twice");
        check(apply(2) && apply(2), "switch to soft blur backdrop");
        check(apply(1), "switch back to frosted backdrop");
        SendMessageW(hwnd, WM_DWMCOMPOSITIONCHANGED, 0, 0);
        check(apply(0) && apply(0), "disable after compositor reset");
        check(apply(2) && apply(0), "soft blur toggle");
    }
    window->close();
    return failures != 0;
}
