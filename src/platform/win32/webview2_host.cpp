#include "oneui/oneui_webview2.h"

#include <windows.h>
#include <commctrl.h>
#include <wrl.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

#include <algorithm>
#include <memory>
#include <new>
#include <string>

namespace {
using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;

constexpr HRESULT runtimeMissing = HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);

LRESULT CALLBACK parentWindowProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);

struct Host {
    HWND parent = nullptr;
    HWND container = nullptr;
    bool comInitialized = false;
    bool show = false;
    int width = 0;
    int height = 0;
    OneUiWebView2State state = ONEUI_WEBVIEW2_INITIALIZING;
    OneUiWebView2NavigationState navigation = ONEUI_WEBVIEW2_NAVIGATION_IDLE;
    bool documentAvailable = false;
    UINT64 navigationId = 0;
    HRESULT error = S_OK;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> browser;
    OneUiWebView2NavigationFilter filter = nullptr;
    void* filterData = nullptr;
    std::wstring documentScript;

    HRESULT applyDocumentScript() const {
        if (documentScript.empty()) return S_OK;
        return browser->ExecuteScript(documentScript.c_str(), nullptr);
    }

    ~Host() {
        if (controller) controller->Close();
        browser.Reset();
        controller.Reset();
        if (container) DestroyWindow(container);
        if (parent) RemoveWindowSubclass(parent, parentWindowProc, reinterpret_cast<UINT_PTR>(this));
        if (comInitialized) CoUninitialize();
    }

    void fail(HRESULT reason) {
        error = reason;
        state = reason == runtimeMissing ? ONEUI_WEBVIEW2_RUNTIME_UNAVAILABLE : ONEUI_WEBVIEW2_FAILED;
        if (controller) controller->Close();
        browser.Reset();
        controller.Reset();
        if (container) ShowWindow(container, SW_HIDE);
    }

    void syncViewport() const {
        if (!container) return;
        const bool visible = controller && show && width > 0 && height > 0;
        const HWND focus = GetFocus();
        if (!visible && parent && (focus == container || IsChild(container, focus))) {
            SetFocus(parent);
        }
        ShowWindow(container, visible ? SW_SHOWNA : SW_HIDE);
        if (controller) {
            const RECT viewport{0, 0, width, height};
            controller->put_Bounds(viewport);
            controller->put_IsVisible(visible);
        }
    }
};

LRESULT CALLBACK parentWindowProc(
    HWND window, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR subclass, DWORD_PTR data) {
    auto& host = *reinterpret_cast<Host*>(data);
    if (message == WM_NCDESTROY) {
        host.parent = nullptr;
        host.state = ONEUI_WEBVIEW2_FAILED;
        host.error = E_HANDLE;
        RemoveWindowSubclass(window, parentWindowProc, subclass);
    } else if (message == WM_WINDOWPOSCHANGED && host.controller) {
        host.controller->NotifyParentWindowPositionChanged();
    }
    return DefSubclassProc(window, message, wparam, lparam);
}

LRESULT CALLBACK hostWindowProc(
    HWND window, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR subclass, DWORD_PTR data) {
    auto& host = *reinterpret_cast<Host*>(data);
    if (message == WM_NCDESTROY) {
        host.container = nullptr;
        RemoveWindowSubclass(window, hostWindowProc, subclass);
    } else if (message == WM_WINDOWPOSCHANGED && host.controller) {
        host.controller->NotifyParentWindowPositionChanged();
    }
    return DefSubclassProc(window, message, wparam, lparam);
}

