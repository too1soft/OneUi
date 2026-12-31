#include "window_operations_macos.h"
#include "window_backdrop_macos.h"
#include "oneui/platform/window_backdrop_macos.h"
#include "application_events_macos.h"
#include "dock_drag_macos.h"
#include "include/core/SkFontMgr.h"
#include "include/ports/SkFontMgr_mac_ct.h"
#include "internal/unicode.h"
#include "oneui/platform/monitor.h"
#include "platform/shared/desktop_window.h"
#include "platform/shared/key_mapping.h"
#include "platform/shared/skia_canvas.h"
#include "platform/shared/text_input.h"
#include "platform/shared/window_fit.h"
#import <Cocoa/Cocoa.h>
#include <algorithm>
#include <atomic>
#include <stdexcept>

namespace oneui::macos {
class CocoaWindow;
}
@interface OneUiNativeWindow : NSWindow
@end
@implementation OneUiNativeWindow
- (BOOL)canBecomeKeyWindow {
    return YES;
}
- (BOOL)canBecomeMainWindow {
    return YES;
}
@end
@interface OneUiNativeView : NSView <NSTextInputClient, NSDraggingDestination>
@property(nonatomic, assign) oneui::macos::CocoaWindow *owner;
@property(nonatomic, copy) NSString *preedit;
@property(nonatomic) NSRange compositionReplacement;
@property(nonatomic) NSRange compositionSelection;
@property(nonatomic, assign) const void* compositionIdentity;
@property(nonatomic) uint64_t compositionSession;
@property(nonatomic, strong) NSTrackingArea *tracking;
- (void)clearMarkedText;
- (void)cancelComposition;
- (void)syncTextInput;
@end
@interface OneUiNativeDelegate : NSObject <NSWindowDelegate>
@property(nonatomic, assign) oneui::macos::CocoaWindow *owner;
@end
// Dock reopen events and the default application menu's Quit item.
@interface OneUiApplicationActions : NSObject
- (void)handleReopen:(NSAppleEventDescriptor *)event reply:(NSAppleEventDescriptor *)reply;
- (void)quit:(id)sender;
@end

namespace oneui::macos {
static std::vector<CocoaWindow *> windows;
static constexpr NSInteger wakeTag = 0x4f4e4555; // ONEU
static bool isWakeEvent(NSEvent* event) {
    return event.type == NSEventTypeApplicationDefined && event.subtype == 0 && event.data1 == wakeTag;
}

// A trackpad can send several samples during one paint. Retarget the motion
// with each sample in order before drawing again. Never search past a click,
// key, or other event, and give rendering a turn even under sustained input.
static void dispatchInputBatch(NSEvent* event) {
    constexpr int maxEvents = 16;
    const double deadline = platform::DesktopWindow::nowMs() + 3.0;
    for (int count = 1; event; ++count) {
        const bool wake = isWakeEvent(event);
        const bool wheel = event.type == NSEventTypeScrollWheel;
        if (!wake) [NSApp sendEvent:event];
        if ((!wake && !wheel) || windows.empty() || count >= maxEvents ||
            platform::DesktopWindow::nowMs() >= deadline) return;

        NSEvent* next = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:nil
                                             inMode:NSDefaultRunLoopMode dequeue:NO];
        if (!next || (next.type != NSEventTypeScrollWheel && !isWakeEvent(next))) return;
        event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:nil
                                      inMode:NSDefaultRunLoopMode dequeue:YES];
    }
}

