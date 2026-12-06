#include "oneui/platform/wkwebview_macos.h"

#import <Cocoa/Cocoa.h>
#import <CommonCrypto/CommonDigest.h>
#import <WebKit/WebKit.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <new>
#include <string>

@class OneUiWkWebViewDelegate;

namespace {

NSView* resolveHostContainer(NSWindow* window) {
    if (!window) return nil;
    NSView* root = window.contentView;
    if (!root) return nil;
    if ([root isFlipped]) return root;
    // When WindowBackdrop wraps OneUiNativeView in an unflipped container,
    // prefer the flipped OneUiNativeView so coordinates stay top-left and
    // the WKWebView stays attached above the backdrop effect view.
    for (NSView* subview in root.subviews) {
        if ([subview isFlipped]) return subview;
    }
    return root;
}

NSUUID* deterministicProfileUuid(const char* profileId) {
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(profileId, static_cast<CC_LONG>(std::strlen(profileId)), digest);
    uuid_t bytes;
    std::memcpy(bytes, digest, sizeof(bytes));
    bytes[6] = static_cast<unsigned char>((bytes[6] & 0x0F) | 0x50); // Version 5
    bytes[8] = static_cast<unsigned char>((bytes[8] & 0x3F) | 0x80); // RFC 4122 variant
    return [[NSUUID alloc] initWithUUIDBytes:bytes];
}

struct Host {
    __weak NSWindow* parent = nil;
    WKWebView* webView = nil;
    OneUiWkWebViewDelegate* delegate = nil;
    id closeObserver = nil;
    __weak WKNavigation* activeNavigation = nil;

    bool show = false;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    OneUiWkWebViewState state = ONEUI_WKWEBVIEW_INITIALIZING;
    OneUiWkWebViewNavigationState navigation = ONEUI_WKWEBVIEW_NAVIGATION_IDLE;
    bool documentAvailable = false;
    long error = 0;

    OneUiWkWebViewNavigationFilter filter = nullptr;
    void* filterData = nullptr;
    std::string documentScript;

    void detachNative() {
        if (closeObserver) {
            [[NSNotificationCenter defaultCenter] removeObserver:closeObserver];
            closeObserver = nil;
        }
        if (webView) {
            NSWindow* window = webView.window;
            NSView* superview = webView.superview;
            if (window && superview && [window.firstResponder isKindOfClass:[NSView class]]) {
                NSView* responder = static_cast<NSView*>(window.firstResponder);
                if (responder == webView || [responder isDescendantOf:webView]) {
                    [window makeFirstResponder:superview];
                }
            }
            webView.navigationDelegate = nil;
            webView.UIDelegate = nil;
            [webView.configuration.userContentController removeAllUserScripts];
            [webView stopLoading];
            [webView removeFromSuperview];
            webView = nil;
        }
        delegate = nil;
        activeNavigation = nil;
        parent = nil;
    }

    ~Host() {
        detachNative();
    }

    void syncUserScript() const {
        if (!webView) return;
        WKUserContentController* controller = webView.configuration.userContentController;
        [controller removeAllUserScripts];
        if (!documentScript.empty()) {
            NSString* source = [NSString stringWithUTF8String:documentScript.c_str()];
            if (source) {
                WKUserScript* userScript =
                    [[WKUserScript alloc] initWithSource:source
                                           injectionTime:WKUserScriptInjectionTimeAtDocumentEnd
                                        forMainFrameOnly:YES];
                [controller addUserScript:userScript];
            }
        }
    }

    void applyDocumentScript() const {
        if (!webView || documentScript.empty()) return;
        NSString* source = [NSString stringWithUTF8String:documentScript.c_str()];
        if (source) {
            [webView evaluateJavaScript:source completionHandler:nil];
        }
    }

