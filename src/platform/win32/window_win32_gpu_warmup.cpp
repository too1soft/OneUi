#include "window_win32_gpu_warmup.h"

#include "gl_flush_trace_win32.h"
#include "internal/scroll_trace.h"
#include "platform/shared/skia_gl_setup.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkSurface.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"
#include "include/gpu/ganesh/gl/GrGLDirectContext.h"

#include <GL/gl.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <exception>
#include <memory>
#include <system_error>

namespace oneui::win32 {
namespace {

constexpr wchar_t kStartupWindowClass[] = L"OneUI.NvidiaOpenGlWarmup";
std::atomic_bool startupClaimed{false};

bool nvidiaDisplayOrigin(HWND window, POINT& origin) {
    MONITORINFOEXW monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
        return false;
    }
    for (DWORD index = 0;; ++index) {
        DISPLAY_DEVICEW display{};
        display.cb = sizeof(display);
        if (!EnumDisplayDevicesW(nullptr, index, &display, 0)) return false;
        if (std::wcscmp(display.DeviceName, monitor.szDevice) == 0) {
            origin = {monitor.rcMonitor.left, monitor.rcMonitor.top};
            return std::wcsstr(display.DeviceID, L"VEN_10DE") != nullptr;
        }
    }
}

template <typename Action>
bool traceCensusStep(bool trace, const char* phase, const Action& action) {
    if (!trace) return action();
    const double started = internal::scrollTraceNowMs();
    ULONG64 before = 0;
    ULONG64 after = 0;
    const BOOL counted = QueryThreadCycleTime(GetCurrentThread(), &before);
    const bool success = action();
    const BOOL measured = QueryThreadCycleTime(GetCurrentThread(), &after);
    internal::writeScrollTrace(internal::ScrollTraceEvent{
        "win32", phase, 0, 0, 0, 0, 0, 0, 0, internal::scrollTraceNowMs() - started,
        success ? 1.0 : 0.0, counted && measured ? static_cast<double>(after - before) : 0.0});
    return success;
}

struct CensusFenceFunctions {
    struct Sync;
    using Create = Sync* (APIENTRY*)(GLenum, GLbitfield);
    using Wait = GLenum (APIENTRY*)(Sync*, GLbitfield, std::uint64_t);
    using Delete = void (APIENTRY*)(Sync*);
    Create create = nullptr;
    Wait wait = nullptr;
    Delete destroy = nullptr;
};

template <typename Function>
Function resolveCensusFunction(bool tracing, const char* phase, const char* name) {
    Function result = nullptr;
    traceCensusStep(tracing, phase, [&] {
        const auto address = wglGetProcAddress(name);
        const auto value = reinterpret_cast<std::uintptr_t>(address);
        if (value > 3 && value != static_cast<std::uintptr_t>(-1)) {
            result = reinterpret_cast<Function>(address);
        }
        return result != nullptr;
    });
    return result;
}

CensusFenceFunctions resolveCensusFence(bool tracing) {
    return {
        resolveCensusFunction<CensusFenceFunctions::Create>(tracing, "wgl_census_lookup_fence", "glFenceSync"),
        resolveCensusFunction<CensusFenceFunctions::Wait>(tracing, "wgl_census_lookup_wait", "glClientWaitSync"),
        resolveCensusFunction<CensusFenceFunctions::Delete>(tracing, "wgl_census_lookup_delete", "glDeleteSync"),
    };
}

bool finishCensusWithFence(bool tracing, const CensusFenceFunctions& functions) {
    if (!functions.create || !functions.wait || !functions.destroy) return false;
    constexpr GLenum commandsComplete = 0x9117;
    constexpr GLenum alreadySignaled = 0x911A;
    constexpr GLenum timeoutExpired = 0x911B;
    constexpr GLenum conditionSatisfied = 0x911C;
    std::unique_ptr<CensusFenceFunctions::Sync, CensusFenceFunctions::Delete> fence{nullptr, functions.destroy};
    if (!traceCensusStep(tracing, "wgl_census_fence_create", [&] {
        fence.reset(functions.create(commandsComplete, 0));
        return bool(fence);
    })) return false;
    traceCensusStep(tracing, "wgl_census_fence_flush", [] {
        glFlush();
        return true;
    });
    return traceCensusStep(tracing, "wgl_census_fence_wait", [&] {
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        do {
            const auto status = functions.wait(fence.get(), 0, 0);
            if (status == alreadySignaled || status == conditionSatisfied) return true;
            if (status != timeoutExpired) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (std::chrono::steady_clock::now() < until);
        return false;
    });
}

enum class CensusDiagnostic { Finish, LookupAfterThread, LookupBeforeThread, OmitThread };

CensusDiagnostic censusDiagnostic() {
    static const auto mode = [] {
        wchar_t value[2]{};
        if (GetEnvironmentVariableW(L"ONEUI_WIN32_GL_CENSUS_DIAGNOSTIC", value, 2) != 1)
            return CensusDiagnostic::Finish;
        if (value[0] == L'1') return CensusDiagnostic::LookupAfterThread;
        if (value[0] == L'2') return CensusDiagnostic::LookupBeforeThread;
        if (value[0] == L'3') return CensusDiagnostic::OmitThread;
        return CensusDiagnostic::Finish;
    }();
    return mode;
}

struct StartupSurface {
    HINSTANCE instance = GetModuleHandleW(nullptr);
    ATOM windowClass = 0;
    HWND window = nullptr;
    HDC dc = nullptr;
    HGLRC context = nullptr;

    ~StartupSurface() {
        if (context) {
            if (wglGetCurrentContext() == context) wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(context);
        }
        if (dc) ReleaseDC(window, dc);
        if (window) DestroyWindow(window);
        if (windowClass) UnregisterClassW(kStartupWindowClass, instance);
    }

    bool open(POINT origin) {
        WNDCLASSW options{};
        options.style = CS_OWNDC;
        options.lpfnWndProc = DefWindowProcW;
        options.hInstance = instance;
        options.lpszClassName = kStartupWindowClass;
        windowClass = RegisterClassW(&options);
        if (!windowClass) return false;
        window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kStartupWindowClass, L"",
            WS_POPUP, origin.x, origin.y, 32, 32, nullptr, nullptr, instance, nullptr);
        if (!window) return false;
        dc = GetDC(window);
        if (!dc) return false;
        const auto format = openGlWindowPixelFormat();
        const int pixelFormat = ChoosePixelFormat(dc, &format);
        if (!pixelFormat || !SetPixelFormat(dc, pixelFormat, &format)) return false;
        context = wglCreateContext(dc);
        return context && wglMakeCurrent(dc, context);
    }
};

bool warmColorQuadProgram() {
    auto* cache = rendering::shaderCache();
    if (!cache) return false;

    GrContextOptions options;
    options.fPersistentCache = cache;
    auto context = GrDirectContexts::MakeGL(
        internal::makeWin32GaneshGlInterface(internal::win32GlNvidiaVendor()), options);
    if (!context) return false;
    auto surface = SkSurfaces::RenderTarget(context.get(), skgpu::Budgeted::kYes,
        SkImageInfo::Make(32, 32, kBGRA_8888_SkColorType, kPremul_SkAlphaType),
        0, kTopLeft_GrSurfaceOrigin, nullptr);
    if (!surface) return false;

    // Fractional fill edges exercise the coverage program used by the
    // regular window canvas at fractional layout positions.
    auto* canvas = surface->getCanvas();
    canvas->clear(SK_ColorTRANSPARENT);
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(SkColorSetARGB(200, 110, 160, 200));
    canvas->drawRect(SkRect::MakeLTRB(2.25f, 3.5f, 16.75f, 21.25f), paint);
    context->flush();
    return context->submit(GrSyncCpu::kNo);
}

void warmColorQuadInBackground(bool trace) {
    const double started = trace ? internal::scrollTraceNowMs() : 0.0;
    bool warmed = false;
    try {
        warmed = warmColorQuadProgram();
    } catch (const std::exception&) {
        // Cache or scratch-surface failures cannot affect the live window.
    }
    if (trace) {
        internal::writeScrollTrace(internal::ScrollTraceEvent{
            "win32", "gpu_color_quad_warmup", 0, 0, 0, 0, 0, 0, 0,
            internal::scrollTraceNowMs() - started, warmed ? 1.0 : 0.0, 0});
    }
}

} // namespace