static NSString *nativeText(std::wstring_view value) {
    const auto utf8 = unicode::toUtf8(value);
    return [[NSString alloc] initWithBytes:utf8.data() length:utf8.size() encoding:NSUTF8StringEncoding];
}
static std::wstring wideText(NSString *value) {
    if (!value)
        return {};
    NSData *data = [value dataUsingEncoding:NSUTF8StringEncoding];
    return unicode::fromUtf8({static_cast<const char *>(data.bytes), data.length});
}
static unsigned int virtualKey(NSEvent *event) {
    switch (event.keyCode) {
    case 36:
    case 76:
        return 13;
    case 48:
        return 9;
    case 49:
        return 32;
    case 51:
        return 8;
    case 53:
        return 27;
    case 117:
        return 46;
    case 123:
        return 37;
    case 124:
        return 39;
    case 125:
        return 40;
    case 126:
        return 38;
    case 115:
        return 36;
    case 119:
        return 35;
    case 116:
        return 33;
    case 121:
        return 34;
    case 122:
        return 112;
    case 120:
        return 113;
    case 56:
    case 60:
        return 16;
    case 59:
    case 62:
        return 17;
    case 58:
    case 61:
        return 18;
    case 55:
        return 91;
    case 54:
        return 92;
    case 57:
        return 20;
    // Map ANSI top-row digits directly by hardware keyCode so Shift+1..0
    // (!@#$%^&*()) never depend on charactersIgnoringModifiers (which still
    // applies Shift on AppKit) and never collide with VK_LEFT/VK_UP/VK_DOWN.
    case 18:
        return '1';
    case 19:
        return '2';
    case 20:
        return '3';
    case 21:
        return '4';
    case 23:
        return '5';
    case 22:
        return '6';
    case 26:
        return '7';
    case 28:
        return '8';
    case 25:
        return '9';
    case 29:
        return '0';
    // Map ANSI keypad digits and operators to Windows VK_NUMPAD0..VK_DIVIDE
    // (0x60..0x6F) so Ctrl+Keypad6 never collides with top-row '6' (Ctrl-^).
    case 82:
        return 0x60;
    case 83:
        return 0x61;
    case 84:
        return 0x62;
    case 85:
        return 0x63;
    case 86:
        return 0x64;
    case 87:
        return 0x65;
    case 88:
        return 0x66;
    case 89:
        return 0x67;
    case 91:
        return 0x68;
    case 92:
        return 0x69;
    case 67:
        return 0x6A;
    case 69:
        return 0x6B;
    case 78:
        return 0x6D;
    case 65:
        return 0x6E;
    case 75:
        return 0x6F;
    default:
        break;
    }
    // Fn and other flagsChanged events do not provide key-event characters.
    if (event.type != NSEventTypeKeyDown && event.type != NSEventTypeKeyUp)
        return 0;
    NSString *chars = event.charactersIgnoringModifiers.uppercaseString;
    if (!chars.length)
        return 0;
    const auto ch = [chars characterAtIndex:0];
    if (ch >= NSF1FunctionKey && ch <= NSF35FunctionKey)
        return 112 + ch - NSF1FunctionKey;
    return platform::asciiVirtualKey(ch);
}
class CocoaWindow final : public platform::DesktopWindow {
  public:
    explicit CocoaWindow(WindowOptions options) : DesktopWindow(std::move(options)) {
        if (![NSThread isMainThread])
            throw std::logic_error("Cocoa windows require the process main thread");
    }
    ~CocoaWindow() override { setCloseToTray(false); close(); }
    WindowBackend backend() const override { return WindowBackend::Cocoa; }
    unsigned int capabilities() const override {
        return WindowCapabilityClipboard | WindowCapabilityIme | WindowCapabilityPlacement |
               WindowCapabilityActivation | WindowCapabilityTopmost | WindowCapabilityFileDrop | serviceCapabilities();
    }
    void initialize() override {
        assertUiThread();
        if (native_ || isClosed())
            return;
        static bool launched = false;
        if (!launched) {
            [NSApplication sharedApplication];
            installOpenUriEvents();
            if (!NSApp.mainMenu) NSApp.mainMenu = defaultMainMenu(applicationActions());
            [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
            [NSApp finishLaunching];
            // After finishLaunching, which installs AppKit's own reopen handler.
            [[NSAppleEventManager sharedAppleEventManager] setEventHandler:applicationActions()
                andSelector:@selector(handleReopen:reply:) forEventClass:0x61657674 andEventID:0x72617070];
            launched = true;
        }
        native_ = [[OneUiNativeWindow alloc]
            initWithContentRect:NSMakeRect(0, 0, logicalSize_.width, logicalSize_.height)
                      styleMask:styleMask()
                        backing:NSBackingStoreBuffered
                          defer:NO];
        native_.releasedWhenClosed = NO;
        // AppKit leaves borderless NSWindows shadowless unless opted in.
        native_.hasShadow = YES;
        native_.title = nativeText(options_.title);
        native_.level = options_.topmost ? NSFloatingWindowLevel : NSNormalWindowLevel;
        view_ =
            [[OneUiNativeView alloc] initWithFrame:NSMakeRect(0, 0, logicalSize_.width, logicalSize_.height)];
        view_.owner = this;
        view_.compositionReplacement = NSMakeRange(NSNotFound, 0);
        delegate_ = [OneUiNativeDelegate new];
        delegate_.owner = this;
        native_.delegate = delegate_;
        native_.contentView = view_;
        applyCaptionAppearance();
        setMinimumClientSize(minimum_);
        fileDropChanged(acceptsFileDrop());
        native_.acceptsMouseMovedEvents = YES;
        fitInitialFrame();
        [native_ center];
        [native_ makeFirstResponder:view_];
        windows.push_back(this);
        resized();
        initializeGpu(nullptr, (__bridge void*)view_);
        initializeAccessibility((__bridge void*)view_);
        if (options_.visible)
            show();
    }
    void show() override {
        queueStateChange();
        initialize();
        if (!native_)
            return;
        shown_ = true;
        [native_ makeKeyAndOrderFront:nil];
        if (options_.fullscreen && !(native_.styleMask & NSWindowStyleMaskFullScreen))
            [native_ toggleFullScreen:nil];
        requestRedraw();
    }
    std::optional<Rect> accessibilityScreenBounds(Rect rect) const override {
        if (!native_ || !view_ || isClosed()) return std::nullopt;
        NSRect local = NSMakeRect(rect.x * contentScale_, rect.y * contentScale_ + chromeHeight(),
                                  rect.width * contentScale_, rect.height * contentScale_);
        NSRect screen = [native_ convertRectToScreen:[view_ convertRect:local toView:nil]];
        return Rect{static_cast<float>(screen.origin.x), static_cast<float>(screen.origin.y),
                    static_cast<float>(screen.size.width), static_cast<float>(screen.size.height)};
    }
    void activate() override {
        show();
        if (!native_) return;
        if (native_.miniaturized) [native_ deminiaturize:nil];
        [NSApp activateIgnoringOtherApps:YES];
    }
    bool centerOnActiveMonitor() override {
        assertUiThread(); initialize();
        if (!native_ || options_.fullscreen) return false;
        NSScreen* target = native_.screen ?: NSScreen.mainScreen;
        for (NSScreen* screen in NSScreen.screens)
            if (NSPointInRect(NSEvent.mouseLocation, screen.frame)) { target = screen; break; }
        if (!target) return false;
        const auto area = target.visibleFrame;
        [native_ setFrameOrigin:NSMakePoint(NSMidX(area) - native_.frame.size.width / 2, NSMidY(area) - native_.frame.size.height / 2)];
        return true;
    }
    void showWithFade(unsigned int duration) override {
        assertUiThread(); initialize();
        if (!native_ || !duration || !clientAreaAnimationsEnabled()) { show(); return; }
        native_.alphaValue = 0;
        show();
        NSWindow* window = native_;
        [NSAnimationContext runAnimationGroup:^(NSAnimationContext* context) {
            context.duration = std::min(duration, 10000u) / 1000.0;
            [[window animator] setAlphaValue:1];
        } completionHandler:nil];
    }
    int run() override {
        initialize();
        while (!windows.empty()) {
            @autoreleasepool {
                const auto snapshot = windows;
                for (auto *item : snapshot) {
                    if (std::find(windows.begin(), windows.end(), item) == windows.end())
                        continue;
                    item->wakePending_.store(false, std::memory_order_release);
                    item->dispatchWork();
                    if (std::find(windows.begin(), windows.end(), item) == windows.end())
                        continue;
                    [item->view_ syncTextInput];
                    if (std::find(windows.begin(), windows.end(), item) == windows.end())
                        continue;
                    if (item->needsPaint() && item->shown_) {
                        if (item->hasGpu()) {
                            item->draw();
                        } else {
                            [item->view_ setNeedsDisplay:YES];
                            [item->view_ displayIfNeeded];
                        }
                    }
                }
                if (windows.empty())
                    break;
                [NSApp updateWindows];
                NSDate *deadline = [NSDate distantFuture];
                // Account for time already spent dispatching and rendering.
                // A fresh 16 ms sleep after each iteration loses display ticks.
                for (auto* item : windows) {
                    if (auto delay = item->workDelayMs()) {
                        NSDate* due = [NSDate dateWithTimeIntervalSinceNow:*delay / 1000.0];
                        if ([due compare:deadline] == NSOrderedAscending) deadline = due;
                    }
                }
                NSEvent *event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                    untilDate:deadline
                                                       inMode:NSDefaultRunLoopMode
                                                      dequeue:YES];
                dispatchInputBatch(event);
            }
        }
        return 0;
    }
    void close() override {
        assertUiThread();
        if (isClosed())
            return;
        if (hideForTray()) return;
        if (native_) {
            options_.fullscreen = bool(native_.styleMask & NSWindowStyleMaskFullScreen);
            WindowPlacement current{};
            if (hasNormalPlacement_) {
                closedPlacement_ = lastNormalPlacement_;
                closedPlacement_->maximized = bool(native_.zoomed);
            } else if (windowPlacement(nativeHandle(), current)) {
                closedPlacement_ = current;
            }
        }
        finishClose();
        windows.erase(std::remove(windows.begin(), windows.end(), this), windows.end());
        view_.owner = nullptr;
        backdrop_.reset();
        delegate_.owner = nullptr;
        native_.delegate = nil;
        [native_ close];
        native_ = nil;
        view_ = nil;
        delegate_ = nil;
        wake();
        publishClosed();
    }
    void minimize() override {
        initialize();
        [native_ miniaturize:nil];
    }
    void hideNative() override { assertUiThread(); shown_ = false; [native_ orderOut:nil];queueStateChange(); }
    void pumpNativeEvents(int timeout) override {
        const auto snapshot = windows;
        for (auto* item : snapshot) {
            if (std::find(windows.begin(), windows.end(), item) == windows.end()) continue;
            item->wakePending_.store(false, std::memory_order_release);
            item->dispatchWork();
            if (std::find(windows.begin(), windows.end(), item) == windows.end()) continue;
            [item->view_ syncTextInput];
            if (std::find(windows.begin(), windows.end(), item) == windows.end()) continue;
            if (item->needsPaint() && item->shown_) {
                if (item->hasGpu()) {
                    item->draw();
                } else {
                    [item->view_ setNeedsDisplay:YES];
                    [item->view_ displayIfNeeded];
                }
            }
        }
        [NSApp updateWindows];
        NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny
            untilDate:[NSDate dateWithTimeIntervalSinceNow:std::max(0, timeout) / 1000.0]
            inMode:NSDefaultRunLoopMode dequeue:YES];
        if (event) [NSApp sendEvent:event];
    }
    NativeWindowHandle nativeHandle() const override { return (__bridge void *)native_; }
    bool setSystemBackdrop(int mode) {
        if (!native_ || !view_ || isClosed() || mode < -1 || mode > 2) return false;
        if (mode == -1) return true;
        if (backdrop_.mode() == mode) return true;
        backdrop_.configure(native_, view_, mode);
        setGpuOpaque(mode == 0);
        [native_ invalidateShadow];
        requestRedraw();
        return true;
    }
    bool setSystemAppearance(int dark) {
        if (!native_ || isClosed() || dark < -1 || dark > 1) return false;
        backdrop_.setAppearance(native_, dark);
        [native_ invalidateShadow];
        requestRedraw();
        return true;
    }
    bool isOpaqueClient() const { return !backdrop_.active(); }
    void setTitle(std::wstring title) override {
        assertUiThread();
        options_.title = std::move(title);
        native_.title = nativeText(options_.title);
    }
    bool isFullscreen() const override {
        if (native_)
            return bool(native_.styleMask & NSWindowStyleMaskFullScreen);
        return options_.fullscreen;
    }
    void setFullscreen(bool value) override {
        assertUiThread();
        if (native_ && value && !(native_.styleMask & NSWindowStyleMaskFullScreen) && !native_.zoomed && !native_.miniaturized) {
            WindowPlacement current{};
            if (windowPlacement(nativeHandle(), current)) {
                lastNormalPlacement_ = current;
                hasNormalPlacement_ = true;
            }
        }
        options_.fullscreen = value;
        if (native_ && value != bool(native_.styleMask & NSWindowStyleMaskFullScreen))
            [native_ toggleFullScreen:nil];
    }
    void setBorderless(bool value) override {
        assertUiThread();
        options_.borderless = value;
        applyStyleMask();
    }
    void toggleMaximize() override {
        initialize();
        [native_ zoom:nil];
    }
    void setMinimumClientSize(Size size) override {
        assertUiThread(); minimum_ = size;
        native_.contentMinSize = NSMakeSize(std::max(0.f, size.width * contentScale_), std::max(0.f, size.height * contentScale_));
    }
    WindowState state() const override { assertUiThread();return nativeWindowState(nativeHandle(),Window::state()); }
    bool restore() override { initialize();return restoreWindow(nativeHandle()); }
    bool maximize() override { initialize();return maximizeWindow(nativeHandle()); }
    bool setTopmost(bool enabled) override { initialize();if(!topmostWindow(nativeHandle(),enabled))return false;options_.topmost=enabled;queueStateChange();return true; }
    bool setResizable(bool enabled) override { assertUiThread();if(isClosed())return false;options_.resizable=enabled;applyStyleMask();queueStateChange();return true; }
    bool setClientSize(Size size) override { initialize();return resizeWindow(nativeHandle(),size,contentScale_); }
    bool setMaximumClientSize(Size size) override { initialize();return constrainWindow(nativeHandle(),size,contentScale_); }
    bool setOwner(Window* owner) override {
        if(owner&&(owner->backend()!=backend()||owner->closed()))return false;
        initialize();if(owner)owner->initialize();return ownerWindow(nativeHandle(),owner?owner->nativeHandle():nullptr);
    }
    bool getWindowPlacement(WindowPlacement& p) const override {
        assertUiThread();
        if (!native_) {
            if (closedPlacement_) {
                p = *closedPlacement_;
                return true;
            }
            return false;
        }
        if ((bool(native_.styleMask & NSWindowStyleMaskFullScreen) || native_.zoomed) && hasNormalPlacement_) {
            p = lastNormalPlacement_;
            p.maximized = bool(native_.zoomed);
            return true;
        }
        return windowPlacement(nativeHandle(), p);
    }
    bool setWindowPlacement(const WindowPlacement& p) override {
        initialize();
        if (p.width > 0 && p.height > 0) {
            lastNormalPlacement_ = p;
            lastNormalPlacement_.maximized = false;
            hasNormalPlacement_ = true;
        }
        return restorePlacement(nativeHandle(), p);
    }
    void resized() {
        if (native_ && !(native_.styleMask & NSWindowStyleMaskFullScreen) && !native_.zoomed && !native_.miniaturized) {
            WindowPlacement current{};
            if (windowPlacement(nativeHandle(), current)) {
                lastNormalPlacement_ = current;
                hasNormalPlacement_ = true;
            }
        }
        queueStateChange();
        const NSSize size = view_.bounds.size;
        NSScreen* screen = native_.screen ?: NSScreen.mainScreen;
        NSNumber* screenNumber = screen.deviceDescription[@"NSScreenNumber"];
        CGDisplayModeRef mode = screenNumber ? CGDisplayCopyDisplayMode(screenNumber.unsignedIntValue) : nullptr;
        double refresh = mode ? CGDisplayModeGetRefreshRate(mode) : 0.0;
        if (mode) CGDisplayModeRelease(mode);
        if (refresh <= 0) refresh = screen ? screen.maximumFramesPerSecond : 60.0;
        setFrameIntervalMs(1000.0 / std::max(1.0, refresh));
        resize({static_cast<float>(size.width), static_cast<float>(size.height)}, native_.backingScaleFactor);
        [view_.inputContext invalidateCharacterCoordinates];
        layoutTrafficLights();
    }
    void nativeFocus(bool value) {
        const auto alive = lifetime_;
        if (!value) {
            [view_ cancelComposition];
        } else if (native_ && view_ &&
                   (native_.firstResponder == nil || native_.firstResponder == native_)) {
            [native_ makeFirstResponder:view_];
        }
        if (*alive && !isClosed()) focus(value);
    }
    void setTitleBarDragMetrics(float height, float reserved) override {
        DesktopWindow::setTitleBarDragMetrics(height, reserved);
        captionHeight_ = height;
        layoutTrafficLights();
    }
    // Borderless windows keep a transparent system title bar on macOS. The
    // system traffic lights sit over the app caption, vertically centered in
    // its height and starting kTrafficLightLeading points from the left edge.
    void layoutTrafficLights() {
        if (!native_ || !options_.borderless || (native_.styleMask & NSWindowStyleMaskFullScreen)) return;
        NSButton* buttons[] = {[native_ standardWindowButton:NSWindowCloseButton],
                               [native_ standardWindowButton:NSWindowMiniaturizeButton],
                               [native_ standardWindowButton:NSWindowZoomButton]};
        if (!buttons[0] || !buttons[1] || !buttons[2]) return;
        NSView* titlebar = buttons[0].superview;           // NSTitlebarView
        NSView* container = titlebar ? titlebar.superview : nil; // NSTitlebarContainerView
        if (!container) return;
        const NSSize button = buttons[0].frame.size;
        const CGFloat caption = std::max<CGFloat>(captionHeight_ * contentScale_, button.height);
        NSRect bar = container.frame;
        bar.size.height = caption;
        bar.origin.y = native_.frame.size.height - caption;
        container.frame = bar;
        titlebar.frame = container.bounds;
        const CGFloat y = std::round((caption - button.height) / 2);
        for (int i = 0; i < 3; ++i)
            [buttons[i] setFrameOrigin:NSMakePoint(kTrafficLightLeading + i * kTrafficLightStep, y)];
    }
    void didEnterFullScreen() {
        options_.fullscreen = true;
        queueStateChange();
        resized();
    }
    void didExitFullScreen() {
        options_.fullscreen = false;
        queueStateChange();
        layoutTrafficLights();
        resized();
    }
    // Clicking the Dock icon with no visible window brings back a window that
    // was closed to the tray (or minimized), as macOS users expect.
    static void reopenFromDock() {
        for (auto* item : windows)
            if (item->native_ && item->shown_ && item->native_.visible && !item->native_.miniaturized) return;
        for (auto* item : windows)
            if (item->native_ && !item->isClosed()) {
                item->activate();
                return;
            }
    }
    // Quit goes through the first window's close request with force-exit, so
    // the application can confirm running work exactly as from the tray.
    static void quitFromMenu() {
        for (auto* item : windows)
            if (!item->isClosed()) {
                item->requestTrayExit();
                return;
            }
        [NSApp terminate:nil];
    }
    bool prepareContentTransfer(Widget* subtree) override {
        assertUiThread();
        if (subtree && subtree->focused()) [view_ cancelComposition];
        return Window::prepareContentTransfer(subtree);
    }
    void draw() {
        if (drawing_ || isClosed()) return;
        struct DrawGuard { bool& flag; ~DrawGuard() { flag = false; } };
        drawing_ = true;
        DrawGuard guard{drawing_};
        if (paintGpu()) return;
        const auto size = clientPixelSize();
        CGContextRef context = NSGraphicsContext.currentContext.CGContext;
        if (!context || size.width <= 0 || size.height <= 0) {
            [view_ setNeedsDisplay:YES];
            return;
        }
        const auto &data = render();
        CGDataProviderRef provider =
            CGDataProviderCreateWithData(nullptr, data.data(), data.size() * 4, nullptr);
        CGColorSpaceRef color = CGColorSpaceCreateDeviceRGB();
        CGImageRef image = CGImageCreate(size.width, size.height, 8, 32, static_cast<size_t>(size.width) * 4,
                                         color, kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst,
                                         provider, nullptr, false, kCGRenderingIntentDefault);
        if (image) {
            CGContextSaveGState(context);
            if (backdrop_.active()) CGContextSetBlendMode(context, kCGBlendModeCopy);
            CGContextTranslateCTM(context, 0, logicalSize_.height);
            CGContextScaleCTM(context, 1, -1);
            CGContextDrawImage(context, CGRectMake(0, 0, logicalSize_.width, logicalSize_.height), image);
            CGContextRestoreGState(context);
            CGImageRelease(image);
        }
        CGColorSpaceRelease(color);
        CGDataProviderRelease(provider);
    }
    bool keyboard(NSEvent *event, bool pressed) {
        const auto flags = event.modifierFlags;
        KeyEvent e;
        e.virtualKey = virtualKey(event);
        e.scanCode = event.keyCode;
        e.key = platform::logicalKey(e.virtualKey);
        e.pressed = pressed;
        // AppKit raises NSInternalInconsistencyException for flagsChanged.
        e.repeat = event.type == NSEventTypeKeyDown && event.isARepeat;
        e.shift = flags & NSEventModifierFlagShift;
        e.control = flags & NSEventModifierFlagControl;
        e.alt = flags & NSEventModifierFlagOption;
        e.win = flags & NSEventModifierFlagCommand;
        return key(e);
    }
    void pointer(NSEvent *event, int action) {
        if (nativeModal()) return;
        const auto alive = lifetime_;
        NSPoint p = [view_ convertPoint:event.locationInWindow fromView:nil];
        MouseEvent e;
        e.position = {static_cast<float>(p.x), static_cast<float>(p.y)};
        e.button = event.buttonNumber == 1   ? MouseButton::Right
                   : event.buttonNumber == 2 ? MouseButton::Middle
                                             : MouseButton::Left;
        e.shift = event.modifierFlags & NSEventModifierFlagShift;
        e.control = event.modifierFlags & NSEventModifierFlagControl;
        e.alt = event.modifierFlags & NSEventModifierFlagOption;
        e.clickCount = event.clickCount;
        if (action == 1 && e.button == MouseButton::Left && dragRegion(e.position)) {
            if (event.clickCount == 2) titleBarDoubleClick();
            else [native_ performWindowDragWithEvent:event];
            return;
        }
        mouse(e, action);
        if (!*alive || isClosed())
            return;
        switch (cursor(e.position)) {
        case CursorKind::Pointer:
            [NSCursor.pointingHandCursor set];
            break;
        case CursorKind::Text:
            [NSCursor.IBeamCursor set];
            break;
        case CursorKind::ResizeHorizontal:
            [NSCursor.resizeLeftRightCursor set];
            break;
        case CursorKind::ResizeVertical:
            [NSCursor.resizeUpDownCursor set];
            break;
        case CursorKind::Crosshair:
            [NSCursor.crosshairCursor set];
            break;
        case CursorKind::Grab:
            [NSCursor.openHandCursor set];
            break;
        default:
            [NSCursor.arrowCursor set];
            break;
        }
    }

  protected:
    bool transparentClient() const override { return backdrop_.active(); }
    void contentScaleChanged() override {
        setMinimumClientSize(minimum_);
        layoutTrafficLights();
    }
    void fileDropChanged(bool enabled) override {
        updateDraggedTypes(view_, enabled);
    }
    void wake() override {
        if (wakePending_.exchange(true, std::memory_order_acq_rel)) {
            return;
        }
        auto post = ^{
            if (!NSApp)
                return;
            NSEvent *event = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                                location:NSZeroPoint
                                           modifierFlags:0
                                               timestamp:0
                                            windowNumber:0
                                                 context:nil
                                                 subtype:0
                                                   data1:wakeTag
                                                   data2:0];
            // Each scroll animation frame can invalidate the view and wake
            // the loop again. Prepending that wake starves existing wheel
            // events whenever drawing takes a full frame. Wake a sleeping
            // loop immediately, but let already queued input run first.
            [NSApp postEvent:event atStart:NO];
            CFRunLoopWakeUp(CFRunLoopGetMain());
        };
        if ([NSThread isMainThread]) {
            @autoreleasepool {
                post();
            }
        } else {
            dispatch_async(dispatch_get_main_queue(), post);
            CFRunLoopWakeUp(CFRunLoopGetMain());
        }
    }

  private:
    void applyStyleMask() {
        if (!native_)
            return;
        native_.styleMask = styleMask();
        applyCaptionAppearance();
        native_.hasShadow = YES;
        [native_ invalidateShadow];
    }
    // Requested sizes are logical points; a 1600x1000 default is larger than
    // most MacBook screens, and AppKit does not constrain borderless frames.
    void fitInitialFrame() {
        NSScreen* screen = native_.screen ?: NSScreen.mainScreen;
        if (!screen) return;
        const NSRect frame = native_.frame, area = screen.visibleFrame;
        const platform::WindowFitRect current{frame.origin.x, frame.origin.y, frame.size.width, frame.size.height};
        const platform::WindowFitRect work{area.origin.x, area.origin.y, area.size.width, area.size.height};
        if (!platform::windowExceedsArea(current, work)) return;
        const auto fitted = platform::initialWindowRect(current, work);
        [native_ setFrame:NSMakeRect(fitted.x, fitted.y, fitted.width, fitted.height) display:NO];
    }
    static constexpr CGFloat kTrafficLightLeading = 14, kTrafficLightStep = 20;
    // Receives kCoreEventClass/kAEReopenApplication and the default Quit item.
    static OneUiApplicationActions* applicationActions() {
        static OneUiApplicationActions* actions = [OneUiApplicationActions new];
        return actions;
    }
    // Standard application and Window menus until the app installs its own
    // menu bar (CocoaMenuBar restores this one when it goes away).
    static NSMenu* defaultMainMenu(OneUiApplicationActions* actions) {
        const bool chinese = [NSLocale.preferredLanguages.firstObject hasPrefix:@"zh"];
        auto text = [chinese](NSString* zh, NSString* en) { return chinese ? zh : en; };
        NSString* name = NSBundle.mainBundle.infoDictionary[@"CFBundleName"] ?: NSProcessInfo.processInfo.processName;
        NSMenu* bar = [NSMenu new];
        NSMenu* app = [[NSMenu alloc] initWithTitle:name];
        [app addItemWithTitle:[NSString stringWithFormat:text(@"关于 %@", @"About %@"), name]
                       action:@selector(orderFrontStandardAboutPanel:) keyEquivalent:@""];
        [app addItem:NSMenuItem.separatorItem];
        [app addItemWithTitle:[NSString stringWithFormat:text(@"隐藏 %@", @"Hide %@"), name] action:@selector(hide:) keyEquivalent:@"h"];
        NSMenuItem* others = [app addItemWithTitle:text(@"隐藏其他", @"Hide Others")
                                            action:@selector(hideOtherApplications:) keyEquivalent:@"h"];
        others.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagOption;
        [app addItemWithTitle:text(@"全部显示", @"Show All") action:@selector(unhideAllApplications:) keyEquivalent:@""];
        [app addItem:NSMenuItem.separatorItem];
        NSMenuItem* quit = [app addItemWithTitle:[NSString stringWithFormat:text(@"退出 %@", @"Quit %@"), name]
                                          action:@selector(quit:) keyEquivalent:@"q"];
        quit.target = actions;
        NSMenuItem* appItem = [NSMenuItem new];
        appItem.submenu = app;
        [bar addItem:appItem];
        NSMenu* window = [[NSMenu alloc] initWithTitle:text(@"窗口", @"Window")];
        [window addItemWithTitle:text(@"最小化", @"Minimize") action:@selector(performMiniaturize:) keyEquivalent:@"m"];
        [window addItemWithTitle:text(@"缩放", @"Zoom") action:@selector(performZoom:) keyEquivalent:@""];
        NSMenuItem* fullscreen = [window addItemWithTitle:text(@"进入全屏幕", @"Enter Full Screen")
                                                   action:@selector(toggleFullScreen:) keyEquivalent:@"f"];
        fullscreen.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagControl;
        [window addItem:NSMenuItem.separatorItem];
        [window addItemWithTitle:text(@"前置全部窗口", @"Bring All to Front") action:@selector(arrangeInFront:) keyEquivalent:@""];
        NSMenuItem* windowItem = [NSMenuItem new];
        windowItem.submenu = window;
        [bar addItem:windowItem];
        NSApp.windowsMenu = window;
        return bar;
    }
    void applyCaptionAppearance() {
        const bool overlay = options_.borderless;
        native_.titlebarAppearsTransparent = overlay;
        native_.titleVisibility = overlay ? NSWindowTitleHidden : NSWindowTitleVisible;
        if (overlay) native_.tabbingMode = NSWindowTabbingModeDisallowed;
        NSWindowCollectionBehavior behavior = native_.collectionBehavior;
        if (options_.resizable) {
            behavior |= NSWindowCollectionBehaviorFullScreenPrimary;
            behavior &= ~NSWindowCollectionBehaviorFullScreenNone;
        } else {
            behavior &= ~NSWindowCollectionBehaviorFullScreenPrimary;
        }
        native_.collectionBehavior = behavior;
        layoutTrafficLights();
    }
    // The app caption covers the system title bar, so its empty area follows
    // the user's "double-click a window's title bar" preference here.
    void titleBarDoubleClick() {
        NSString* action = [NSUserDefaults.standardUserDefaults stringForKey:@"AppleActionOnDoubleClick"];
        if ([action isEqualToString:@"Minimize"]) [native_ miniaturize:nil];
        else if (![action isEqualToString:@"None"]) [native_ zoom:nil];
    }
    NSWindowStyleMask styleMask() const {
        if (options_.borderless)
            return NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable |
                   NSWindowStyleMaskFullSizeContentView | (options_.resizable ? NSWindowStyleMaskResizable : 0);
        return NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable |
               (options_.resizable ? NSWindowStyleMaskResizable : 0);
    }
    WindowBackdrop backdrop_;
    NSWindow *native_ = nil;
    Size minimum_{};
    float captionHeight_ = 0;
    bool drawing_ = false;
    std::atomic<bool> wakePending_{false};
    OneUiNativeView *view_ = nil;
    OneUiNativeDelegate *delegate_ = nil;
    WindowPlacement lastNormalPlacement_{};
    bool hasNormalPlacement_ = false;
    std::optional<WindowPlacement> closedPlacement_;
};
} // namespace oneui::macos