    void syncViewport() const {
        if (!webView) return;
        NSView* superview = webView.superview;
        if (!superview) {
            webView.hidden = YES;
            return;
        }
        const bool visible = show && width > 0 && height > 0 && state == ONEUI_WKWEBVIEW_READY;
        NSWindow* window = webView.window;
        if (!visible && window && [window.firstResponder isKindOfClass:[NSView class]]) {
            NSView* responder = static_cast<NSView*>(window.firstResponder);
            if (responder == webView || [responder isDescendantOf:webView]) {
                [window makeFirstResponder:superview];
            }
        }
        CGFloat frameY = static_cast<CGFloat>(y);
        if (![superview isFlipped]) {
            frameY = superview.bounds.size.height - static_cast<CGFloat>(y) - static_cast<CGFloat>(height);
        }
        const NSRect frame = NSMakeRect(
            static_cast<CGFloat>(x),
            frameY,
            static_cast<CGFloat>(width),
            static_cast<CGFloat>(height));
        if (!NSEqualRects(webView.frame, frame)) {
            webView.frame = frame;
        }
        webView.hidden = visible ? NO : YES;
        if (visible && webView.layer) {
            webView.layer.zPosition = 10.0;
        }
    }
};

} // namespace

@interface OneUiWkWebViewDelegate : NSObject <WKNavigationDelegate, WKUIDelegate>
@property (nonatomic, assign) std::weak_ptr<Host> host;
@end

@implementation OneUiWkWebViewDelegate

- (void)webView:(WKWebView*)webView
    decidePolicyForNavigationAction:(WKNavigationAction*)navigationAction
                    decisionHandler:(void (^)(WKNavigationActionPolicy))decisionHandler {
    (void)webView;
    const auto live = self.host.lock();
    if (!live || !live->webView) {
        decisionHandler(WKNavigationActionPolicyCancel);
        return;
    }
    if (!navigationAction.targetFrame) {
        // Block popup / target="_blank" windows, matching Win32 NewWindowRequested handling.
        decisionHandler(WKNavigationActionPolicyCancel);
        return;
    }
    if (!navigationAction.targetFrame.isMainFrame) {
        decisionHandler(WKNavigationActionPolicyAllow);
        return;
    }

    NSString* urlString = navigationAction.request.URL.absoluteString ?: @"";
    if (live->filter) {
        const char* utf8 = urlString.UTF8String;
        const bool allowed = utf8 && live->filter(utf8, live->filterData) != 0;
        if (!allowed) {
            if (!live->documentAvailable) {
                live->navigation = ONEUI_WKWEBVIEW_NAVIGATION_FAILED;
            }
            decisionHandler(WKNavigationActionPolicyCancel);
            return;
        }
    }
    live->navigation = ONEUI_WKWEBVIEW_NAVIGATION_LOADING;
    decisionHandler(WKNavigationActionPolicyAllow);
}

- (void)webView:(WKWebView*)webView didStartProvisionalNavigation:(WKNavigation*)navigation {
    (void)webView;
    if (const auto live = self.host.lock()) {
        live->activeNavigation = navigation;
        live->navigation = ONEUI_WKWEBVIEW_NAVIGATION_LOADING;
    }
}

- (void)webView:(WKWebView*)webView didFinishNavigation:(WKNavigation*)navigation {
    (void)webView;
    if (const auto live = self.host.lock()) {
        if (!live->activeNavigation || live->activeNavigation == navigation) {
            live->navigation = ONEUI_WKWEBVIEW_NAVIGATION_SUCCEEDED;
            live->documentAvailable = true;
            live->applyDocumentScript();
        }
    }
}

- (void)webView:(WKWebView*)webView
    didFailProvisionalNavigation:(WKNavigation*)navigation
                       withError:(NSError*)error {
    (void)webView;
    if (const auto live = self.host.lock()) {
        if (!live->activeNavigation || live->activeNavigation == navigation) {
            const bool cancelled = error
                && (([error.domain isEqualToString:NSURLErrorDomain] && error.code == NSURLErrorCancelled)
                    || ([error.domain isEqualToString:@"WebKitErrorDomain"] && error.code == 102));
            if (!(cancelled && live->documentAvailable)) {
                live->navigation = ONEUI_WKWEBVIEW_NAVIGATION_FAILED;
                if (error) live->error = static_cast<long>(error.code);
            }
        }
    }
}

