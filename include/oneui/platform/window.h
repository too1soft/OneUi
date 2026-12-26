#pragma once

#include "oneui/clipboard.h"
#include "oneui/export.h"
#include "oneui/geometry.h"
#include "oneui/widget.h"
#include "oneui/native_menu.h"
#include "oneui/platform/window_state.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace oneui {

using NativeWindowHandle = void*;

enum class WindowBackend : unsigned int { Unknown = 0, Win32 = 1, Cocoa = 2, X11 = 3, Wayland = 4 };
enum WindowCapability : unsigned int {
    WindowCapabilityClipboard = 1u << 0,
    WindowCapabilityIme = 1u << 1,
    WindowCapabilityPlacement = 1u << 2,
    WindowCapabilityActivation = 1u << 3,
    WindowCapabilityTopmost = 1u << 4,
    WindowCapabilityTray = 1u << 5,
    WindowCapabilityNativeDialogs = 1u << 6,
    WindowCapabilityFileDrop = 1u << 7,
    WindowCapabilityMenuBar = 1u << 8,
    // Guaranteed native hover tooltip, not merely an indicator title.
    WindowCapabilityTrayTooltip = 1u << 9
};

enum class RenderBackend { Unknown, Software, OpenGL, Metal };
// UI-thread snapshot. Counters are cumulative CPU wall times, not GPU timestamps.
// Unknown means no render surface has been established (or backend unsupported).
struct RendererInfo {
    RenderBackend backend = RenderBackend::Unknown;
    std::string device;
    std::string reason = "not-initialized";
    bool vsync = false;
    std::uint64_t backendChanges = 0;
    std::uint64_t paints = 0;
    double paintMs = 0;
    double contentMs = 0;
    double submitMs = 0;
    double blitMs = 0;
};

// Diagnostic cache accounting, not total process memory or total GPU residency.
// GPU cache includes resources in use; retainedSurfaceBytes may overlap it.
struct RendererMemoryInfo {
    // These Skia CPU caches are shared by the process, not owned by this window.
    bool cpuCachesAvailable = false;
    bool gpuCacheAvailable = false;
    std::uint64_t cpuFontCacheBytes = 0, cpuResourceCacheBytes = 0;
    std::uint64_t gpuCacheBytes = 0, gpuPurgeableBytes = 0, gpuCacheLimitBytes = 0;
    std::uint64_t gpuResourceCount = 0, retainedSurfaceBytes = 0;
};

struct WindowOptions {
    std::wstring title;
    int width = 1280;
    int height = 800;
    bool visible = false;
    bool borderless = false;
    bool fullscreen = false;
    bool topmost = false;
    bool resizable = true;
};

// Round-trippable native window state for application persistence. Bounds are
// the restored outer frame in platform screen coordinates, not client layout
// units. Callers should treat them as opaque persistence values and let OneUI
// validate visibility when restoring them.
struct WindowPlacement {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    bool maximized = false;
};

class ONEUI_API Window {
    friend class ModalSession;
public:
    using RawKeyHandler = std::function<bool(const KeyEvent&)>;
    using ClientSizeChangedHandler = std::function<void(Size)>;
    using ActivationChangedHandler = std::function<void(bool)>;
    using FileDropHandler = std::function<void(std::vector<std::wstring>, Point)>;

    Window();
    virtual ~Window();
    Window(const Window&)=delete;
    Window& operator=(const Window&)=delete;
    virtual WindowState state() const;
    virtual bool hide() { return false; }
    virtual bool restore() { return false; }
    virtual bool maximize() { return false; }
    virtual bool setTopmost(bool) { return false; }
    virtual bool setResizable(bool) { return false; }
    virtual bool setClientSize(Size) { return false; }
    virtual bool setMaximumClientSize(Size) { return false; }
    virtual bool setOwner(Window*) { return false; }
    virtual bool setInputEnabled(bool) { return false; }
    // Independent subscriptions let applications observe lifecycle without
    // replacing existing activation/size/close-policy callbacks.
    using EventSubscription=std::shared_ptr<void>;
    EventSubscription observeState(std::function<void(const WindowState&)> callback);
    EventSubscription observeClosed(std::function<void()> callback);
    bool closed() const;
    // Application close policy is independent of legacy window callbacks.
    EventSubscription interceptCloseRequest(std::function<bool(bool)> callback);
    CommandScope& commands() { return commands_; }
    CommandResult queryCommand(const std::string& id) const {
        return oneui::queryCommand(commandRoot_.lock(), const_cast<CommandScope*>(&commands_), id);
    }
    CommandResult executeCommand(const std::string& id) {
        return oneui::executeCommand(commandRoot_.lock(), &commands_, id);
    }
    bool dispatchCommandKey(const KeyEvent& event, const std::string& logicalKey = {}) {
        return oneui::dispatchCommandKey(commandRoot_.lock(), &commands_, event, logicalKey);
    }