@implementation OneUiApplicationActions
- (void)handleReopen:(NSAppleEventDescriptor *)event reply:(NSAppleEventDescriptor *)reply {
    (void)event;
    (void)reply;
    oneui::macos::CocoaWindow::reopenFromDock();
}
- (void)quit:(id)sender {
    (void)sender;
    oneui::macos::CocoaWindow::quitFromMenu();
}
@end

@implementation OneUiNativeDelegate
- (BOOL)windowShouldClose:(NSWindow *)sender {
    (void)sender;
    if (_owner)
        _owner->requestClose();
    return NO;
}
- (void)windowDidResize:(NSNotification *)n {
    (void)n;
    if (_owner)
        _owner->resized();
}
- (void)windowDidChangeBackingProperties:(NSNotification *)n {
    (void)n;
    if (_owner)
        _owner->resized();
}
- (void)windowDidEnterFullScreen:(NSNotification *)n {
    (void)n;
    if (_owner) _owner->didEnterFullScreen();
}
- (void)windowDidExitFullScreen:(NSNotification *)n {
    (void)n;
    if (_owner) _owner->didExitFullScreen();
}
- (void)windowDidChangeScreen:(NSNotification *)n {
    (void)n;
    if (_owner) _owner->resized();
}
- (void)windowDidBecomeKey:(NSNotification *)n {
    (void)n;
    if (_owner)
        _owner->nativeFocus(true);
}
- (void)windowDidResignKey:(NSNotification *)n {
    (void)n;
    if (_owner)
        _owner->nativeFocus(false);
}
@end

