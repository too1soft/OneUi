#pragma once

#include <windows.h>
#include <memory>

namespace oneui::win32 {
namespace frost {
// D2D's standard deviation is measured in composition pixels. Match the
// apparent spread in logical pixels when dragging between monitors.
constexpr float sigmaForDpi(UINT dpi) {
    // A 28.5 px sigma combined with the live soft backdrop gives a ~75 px
    // 10%-90% edge spread on the 96 DPI calibration pattern.
    return 28.5f * (dpi < 96 ? 96 : dpi > 384 ? 384 : dpi) / 96.0f;
}
constexpr float liquidGlassSigmaForDpi(UINT dpi) {
    // Crisper optical blur paired with vibrancy saturation so desktop colors
    // glow through like optical glass instead of turning flat matte grey.
    return 16.0f * (dpi < 96 ? 96 : dpi > 384 ? 384 : dpi) / 96.0f;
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
    void reposition(HWND host, bool squareCorners = false) noexcept;
    void hide() noexcept;
    bool visible() const noexcept;
private:
    struct Surface;
    std::unique_ptr<Surface> surface_;
    bool updating_ = false;
};
} // namespace oneui::win32