HRESULT configureBrowser(const std::shared_ptr<Host>& host) {
    ComPtr<ICoreWebView2Settings> settings;
    HRESULT result = host->browser->get_Settings(settings.GetAddressOf());
    if (FAILED(result)) return result;
    if (FAILED(result = settings->put_AreHostObjectsAllowed(FALSE))) return result;
    if (FAILED(result = settings->put_IsWebMessageEnabled(FALSE))) return result;
    if (FAILED(result = settings->put_AreDevToolsEnabled(FALSE))) return result;

    const std::weak_ptr<Host> weak = host;
    EventRegistrationToken token{};
    auto starting = Callback<ICoreWebView2NavigationStartingEventHandler>(
        [weak](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
            const auto live = weak.lock();
            if (!live || !live->container) return args->put_Cancel(TRUE);
            if (FAILED(args->get_NavigationId(&live->navigationId))) return args->put_Cancel(TRUE);
            live->navigation = ONEUI_WEBVIEW2_NAVIGATION_LOADING;
            if (live->filter) {
                PWSTR uri = nullptr;
                const HRESULT hr = args->get_Uri(&uri);
                const bool allowed = SUCCEEDED(hr) && uri && live->filter(uri, live->filterData);
                CoTaskMemFree(uri);
                if (!allowed) {
                    live->navigation = ONEUI_WEBVIEW2_NAVIGATION_FAILED;
                    return args->put_Cancel(TRUE);
                }
            }
            return S_OK;
        });
    if (!starting) return E_OUTOFMEMORY;
    result = host->browser->add_NavigationStarting(starting.Get(), &token);
    if (FAILED(result)) return result;

    auto completed = Callback<ICoreWebView2NavigationCompletedEventHandler>(
        [weak](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
            const auto live = weak.lock();
            UINT64 id = 0;
            BOOL succeeded = FALSE;
            if (live && SUCCEEDED(args->get_NavigationId(&id)) && id == live->navigationId) {
                if (FAILED(args->get_IsSuccess(&succeeded))) succeeded = FALSE;
                live->navigation = succeeded ? ONEUI_WEBVIEW2_NAVIGATION_SUCCEEDED
                                            : ONEUI_WEBVIEW2_NAVIGATION_FAILED;
                if (succeeded) live->documentAvailable = true;
                if (live->documentAvailable && live->browser && live->container) {
                    live->applyDocumentScript();
                }
            }
            return S_OK;
        });
    if (!completed) return E_OUTOFMEMORY;
    result = host->browser->add_NavigationCompleted(completed.Get(), &token);
    if (FAILED(result)) return result;

    auto newWindow = Callback<ICoreWebView2NewWindowRequestedEventHandler>(
        [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
            return args->put_Handled(TRUE);
        });
    if (!newWindow) return E_OUTOFMEMORY;
    return host->browser->add_NewWindowRequested(newWindow.Get(), &token);
}

void createController(const std::shared_ptr<Host>& host, ICoreWebView2Environment* environment) {
    const std::weak_ptr<Host> weak = host;
    auto handler = Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
        [weak](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT {
            const auto live = weak.lock();
            if (!live || !live->container) {
                if (controller) controller->Close();
                return S_OK;
            }
            if (FAILED(result) || !controller) {
                live->fail(FAILED(result) ? result : E_UNEXPECTED);
                return S_OK;
            }
            live->controller = controller;
            result = controller->get_CoreWebView2(live->browser.GetAddressOf());
            if (SUCCEEDED(result) && live->browser) result = configureBrowser(live);
            if (FAILED(result) || !live->browser) {
                live->fail(FAILED(result) ? result : E_UNEXPECTED);
                return S_OK;
            }
            live->syncViewport();
            live->state = ONEUI_WEBVIEW2_READY;
            return S_OK;
        });
    const HRESULT result = handler
        ? environment->CreateCoreWebView2Controller(host->container, handler.Get())
        : E_OUTOFMEMORY;
    if (FAILED(result)) host->fail(result);
}

void initialize(const std::shared_ptr<Host>& host, HWND parent, const wchar_t* dataFolder) {
    HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(result)) {
        host->fail(result);
        return;
    }
    host->comInitialized = true;

    auto options = Make<CoreWebView2EnvironmentOptions>();
    if (!options) {
        host->fail(E_OUTOFMEMORY);
        return;
    }
    result = options->put_ReleaseChannels(COREWEBVIEW2_RELEASE_CHANNELS_STABLE);
    if (FAILED(result)) {
        host->fail(result);
        return;
    }
    host->container = CreateWindowExW(
        0, L"STATIC", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
        0, 0, 0, 0, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!host->container) {
        host->fail(HRESULT_FROM_WIN32(GetLastError()));
        return;
    }
    if (!SetWindowSubclass(host->container, hostWindowProc, 0, reinterpret_cast<DWORD_PTR>(host.get()))) {
        host->fail(E_FAIL);
        return;
    }
    const auto identity = reinterpret_cast<UINT_PTR>(host.get());
    if (!SetWindowSubclass(parent, parentWindowProc, identity, identity)) {
        host->fail(E_FAIL);
        return;
    }
    host->parent = parent;

    const std::weak_ptr<Host> weak = host;
    auto handler = Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [weak](HRESULT status, ICoreWebView2Environment* environment) -> HRESULT {
            if (const auto live = weak.lock(); live && live->container) {
                if (FAILED(status) || !environment) live->fail(FAILED(status) ? status : E_UNEXPECTED);
                else createController(live, environment);
            }
            return S_OK;
        });
    result = handler
        ? CreateCoreWebView2EnvironmentWithOptions(nullptr, dataFolder, options.Get(), handler.Get())
        : E_OUTOFMEMORY;
    if (FAILED(result)) host->fail(result);
}
} // namespace