@implementation OneUiNativeView
- (id)accessibilityFocusedUIElement {
    for (id child in self.accessibilityChildren) {
        id focused = [child accessibilityFocusedUIElement];
        if (focused) return focused;
    }
    return [super accessibilityFocusedUIElement];
}
- (id)accessibilityHitTest:(NSPoint)point {
    for (id child in [self.accessibilityChildren reverseObjectEnumerator]) {
        id hit = [child accessibilityHitTest:point];
        if (hit) return hit;
    }
    return [super accessibilityHitTest:point];
}
- (BOOL)isFlipped {
    return YES;
}
- (BOOL)isOpaque {
    return _owner ? (_owner->isOpaqueClient() ? YES : NO) : YES;
}
// The transparent title bar overlaps this view; dragging is decided by the
// app caption (dragRegion), not by AppKit's title-bar click handling.
- (BOOL)mouseDownCanMoveWindow {
    return NO;
}
- (BOOL)acceptsFirstResponder {
    return YES;
}
- (void)updateTrackingAreas {
    if (self.tracking)
        [self removeTrackingArea:self.tracking];
    self.tracking =
        [[NSTrackingArea alloc] initWithRect:NSZeroRect
                                     options:NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved |
                                             NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect
                                       owner:self
                                    userInfo:nil];
    [self addTrackingArea:self.tracking];
    [super updateTrackingAreas];
}
- (void)mouseExited:(NSEvent *)e {
    (void)e;
    if (_owner)
        _owner->mouse({{-1, -1}, oneui::MouseButton::None}, 0);
}
- (void)drawRect:(NSRect)rect {
    (void)rect;
    if (_owner)
        _owner->draw();
}
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    return oneui::macos::draggingOffer(self, _owner, sender);
}
- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender { return [self draggingEntered:sender]; }
- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    return oneui::macos::performDrop(self, _owner, sender);
}
- (void)draggingExited:(id<NSDraggingInfo>)sender { oneui::macos::leaveDockDrag(self); }
- (BOOL)wantsPeriodicDraggingUpdates { return NO; }
- (void)keyDown:(NSEvent *)e {
    if (!_owner || _owner->nativeModal()) return;
    [self syncTextInput];
    if (_owner && ![self hasMarkedText]) {
        const bool consumed = _owner->keyboard(e, true);
        if (!_owner)
            return;
        const unsigned int vk = oneui::macos::virtualKey(e);
        const bool printable = oneui::platform::printableVirtualKey(vk) || (vk >= 128 && vk < 0xF700);
        if (_owner->rawKeyConsumed() || (consumed && !(_owner->inputState().editable && printable)) ||
            (e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)))
            return;
    }
    [self interpretKeyEvents:@[ e ]];
}
- (void)keyUp:(NSEvent *)e {
    if (_owner)
        _owner->keyboard(e, false);
}
- (void)flagsChanged:(NSEvent *)e {
    if (!_owner)
        return;
    const auto key = oneui::macos::virtualKey(e);
    if (key != 16 && key != 17 && key != 18 && key != 20 && key != 91 && key != 92)
        return;
    const auto mask = key == 16   ? NSEventModifierFlagShift
                      : key == 17 ? NSEventModifierFlagControl
                      : key == 18 ? NSEventModifierFlagOption
                      : key == 20 ? NSEventModifierFlagCapsLock
                                  : NSEventModifierFlagCommand;
    _owner->keyboard(e, (e.modifierFlags & mask) != 0);
}
- (void)doCommandBySelector:(SEL)s {
    (void)s;
}
- (void)mouseDown:(NSEvent *)e {
    oneui::macos::recordDockMouseDown(self, e);
    [self.window makeFirstResponder:self];
    if (_owner)
        _owner->pointer(e, 1);
}
- (void)mouseUp:(NSEvent *)e {
    if (_owner)
        _owner->pointer(e, 2);
}
- (void)mouseMoved:(NSEvent *)e {
    if (_owner)
        _owner->pointer(e, 0);
}
- (void)mouseDragged:(NSEvent *)e {
    [self mouseMoved:e];
}
- (void)rightMouseDown:(NSEvent *)e {
    if (_owner)
        _owner->pointer(e, 1);
}
- (void)rightMouseUp:(NSEvent *)e {
    if (_owner)
        _owner->pointer(e, 2);
}
- (void)rightMouseDragged:(NSEvent *)e {
    [self mouseMoved:e];
}
- (void)otherMouseDown:(NSEvent *)e {
    if (_owner)
        _owner->pointer(e, 1);
}
- (void)otherMouseUp:(NSEvent *)e {
    if (_owner)
        _owner->pointer(e, 2);
}
- (void)otherMouseDragged:(NSEvent *)e {
    [self mouseMoved:e];
}
- (void)scrollWheel:(NSEvent *)e {
    if (!_owner)
        return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    oneui::MouseWheelEvent value;
    value.position = {static_cast<float>(p.x), static_cast<float>(p.y)};
    // Controls consume wheel steps and apply their own row/line distance.
    // AppKit precision deltas are already points; the default step is 40 points.
    value.deltaY = static_cast<float>(e.scrollingDeltaY / (e.hasPreciseScrollingDeltas ? 40. : 1.));
    value.shift = e.modifierFlags & NSEventModifierFlagShift;
    value.control = e.modifierFlags & NSEventModifierFlagControl;
    value.alt = e.modifierFlags & NSEventModifierFlagOption;
    value.timestampMs = oneui::platform::DesktopWindow::nowMs();
    _owner->wheel(value);
}
- (BOOL)hasMarkedText {
    return self.preedit.length > 0;
}
- (NSRange)markedRange {
    return [self hasMarkedText] ? NSMakeRange(self.compositionReplacement.location, self.preedit.length)
                                : NSMakeRange(NSNotFound, 0);
}
- (NSRange)selectedRange {
    if (!_owner)
        return NSMakeRange(NSNotFound, 0);
    if ([self hasMarkedText])
        return NSMakeRange(self.compositionReplacement.location + self.compositionSelection.location,
                           self.compositionSelection.length);
    auto s = _owner->inputState();
    NSUInteger start = oneui::platform::wideToUtf16Offset(s.text, std::min(s.anchor, s.caret));
    NSUInteger end = oneui::platform::wideToUtf16Offset(s.text, std::max(s.anchor, s.caret));
    return NSMakeRange(start, end - start);
}
- (NSArray<NSAttributedStringKey> *)validAttributesForMarkedText {
    return @[];
}
- (void)setMarkedText:(id)value selectedRange:(NSRange)selection replacementRange:(NSRange)replacement {
    if (!_owner || _owner->nativeModal() || !_owner->inputState().editable)
        return;
    [self syncTextInput];
    if (!_owner || !_owner->inputState().editable) return;
    self.compositionIdentity = _owner->inputState().identity;
    self.compositionSession = _owner->inputState().session;
    if (![self hasMarkedText]) {
        const auto state = _owner->inputState();
        const NSRange requested = replacement.location == NSNotFound ? [self selectedRange] : replacement;
        const auto range = oneui::platform::utf16ReplacementRange(state.text, requested.location, requested.length);
        const NSUInteger start = oneui::platform::wideToUtf16Offset(state.text, range.first);
        self.compositionReplacement = NSMakeRange(start, oneui::platform::wideToUtf16Offset(state.text, range.second) - start);
    }
    self.preedit = [value isKindOfClass:NSAttributedString.class] ? [value string] : value;
    const auto preedit = oneui::macos::wideText(self.preedit);
    const auto range = oneui::platform::utf16ReplacementRange(preedit, selection.location, selection.length);
    const NSUInteger caret = oneui::platform::wideToUtf16Offset(preedit, range.first);
    self.compositionSelection = NSMakeRange(caret, oneui::platform::wideToUtf16Offset(preedit, range.second) - caret);
    if (_owner)
        _owner->composition(
            preedit, range.first);
}
- (void)unmarkText {
    // AppKit unmark accepts the composition. Focus loss/cancellation use the
    // separate clear path so they never commit text into a different editor.
    if ([self hasMarkedText])
        [self insertText:self.preedit replacementRange:self.compositionReplacement];
}
- (void)clearMarkedText {
    self.preedit = @"";
    self.compositionIdentity = nullptr;
    self.compositionSession = 0;
    self.compositionSelection = NSMakeRange(0, 0);
    self.compositionReplacement = NSMakeRange(NSNotFound, 0);
    if (_owner)
        _owner->composition({}, 0);
}
- (void)cancelComposition {
    [self clearMarkedText];
    [self.inputContext discardMarkedText];
}
- (void)syncTextInput {
    if ([self hasMarkedText] &&
        (!_owner || self.compositionIdentity != _owner->inputState().identity || self.compositionSession != _owner->inputState().session))
        [self cancelComposition];
    if (_owner && [self hasMarkedText])
        [self.inputContext invalidateCharacterCoordinates];
}
- (void)insertText:(id)value replacementRange:(NSRange)replacement {
    if (!_owner || _owner->nativeModal()) return;
    if ([self hasMarkedText] && (!_owner || self.compositionIdentity != _owner->inputState().identity ||
                                self.compositionSession != _owner->inputState().session)) {
        [self cancelComposition];
        return;
    }
    NSString *string = [value isKindOfClass:NSAttributedString.class] ? [value string] : value;
    if ([self hasMarkedText] &&
        (replacement.location == NSNotFound || NSEqualRanges(replacement, [self markedRange])))
        replacement = self.compositionReplacement;
    if (!_owner || !_owner->inputState().editable)
        return;
    const auto state = _owner->inputState();
    [self clearMarkedText];
    if (!_owner || _owner->inputState().identity != state.identity ||
        _owner->inputState().session != state.session || !_owner->inputState().editable)
        return;
    if (replacement.location == NSNotFound || NSEqualRanges(replacement, [self selectedRange]))
        _owner->text(oneui::macos::wideText(string));
    else {
        const auto range = oneui::platform::utf16ReplacementRange(state.text, replacement.location, replacement.length);
        _owner->replaceText(range.first, range.second, oneui::macos::wideText(string));
    }
}
- (NSAttributedString *)attributedSubstringForProposedRange:(NSRange)range
                                                actualRange:(NSRangePointer)actual {
    if (actual)
        *actual = NSMakeRange(NSNotFound, 0);
    if (!_owner || _owner->inputState().sensitive)
        return nil;
    NSMutableString *text = [oneui::macos::nativeText(_owner->inputState().text) mutableCopy];
    if ([self hasMarkedText] && self.compositionReplacement.location <= text.length &&
        self.compositionReplacement.length <= text.length - self.compositionReplacement.location)
        [text replaceCharactersInRange:self.compositionReplacement withString:self.preedit];
    if (range.location == NSNotFound || range.location > text.length)
        return nil;
    const auto wide = oneui::macos::wideText(text);
    const auto span = oneui::platform::utf16ReplacementRange(wide, range.location, range.length);
    const NSUInteger start = oneui::platform::wideToUtf16Offset(wide, span.first);
    NSRange valid = NSMakeRange(start, oneui::platform::wideToUtf16Offset(wide, span.second) - start);
    if (actual)
        *actual = valid;
    return [[NSAttributedString alloc] initWithString:[text substringWithRange:valid]];
}
- (NSUInteger)characterIndexForPoint:(NSPoint)point {
    (void)point;
    return [self selectedRange].location;
}
- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actual {
    if (actual)
        *actual = range;
    if (!_owner)
        return NSZeroRect;
    auto r = _owner->caretRect();
    return [self.window convertRectToScreen:[self convertRect:NSMakeRect(r.x, r.y, r.width, r.height)
                                                       toView:nil]];
}
@end