bool nvidiaWindowDisplayOrigin(HWND window, POINT& origin) {
    return nvidiaDisplayOrigin(window, origin);
}

bool warmNvidiaDriverThreadCensus(HDC dc, double* finishMs) {
    const bool tracing = internal::scrollTraceEnabled();
    const auto diagnostic = censusDiagnostic();
    if (!traceCensusStep(tracing, "wgl_census_vendor", internal::win32GlNvidiaVendor)) return false;
    if (!traceCensusStep(tracing, "wgl_census_swaps", [dc] {
        for (int i = 0; i < 2; ++i) {
            glClear(GL_COLOR_BUFFER_BIT);
            if (!SwapBuffers(dc)) return false;
        }
        return true;
    })) return false;
    auto fence = diagnostic == CensusDiagnostic::LookupBeforeThread
        ? resolveCensusFence(tracing) : CensusFenceFunctions{};
    // Let the driver observe the scratch context before starting the thread
    // that triggers process-wide enumeration. Finish on the worker context.
    if (diagnostic == CensusDiagnostic::OmitThread) {
        traceCensusStep(tracing, "wgl_census_thread_omitted", [] { return true; });
    } else if (!traceCensusStep(tracing, "wgl_census_thread", [] {
        try {
            std::thread([] {}).join();
        } catch (const std::system_error&) {
            return false;
        }
        return true;
    })) return false;
    return traceCensusStep(tracing, "wgl_census_finish", [&] {
        using Clock = std::chrono::steady_clock;
        const auto started = finishMs ? Clock::now() : Clock::time_point{};
        if (diagnostic == CensusDiagnostic::LookupAfterThread) fence = resolveCensusFence(tracing);
        if (!finishCensusWithFence(tracing, fence)) glFinish();
        if (finishMs) *finishMs = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
        return true;
    });
}