struct OneUiWebView2 {
    std::shared_ptr<Host> host;
};

OneUiWebView2* oneui_webview2_create(void* parent_hwnd, const wchar_t* user_data_folder) {
    const auto parent = static_cast<HWND>(parent_hwnd);
    if (!parent || GetWindowThreadProcessId(parent, nullptr) != GetCurrentThreadId()
        || !user_data_folder || !*user_data_folder) return nullptr;
    try {
        auto view = std::make_unique<OneUiWebView2>();
        view->host = std::make_shared<Host>();
        initialize(view->host, parent, user_data_folder);
        return view.release();
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}

void oneui_webview2_destroy(OneUiWebView2* view) { delete view; }

OneUiWebView2State oneui_webview2_state(const OneUiWebView2* view) {
    return view ? view->host->state : ONEUI_WEBVIEW2_FAILED;
}

long oneui_webview2_error(const OneUiWebView2* view) {
    return view ? view->host->error : E_INVALIDARG;
}

void oneui_webview2_set_bounds(OneUiWebView2* view, int x, int y, int width, int height) {
    if (!view || !view->host->container) return;
    auto& host = *view->host;
    host.width = (std::max)(width, 0);
    host.height = (std::max)(height, 0);
    SetWindowPos(host.container, nullptr, x, y, host.width, host.height, SWP_NOZORDER | SWP_NOACTIVATE);
    host.syncViewport();
}

void oneui_webview2_set_visible(OneUiWebView2* view, int visible) {
    if (!view) return;
    view->host->show = visible != 0;
    view->host->syncViewport();
}

int oneui_webview2_focus(OneUiWebView2* view) {
    return view && view->host->controller && view->host->container
        && IsWindowVisible(view->host->container)
        && SUCCEEDED(view->host->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC));
}

void oneui_webview2_set_navigation_filter(
    OneUiWebView2* view, OneUiWebView2NavigationFilter filter, void* user_data) {
    if (!view) return;
    view->host->filter = filter;
    view->host->filterData = user_data;
}

int oneui_webview2_navigate(OneUiWebView2* view, const wchar_t* uri) {
    if (!view || !view->host->browser || !view->host->container || !uri || !*uri) return 0;
    auto& host = *view->host;
    host.navigation = ONEUI_WEBVIEW2_NAVIGATION_LOADING;
    if (SUCCEEDED(host.browser->Navigate(uri))) return 1;
    host.navigation = ONEUI_WEBVIEW2_NAVIGATION_FAILED;
    return 0;
}

OneUiWebView2NavigationState oneui_webview2_navigation_state(const OneUiWebView2* view) {
    return view ? view->host->navigation : ONEUI_WEBVIEW2_NAVIGATION_IDLE;
}

int oneui_webview2_set_document_script(OneUiWebView2* view, const wchar_t* script) {
    if (!view || !view->host->container || !script) return 0;
    auto& host = *view->host;
    try {
        host.documentScript = script;
    } catch (const std::bad_alloc&) {
        return 0;
    }
    return !host.documentAvailable || host.navigation == ONEUI_WEBVIEW2_NAVIGATION_LOADING ||
        (host.browser && SUCCEEDED(host.applyDocumentScript()));
}

size_t oneui_webview2_document_title(const OneUiWebView2* view, wchar_t* buffer, size_t capacity) {
    if (!view || !view->host->browser || !view->host->container) return 0;
    PWSTR title = nullptr;
    if (FAILED(view->host->browser->get_DocumentTitle(&title)) || !title) return 0;
    const size_t size = wcslen(title) + 1;
    if (buffer && capacity >= size) wmemcpy(buffer, title, size);
    CoTaskMemFree(title);
    return size;
}