namespace oneui {
std::unique_ptr<Window> Window::create(std::wstring title, int width, int height) {
    WindowOptions o;
    o.title = std::move(title);
    o.width = width;
    o.height = height;
    return create(std::move(o));
}
std::unique_ptr<Window> Window::create(WindowOptions options) {
    return std::make_unique<macos::CocoaWindow>(std::move(options));
}
void SystemClipboard::setText(std::wstring text) {
    @autoreleasepool {
        [NSPasteboard.generalPasteboard clearContents];
        if (![NSPasteboard.generalPasteboard setString:macos::nativeText(text) forType:NSPasteboardTypeString])
            throw std::runtime_error("Cocoa clipboard write failed");
    }
}
std::wstring SystemClipboard::text() const {
    @autoreleasepool {
        return macos::wideText([NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString]);
    }
}
std::vector<MonitorInfo> enumerateMonitors() {
    std::vector<MonitorInfo> result;
    @autoreleasepool {
        for (NSScreen *screen in NSScreen.screens) {
            const NSRect b = screen.frame, w = screen.visibleFrame;
            result.push_back({static_cast<int>(result.size()),
                              {static_cast<float>(b.origin.x), static_cast<float>(b.origin.y),
                               static_cast<float>(b.size.width), static_cast<float>(b.size.height)},
                              {static_cast<float>(w.origin.x), static_cast<float>(w.origin.y),
                               static_cast<float>(w.size.width), static_cast<float>(w.size.height)},
                              static_cast<float>(screen.backingScaleFactor),
                              result.empty(),
                              macos::wideText(screen.localizedName)});
        }
    }
    return result;
}
namespace rendering {
} // namespace rendering
} // namespace oneui

int oneui_cocoa_set_window_backdrop(void* handle, int mode) {
    if (![NSThread isMainThread] || !handle) return 0;
    NSWindow* window = (__bridge NSWindow*)handle;
    if (![window isKindOfClass:[OneUiNativeWindow class]]) return 0;
    id<NSWindowDelegate> delegate = window.delegate;
    if (![delegate isKindOfClass:[OneUiNativeDelegate class]]) return 0;
    auto* owner = ((OneUiNativeDelegate*)delegate).owner;
    return owner && owner->setSystemBackdrop(mode) ? 1 : 0;
}

int oneui_cocoa_set_window_appearance(void* handle, int dark) {
    if (![NSThread isMainThread] || !handle) return 0;
    NSWindow* window = (__bridge NSWindow*)handle;
    if (![window isKindOfClass:[OneUiNativeWindow class]]) return 0;
    id<NSWindowDelegate> delegate = window.delegate;
    if (![delegate isKindOfClass:[OneUiNativeDelegate class]]) return 0;
    auto* owner = ((OneUiNativeDelegate*)delegate).owner;
    return owner && owner->setSystemAppearance(dark) ? 1 : 0;
}