    virtual WindowBackend backend() const { return WindowBackend::Unknown; }
    // Runtime capabilities, including compositor/input-method availability.
    virtual unsigned int capabilities() const { return 0; }

    static std::unique_ptr<Window> create(std::wstring title, int width, int height);
    static std::unique_ptr<Window> create(WindowOptions options);

    virtual void setContent(std::shared_ptr<Widget> widget) = 0;
    // Additional application content zoom, independent of monitor DPI.
    virtual void setContentScale(float scale) { (void)scale; }
    // Establishes the focus path from the window root to a descendant widget.
    // Returns false when the widget is not part of the active tree.
    virtual bool requestFocus(Widget* widget, bool focusVisible = true) {
        (void)widget;
        (void)focusVisible;
        return false;
    }
    // End source-window pointer/IME interaction before a subtree crosses native
    // hosts. This cancels preedit (never commits it into a different editor).
    virtual bool prepareContentTransfer(Widget* subtree) {
        if (!subtree || closed()) return false;
        subtree->setTextComposition({}, 0);
        subtree->clearInteractionState();
        return true;
    }
    // Runs before focused-widget key routing. Returning true consumes the key
    // event, which lets applications implement global shortcuts without
    // duplicating platform message hooks or intercepting IME text input.
    virtual void setRawKeyHandler(RawKeyHandler handler) { (void)handler; }
    // Delivers coalesced logical client-size updates on the UI thread. Backends
    // should avoid invoking this once per native resize message when several
    // messages can be represented by the latest size in one frame.
    virtual void setClientSizeChangedHandler(ClientSizeChangedHandler handler) {
        (void)handler;
    }
    // Reports native top-level activation changes on the owning UI thread.
    // This is intentionally separate from widget focus: opening a modal window,
    // minimizing, or switching applications deactivates the window even when the
    // focused widget remains unchanged.
    virtual void setActivationChangedHandler(ActivationChangedHandler handler) {
        (void)handler;
    }
    // Delivers an owned list of native filesystem paths and the logical
    // client-space drop point on the UI thread. Backends that expose this
    // capability must stop accepting drops when the handler is cleared.
    virtual void setFileDropHandler(FileDropHandler handler) { (void)handler; }
    // Constrains the logical client area while preserving native resize and DPI
    // behavior. A non-positive axis removes that axis constraint.
    virtual void setMinimumClientSize(Size size) { (void)size; }
    // Sets the application font used whenever controls request the default
    // UI family. An empty value restores the platform default. The value is
    // owned by the window and takes effect on the next paint.
    virtual void setDefaultFontFamily(std::wstring family) { (void)family; }
    // Creates the native handle on the calling UI thread without showing it.
    virtual void initialize() = 0;
    virtual void show() = 0;
    // Positions the existing native window in the work area of the monitor the
    // user is currently interacting with. Backends without this concept return
    // false and leave placement unchanged.
    virtual bool centerOnActiveMonitor() { return false; }
    // Shows the window with a short platform-native opacity transition. The
    // default preserves ordinary show semantics.
    virtual void showWithFade(unsigned int durationMs) { (void)durationMs; show(); }
    // Mirrors the operating system's client-area animation preference.
    virtual bool clientAreaAnimationsEnabled() const { return true; }
    // Restores a minimized window when needed and requests foreground attention.
    // Platforms without a foreground concept retain the regular show behavior.
    virtual void activate() { show(); }
    virtual int run() = 0;
    virtual void close() = 0;
    // Requests application policy handling before the window is closed. The
    // default is immediate close for backends without a policy-capable native
    // window message; desktop backends should override this entry point.
    virtual void requestClose() { close(); }
    virtual void minimize() = 0;
    virtual void requestRedraw() = 0;
    // Commits pending layout before diagnostics inspect widget geometry.
    // Backends should perform the same synchronous layout/paint pass used by
    // presentation so snapshots never expose stale frames after tree changes.
    virtual void prepareLayoutSnapshot() { requestRedraw(); }
    // Implemented in test/preview builds only; otherwise returns false. Keep the
    // declaration unconditional so build options never change the C++ vtable.
    virtual bool captureFramePng(const std::wstring& path) {
        (void)path;
        return false;
    }
    // Returns false when the window no longer accepts UI work.
    virtual bool post(std::function<void()> callback) = 0;
    virtual void requestAnimationFrame(std::function<void(double nowMs)> callback) = 0;
    virtual NativeWindowHandle nativeHandle() const = 0;
    // Logical client size in OneUI device-independent pixels.
    virtual Size clientSize() const = 0;
    // Physical backing/presentation size in platform pixels.
    virtual Size clientPixelSize() const = 0;
    // Physical pixels per OneUI logical pixel for the current window.
    virtual float dpiScale() const = 0;
    virtual void setTitle(std::wstring title) = 0;
    virtual void setFullscreen(bool enabled) = 0;
    virtual bool isFullscreen() const = 0;
    virtual void setBorderless(bool enabled) = 0;
    virtual void toggleMaximize() = 0;
    virtual bool getWindowPlacement(WindowPlacement& placement) const {
        (void)placement;
        return false;
    }
    virtual bool setWindowPlacement(const WindowPlacement& placement) {
        (void)placement;
        return false;
    }
    // 配置无边框窗口的拖拽命中区（逻辑像素）：标题栏高度 + 右侧不可拖拽预留宽（留给窗口按钮/账号按钮）。
    // 默认空实现，仅需拖拽命中的后端（Win32）覆盖。
    virtual void setTitleBarDragMetrics(float titleBarHeight, float reservedButtonWidth) {
        (void)titleBarHeight;
        (void)reservedButtonWidth;
    }
    // 配置标题栏中间的客户区命中范围（逻辑像素）。该范围优先于 caption 拖拽，
    // 用于承载搜索框、标签页等可交互附件；任一参数为负数时恢复整段标题栏拖拽。
    virtual void setTitleBarInteractiveInsets(float leadingWidth, float trailingWidth) {
        (void)leadingWidth;
        (void)trailingWidth;
    }
    // 设置窗口整体圆角半径（逻辑像素，0 = 直角）。默认空实现，Win32 覆盖。
    virtual void setCornerRadius(float radiusLogical) { (void)radiusLogical; }
    // 开启后，点击关闭改为隐藏到托盘（而非退出）。Win32 会同步创建可恢复窗口的
    // 托盘入口；若系统无法创建入口则保留可见窗口，避免产生不可恢复的隐藏窗口。
    virtual void setCloseToTray(bool closeToTray) { (void)closeToTray; }
    virtual bool trayIconVisible() const { return false; }
    // Explicit window-owned tray; independent of the close preference. Legacy
    // setCloseToTray callers retain their implicit tray behaviour.
    virtual bool setTrayEnabled(bool enabled) { (void)enabled; return false; }
    virtual bool setTrayMenu(const std::vector<TrayMenuItem>& items) { (void)items; return false; }
    // Menu/icon operations and callbacks belong to the owning UI thread.
    virtual bool setTrayIcon(const TrayIcon& icon) { (void)icon; return false; }
    // macOS: system menu bar; Windows/Linux: a menu bar inside the client area.
    virtual bool setMenuBar(const std::vector<NativeMenuItem>& items) { (void)items; return false; }
    virtual void setOnMenuAction(std::function<void(int)> callback) { (void)callback; }
    virtual bool setTrayTooltip(const std::wstring& text) { (void)text; return false; }
    virtual void setOnTrayAction(std::function<void(int)> callback) { (void)callback; }
    virtual bool notifyTray(const std::wstring& title, const std::wstring& message) {
        (void)title; (void)message; return false;
    }
    virtual void setOnCloseRequested(std::function<void(bool)> callback) { (void)callback; }
    // Query on the owning UI thread. Default preserves other backend behavior.
    virtual RendererInfo rendererInfo() const { return {}; }
    // Opt-in developer instrumentation. UI-thread only; unsupported platforms
    // return false. No polling timer or automatic repaint is introduced.
    virtual bool setDeveloperTools(DeveloperOptions options) { (void)options; return false; }
    bool enableDeveloperTools() { return setDeveloperTools({}); }
    virtual DeveloperSnapshot developerSnapshot() const { return {}; }
    virtual bool exportDeveloperReport(const std::wstring& path) const { (void)path; return false; }
    // Query on the owning UI thread. Separate opt-in cache query; unavailable
    // backends return false availability flags, not a measured zero usage.
    virtual RendererMemoryInfo rendererMemoryInfo() const { return {}; }
    // Captures the composed client surface in physical pixels as opaque RGBA8888
    // on the owning UI thread without invoking OS screen capture permissions.
    virtual bool captureClientRgba(
        std::vector<std::uint8_t>& rgba,
        std::uint32_t& width,
        std::uint32_t& height) {
        (void)rgba;
        (void)width;
        (void)height;
        return false;
    }
protected:
    void queueStateChange();
    bool dispatchCloseRequest(bool forced=false);
    void publishState();
    void publishClosed();
    void setCommandRoot(const std::shared_ptr<Widget>& root) { commandRoot_ = root; }
private:
    struct Events;
    std::shared_ptr<Events> events_;
    CommandScope commands_;
    std::weak_ptr<Widget> commandRoot_;
};

// 托盘图标回调消息（Shell_NotifyIcon 的 uCallbackMessage）：托盘在窗口 HWND 上注册，
// 事件会投递到窗口过程，故 capi 与 Win32Window 需共用同一常量。WM_APP = 0x8000。
inline constexpr unsigned int kTrayCallbackMessage = 0x8000u + 0x21u;
// 托盘右键菜单命令 ID。
inline constexpr unsigned int kTrayCommandShow = 0xE001u;
inline constexpr unsigned int kTrayCommandExit = 0xE002u;

class ONEUI_API SystemClipboard final : public Clipboard {
public:
    void setText(std::wstring text) override;
    std::wstring text() const override;
};

} // namespace oneui