- (void)webView:(WKWebView*)webView
      didFailNavigation:(WKNavigation*)navigation
              withError:(NSError*)error {
    (void)webView;
    if (const auto live = self.host.lock()) {
        if (!live->activeNavigation || live->activeNavigation == navigation) {
            const bool cancelled = error
                && [error.domain isEqualToString:NSURLErrorDomain]
                && error.code == NSURLErrorCancelled;
            if (!(cancelled && live->documentAvailable)) {
                live->navigation = ONEUI_WKWEBVIEW_NAVIGATION_FAILED;
                if (error) live->error = static_cast<long>(error.code);
            }
        }
    }
}

- (WKWebView*)webView:(WKWebView*)webView
    createWebViewWithConfiguration:(WKWebViewConfiguration*)configuration
               forNavigationAction:(WKNavigationAction*)navigationAction
                    windowFeatures:(WKWindowFeatures*)windowFeatures {
    (void)webView;
    (void)configuration;
    (void)navigationAction;
    (void)windowFeatures;
    return nil;
}

- (void)webViewWebContentProcessDidTerminate:(WKWebView*)webView {
    (void)webView;
    if (const auto live = self.host.lock()) {
        live->navigation = ONEUI_WKWEBVIEW_NAVIGATION_FAILED;
    }
}

@end

struct OneUiWkWebView {
    std::shared_ptr<Host> host;
};

OneUiWkWebView* oneui_wkwebview_create(void* parent_ns_window, const char* profile_id) {
    if (![NSThread isMainThread] || !parent_ns_window) return nullptr;
    NSWindow* window = (__bridge NSWindow*)parent_ns_window;
    if (![window isKindOfClass:[NSWindow class]]) return nullptr;
    NSView* container = resolveHostContainer(window);
    if (!container) return nullptr;

    @autoreleasepool {
        try {
            auto view = std::make_unique<OneUiWkWebView>();
            auto host = std::make_shared<Host>();
            view->host = host;

            WKWebViewConfiguration* config = [[WKWebViewConfiguration alloc] init];
            config.userContentController = [[WKUserContentController alloc] init];
            config.defaultWebpagePreferences.allowsContentJavaScript = YES;
            if (@available(macOS 14.0, *)) {
                if (profile_id && *profile_id) {
                    NSUUID* uuid = deterministicProfileUuid(profile_id);
                    config.websiteDataStore = [WKWebsiteDataStore dataStoreForIdentifier:uuid];
                } else {
                    config.websiteDataStore = [WKWebsiteDataStore defaultDataStore];
                }
            } else {
                config.websiteDataStore = [WKWebsiteDataStore defaultDataStore];
            }

            WKWebView* webView = [[WKWebView alloc] initWithFrame:NSZeroRect configuration:config];
            if (!webView) {
                host->state = ONEUI_WKWEBVIEW_FAILED;
                host->error = -1;
                return view.release();
            }

            webView.hidden = YES;
            webView.autoresizingMask = NSViewNotSizable;
            webView.allowsBackForwardNavigationGestures = NO;
            webView.allowsMagnification = NO;
            webView.wantsLayer = YES;
            if (webView.layer) {
                webView.layer.zPosition = 10.0;
            }
            @try {
                [webView setValue:@NO forKey:@"drawsBackground"];
            } @catch (NSException*) {
            }

            OneUiWkWebViewDelegate* delegate = [[OneUiWkWebViewDelegate alloc] init];
            delegate.host = host;
            webView.navigationDelegate = delegate;
            webView.UIDelegate = delegate;

            [container addSubview:webView positioned:NSWindowAbove relativeTo:nil];

            host->parent = window;
            host->webView = webView;
            host->delegate = delegate;
            host->state = ONEUI_WKWEBVIEW_READY;

            std::weak_ptr<Host> weak = host;
            host->closeObserver = [[NSNotificationCenter defaultCenter]
                addObserverForName:NSWindowWillCloseNotification
                            object:window
                             queue:nil
                        usingBlock:^(NSNotification* note) {
                            (void)note;
                            if (const auto live = weak.lock()) {
                                live->state = ONEUI_WKWEBVIEW_FAILED;
                                live->error = -2;
                                live->detachNative();
                            }
                        }];

            host->syncViewport();
            return view.release();
        } catch (const std::bad_alloc&) {
            return nullptr;
        }
    }
}

void oneui_wkwebview_destroy(OneUiWkWebView* view) {
    if (!view) return;
    @autoreleasepool {
        delete view;
    }
}

