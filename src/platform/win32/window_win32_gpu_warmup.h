#pragma once

#include <windows.h>

#include <atomic>
#include <thread>

namespace oneui::win32 {

// A window pixel format cannot be replaced when blur is enabled later.
constexpr bool supportsWindowAlpha(const PIXELFORMATDESCRIPTOR& format) noexcept {
    return format.iPixelType == PFD_TYPE_RGBA && format.cAlphaBits >= 8;
}

PIXELFORMATDESCRIPTOR openGlWindowPixelFormat() noexcept;
int chooseOpenGlWindowPixelFormat(HDC dc, PIXELFORMATDESCRIPTOR& described) noexcept;
bool nvidiaWindowDisplayOrigin(HWND window, POINT& origin);
bool warmNvidiaDriverThreadCensus(HDC dc, double* finishMs = nullptr);

// Warms the driver and a common coverage shader on its own Win32 window
// and GL context. Destruction joins the worker before SDK resources can unload.
class NvidiaOpenGlWarmup {
public:
    ~NvidiaOpenGlWarmup();
    void start(HWND window);
    bool censusReady() const noexcept;

private:
    std::atomic_bool censusReady_{false};
    std::thread worker_;
};

} // namespace oneui::win32