PIXELFORMATDESCRIPTOR openGlWindowPixelFormat() noexcept {
    PIXELFORMATDESCRIPTOR format{};
    format.nSize = sizeof(format);
    format.nVersion = 1;
    format.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER | PFD_SUPPORT_COMPOSITION;
    format.iPixelType = PFD_TYPE_RGBA;
    format.cColorBits = 32;
    format.cAlphaBits = 8; // DWM consumes premultiplied alpha for transparent window backdrops.
    format.iLayerType = PFD_MAIN_PLANE;
    return format;
}

int chooseOpenGlWindowPixelFormat(HDC dc, PIXELFORMATDESCRIPTOR& described) noexcept {
    described = {};
    if (!dc) return 0;
    const auto requested = openGlWindowPixelFormat();
    const int initial = ChoosePixelFormat(dc, &requested);
    if (initial && DescribePixelFormat(dc, initial, sizeof(described), &described) &&
        !(described.dwFlags & PFD_GENERIC_FORMAT) &&
        (described.dwFlags & PFD_SUPPORT_COMPOSITION) &&
        supportsWindowAlpha(described)) {
        return initial;
    }
    // Some Intel/AMD OpenGL ICDs return a 0-alpha or non-composition format from
    // ChoosePixelFormat, which forces DWM to composite the window opaquely even
    // when Win11/Win10 backdrop blur is enabled. Prefer PFD_SUPPORT_COMPOSITION
    // + 8-bit alpha, falling back to 8-bit alpha without the flag if unavailable.
    const int count = DescribePixelFormat(dc, 1, sizeof(PIXELFORMATDESCRIPTOR), nullptr);
    constexpr DWORD kRequiredFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    int best = 0;
    PIXELFORMATDESCRIPTOR bestDesc{};
    for (int i = 1; i <= count; ++i) {
        PIXELFORMATDESCRIPTOR candidate{};
        if (!DescribePixelFormat(dc, i, sizeof(candidate), &candidate)) continue;
        if ((candidate.dwFlags & kRequiredFlags) != kRequiredFlags) continue;
        if (candidate.dwFlags & PFD_GENERIC_FORMAT) continue;
        if (candidate.iPixelType != PFD_TYPE_RGBA || candidate.iLayerType != PFD_MAIN_PLANE) continue;
        if (candidate.cColorBits < 24 || !supportsWindowAlpha(candidate)) continue;
        const bool candComp = (candidate.dwFlags & PFD_SUPPORT_COMPOSITION) != 0;
        const bool bestComp = best && (bestDesc.dwFlags & PFD_SUPPORT_COMPOSITION) != 0;
        const bool better = !best
            || (candComp && !bestComp)
            || (candComp == bestComp && candidate.cDepthBits == 0 && bestDesc.cDepthBits != 0);
        if (better) {
            best = i;
            bestDesc = candidate;
            if (candComp && candidate.cDepthBits == 0 && candidate.cStencilBits == 0) break;
        }
    }
    if (best) {
        described = bestDesc;
        return best;
    }
    // Never lock a window to an opaque format. Keep the existing software
    // presenter when the ICD offers no usable alpha channel.
    described = {};
    return 0;
}

NvidiaOpenGlWarmup::~NvidiaOpenGlWarmup() {
    if (worker_.joinable()) worker_.join();
}

bool NvidiaOpenGlWarmup::censusReady() const noexcept {
    return censusReady_.load(std::memory_order_relaxed);
}

void NvidiaOpenGlWarmup::start(HWND window) {
    if (startupClaimed.load(std::memory_order_relaxed)) return;
    POINT origin{};
    if (!nvidiaDisplayOrigin(window, origin)) return;
    if (startupClaimed.exchange(true, std::memory_order_relaxed)) return;
    try {
        worker_ = std::thread([this, origin] {
            const bool trace = internal::scrollTraceEnabled();
            const double started = trace ? internal::scrollTraceNowMs() : 0.0;
            StartupSurface surface;
            const bool warmed = surface.open(origin) && warmNvidiaDriverThreadCensus(surface.dc);
            censusReady_.store(warmed, std::memory_order_relaxed);
            if (trace) {
                internal::writeScrollTrace(internal::ScrollTraceEvent{
                    "win32", "gpu_startup_warmup", 0, 0, 0, 0, 0, 0, 0,
                    internal::scrollTraceNowMs() - started, warmed ? 1.0 : 0.0, 0});
            }
            if (warmed) warmColorQuadInBackground(trace);
        });
    } catch (const std::system_error&) {
        startupClaimed.store(false, std::memory_order_relaxed);
    }
}

} // namespace oneui::win32