OneUiWkWebViewState oneui_wkwebview_state(const OneUiWkWebView* view) {
    return view ? view->host->state : ONEUI_WKWEBVIEW_FAILED;
}

long oneui_wkwebview_error(const OneUiWkWebView* view) {
    return view ? view->host->error : -1;
}

void oneui_wkwebview_set_bounds(OneUiWkWebView* view, int x, int y, int width, int height) {
    if (![NSThread isMainThread] || !view || !view->host->webView) return;
    auto& host = *view->host;
    host.x = x;
    host.y = y;
    host.width = std::max(width, 0);
    host.height = std::max(height, 0);
    host.syncViewport();
}

int oneui_wkwebview_parent_size(const OneUiWkWebView* view, int* width, int* height) {
    if (![NSThread isMainThread] || !view || !view->host->webView || !width || !height) return 0;
    NSView* superview = view->host->webView.superview;
    if (!superview) return 0;
    const NSSize size = superview.bounds.size;
    *width = std::max(0, static_cast<int>(std::lround(size.width)));
    *height = std::max(0, static_cast<int>(std::lround(size.height)));
    return 1;
}

void oneui_wkwebview_set_visible(OneUiWkWebView* view, int visible) {
    if (![NSThread isMainThread] || !view) return;
    view->host->show = visible != 0;
    view->host->syncViewport();
}

int oneui_wkwebview_focus(OneUiWkWebView* view) {
    if (![NSThread isMainThread] || !view || !view->host->webView) return 0;
    WKWebView* webView = view->host->webView;
    if (webView.hidden || !webView.window) return 0;
    return [webView.window makeFirstResponder:webView] ? 1 : 0;
}

void oneui_wkwebview_set_navigation_filter(
    OneUiWkWebView* view, OneUiWkWebViewNavigationFilter filter, void* user_data) {
    if (!view) return;
    view->host->filter = filter;
    view->host->filterData = user_data;
}

int oneui_wkwebview_navigate(OneUiWkWebView* view, const char* uri) {
    if (![NSThread isMainThread] || !view || !view->host->webView || !uri || !*uri) return 0;
    @autoreleasepool {
        NSString* urlString = [NSString stringWithUTF8String:uri];
        if (!urlString) return 0;
        NSURL* url = [NSURL URLWithString:urlString];
        if (!url) return 0;
        auto& host = *view->host;
        host.navigation = ONEUI_WKWEBVIEW_NAVIGATION_LOADING;
        NSURLRequest* request = [NSURLRequest requestWithURL:url];
        WKNavigation* nav = [host.webView loadRequest:request];
        if (!nav) {
            host.navigation = ONEUI_WKWEBVIEW_NAVIGATION_FAILED;
            return 0;
        }
        host.activeNavigation = nav;
        return 1;
    }
}

int oneui_wkwebview_set_document_script(OneUiWkWebView* view, const char* script) {
    if (![NSThread isMainThread] || !view || !view->host->webView || !script) return 0;
    @autoreleasepool {
        auto& host = *view->host;
        try {
            host.documentScript = script;
        } catch (const std::bad_alloc&) {
            return 0;
        }
        host.syncUserScript();
        if (host.documentAvailable) {
            host.applyDocumentScript();
        }
        return 1;
    }
}

OneUiWkWebViewNavigationState oneui_wkwebview_navigation_state(const OneUiWkWebView* view) {
    return view ? view->host->navigation : ONEUI_WKWEBVIEW_NAVIGATION_IDLE;
}

size_t oneui_wkwebview_document_title(
    const OneUiWkWebView* view, char* buffer, size_t capacity) {
    if (![NSThread isMainThread] || !view || !view->host->webView) return 0;
    @autoreleasepool {
        NSString* title = view->host->webView.title;
        if (!title || title.length == 0) return 0;
        const char* utf8 = title.UTF8String;
        if (!utf8) return 0;
        const size_t len = std::strlen(utf8);
        if (len == 0) return 0;
        if (!buffer || capacity == 0) return len + 1;
        const size_t copyLen = std::min(len, capacity - 1);
        std::memcpy(buffer, utf8, copyLen);
        buffer[copyLen] = '\0';
        return copyLen + 1;
    }
}
