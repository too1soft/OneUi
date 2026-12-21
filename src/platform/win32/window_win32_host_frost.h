#pragma once

#include <windows.h>
#include <memory>

namespace oneui::win32 {
namespace frost {
// D2D's standard deviation is measured in composition pixels. Match the
// apparent spread in logical pixels when dragging between monitors.
constexpr float sigmaForDpi(UINT dpi) {
    // Creamy frosted glass blur that lets desktop color and silhouettes glow
    // through without collapsing into a flat uniform grey slab.
    return 18.0f * (dpi < 96 ? 96 : dpi > 384 ? 384 : dpi) / 96.0f;
}
constexpr float liquidGlassSigmaForDpi(UINT dpi) {
    // Crisp optical liquid glass blur paired with vibrancy saturation so
    // desktop colors and light refract clearly through the glass surface.
    return 10.0f * (dpi < 96 ? 96 : dpi > 384 ? 384 : dpi) / 96.0f;
}
constexpr bool eligible(bool requested, bool remote, bool highContrast, bool transparency) {
    return requested && !remote && !highContrast && transparency;
}
}

class HostFrost {
public:
    HostFrost() noexcept;
    ~HostFrost();
    HostFrost(const HostFrost&) = delete;
    HostFrost& operator=(const HostFrost&) = delete;
    void configure(HWND host, int mode, bool squareCorners = false) noexcept;
    void reposition(HWND host, bool squareCorners = false, bool skipCloakCheck = false) noexcept;
    void hide() noexcept;
    bool ready() const noexcept;
    bool visible() const noexcept;
    bool zOrderDeferred() const noexcept;
private:
    struct Surface;
    std::unique_ptr<Surface> surface_;
    bool updating_ = false;
    bool zOrderDeferred_ = false;
};
} // namespace oneui::win32
