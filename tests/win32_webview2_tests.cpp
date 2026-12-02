#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "oneui/oneui_c_api.h"
#include "oneui/oneui_webview2.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace {
using namespace std::chrono_literals;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

template <class Predicate>
bool waitFor(Predicate ready, std::chrono::milliseconds timeout = 12s) {
    const auto end = std::chrono::steady_clock::now() + timeout;
    do {
        if (ready()) return true;
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) return false;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        MsgWaitForMultipleObjectsEx(0, nullptr, 20, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    } while (std::chrono::steady_clock::now() < end);
    return ready();
}

class TestProfile {
public:
    TestProfile() {
        wchar_t temp[MAX_PATH]{};
        wchar_t name[MAX_PATH]{};
        const DWORD length = GetTempPathW(MAX_PATH, temp);
        require(length > 0 && length < MAX_PATH, "could not locate test output directory");
        require(GetTempFileNameW(temp, L"wv2", 0, name) != 0, "could not reserve test profile");
        require(DeleteFileW(name) && CreateDirectoryW(name, nullptr), "could not create test profile");
        path = name;
    }

    ~TestProfile() {
        const bool removed = waitFor([this] {
            std::error_code error;
            std::filesystem::remove_all(path, error);
            return !error;
        }, 3s);
        if (!removed) std::cerr << "Test profile still in use: " << path << '\n';
    }

    std::filesystem::path path;
};

class PageServer {
public:
    PageServer() {
        WSADATA data{};
        require(WSAStartup(MAKEWORD(2, 2), &data) == 0, "could not start Winsock");
        try {
            listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            require(listener != INVALID_SOCKET, "could not create loopback listener");
            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            require(bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0
                        && listen(listener, 1) == 0, "could not bind loopback listener");
            int length = sizeof(address);
            require(getsockname(listener, reinterpret_cast<sockaddr*>(&address), &length) == 0,
                    "could not determine test port");
            origin = L"http://127.0.0.1:" + std::to_wstring(ntohs(address.sin_port));
            worker = std::thread(serve, listener);
        } catch (...) {
            stop();
            throw;
        }
    }

    ~PageServer() { stop(); }
    std::wstring origin;

private:
    void stop() {
        if (listener != INVALID_SOCKET) closesocket(std::exchange(listener, INVALID_SOCKET));
        if (worker.joinable()) worker.join();
        WSACleanup();
    }

    static void serve(SOCKET server) {
        const SOCKET client = accept(server, nullptr, nullptr);
        if (client == INVALID_SOCKET) return;
        const DWORD timeout = 3000;
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
        char request[4096]{};
        if (recv(client, request, sizeof(request), 0) > 0) {
            const std::string body =
                "<!doctype html><meta charset=utf-8><style>body{margin:0;overflow:hidden;"
                "background:#254c61;color:white;font:20px sans-serif}</style>"
                "<main>OneUI WebView2</main><script>"
                "function report(){document.title=document.querySelector('main').textContent+' '+"
                "Math.round(innerWidth*devicePixelRatio)+'x'+Math.round(innerHeight*devicePixelRatio);}"
                "report();addEventListener('resize',report);</script>";
            const std::string response = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                "Connection: close\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
            for (size_t offset = 0; offset < response.size();) {
                const int sent = send(client, response.data() + offset,
                    static_cast<int>(response.size() - offset), 0);
                if (sent <= 0) break;
                offset += sent;
            }
        }
        shutdown(client, SD_SEND);
        closesocket(client);
    }

    SOCKET listener = INVALID_SOCKET;
    std::thread worker;
};

std::wstring title(const OneUiWebView2* view) {
    wchar_t buffer[128]{};
    const auto size = oneui_webview2_document_title(view, buffer, std::size(buffer));
    return size && size <= std::size(buffer) ? buffer : L"";
}

int run(bool simulateMissingRuntime) {
    TestProfile profile;
    if (simulateMissingRuntime) {
        const auto missingFolder = profile.path / L"missing-runtime";
        require(SetEnvironmentVariableW(L"WEBVIEW2_BROWSER_EXECUTABLE_FOLDER", missingFolder.c_str()),
                "could not set the process-local runtime override");
    }
    constexpr char windowTitle[] = "OneUI WebView2 integration";
    OneUiWindowOptionsUtf8 options{};
    options.title = {windowTitle, sizeof(windowTitle) - 1};
    options.width = 640;
    options.height = 480;
    options.resizable = 1;
    std::unique_ptr<OneUiWindow, decltype(&oneui_window_destroy)> window(
        oneui_window_create_utf8(&options), oneui_window_destroy);
    require(window && oneui_window_initialize_checked(window.get()), "could not initialize OneUI window");
    const auto parent = static_cast<HWND>(oneui_window_native_handle(window.get()));
    require(parent != nullptr, "OneUI window has no HWND");

    std::wstring page;
    const std::unique_ptr<OneUiWebView2, decltype(&oneui_webview2_destroy)> view(
        oneui_webview2_create(parent, profile.path.c_str()), oneui_webview2_destroy);
    require(view != nullptr, "could not create WebView2 host");
    oneui_webview2_set_bounds(view.get(), 12, 16, 340, 220);
    require(waitFor([&] { return oneui_webview2_state(view.get()) != ONEUI_WEBVIEW2_INITIALIZING; }),
            "WebView2 initialization timed out");
    const auto state = oneui_webview2_state(view.get());
    if (simulateMissingRuntime) {
        require(state == ONEUI_WEBVIEW2_RUNTIME_UNAVAILABLE, "missing runtime was not reported");
        require(!oneui_webview2_navigate(view.get(), L"https://example.invalid"),
                "host with missing runtime accepted navigation");
        return 0;
    }
    if (state == ONEUI_WEBVIEW2_RUNTIME_UNAVAILABLE) {
        std::cout << "WebView2 system runtime is unavailable\n";
        return 77;
    }
    if (state != ONEUI_WEBVIEW2_READY) {
        std::cerr << "WebView2 initialization HRESULT 0x" << std::hex << oneui_webview2_error(view.get()) << '\n';
        return 1;
    }
    PageServer server;
    page = server.origin + L"/community";
    oneui_webview2_set_navigation_filter(view.get(), [](const wchar_t* uri, void* data) {
        return *static_cast<const std::wstring*>(data) == uri ? 1 : 0;
    }, &page);

    ShowWindow(parent, SW_SHOWNOACTIVATE);
    oneui_webview2_set_visible(view.get(), 1);
    require(oneui_webview2_navigate(view.get(), page.c_str()) != 0, "WebView2 rejected the fixture URI");
    require(waitFor([&] {
        return oneui_webview2_navigation_state(view.get()) == ONEUI_WEBVIEW2_NAVIGATION_SUCCEEDED
            && title(view.get()) == L"OneUI WebView2 340x220";
    }), "WebView2 did not load into the initial 340x220 viewport");
    oneui_webview2_set_bounds(view.get(), 28, 24, 460, 295);
    require(waitFor([&] { return title(view.get()) == L"OneUI WebView2 460x295"; }),
            "WebView2 DOM did not report the resized viewport");
    oneui_webview2_set_bounds(view.get(), 12, 16, 340, 220);
    require(waitFor([&] { return title(view.get()) == L"OneUI WebView2 340x220"; }),
            "WebView2 DOM did not report the restored viewport");
    require(oneui_webview2_set_document_script(view.get(), L"document.title = 'Native appearance'"),
            "could not set the host document script");
    require(waitFor([&] { return title(view.get()) == L"Native appearance"; }),
            "the host document script did not update the current page");
    PageServer nextServer;
    page = nextServer.origin + L"/community";
    require(oneui_webview2_navigate(view.get(), page.c_str()) != 0, "could not load the second fixture");
    require(waitFor([&] {
        return oneui_webview2_navigation_state(view.get()) == ONEUI_WEBVIEW2_NAVIGATION_SUCCEEDED
            && title(view.get()) == L"Native appearance";
    }), "the host document script did not update the next document");
    require(oneui_webview2_set_document_script(view.get(), L""), "could not clear the document script");
    require(oneui_webview2_focus(view.get()) != 0, "could not focus visible WebView2");
    oneui_webview2_set_visible(view.get(), 0);
    require(oneui_webview2_focus(view.get()) == 0, "hidden WebView2 accepted focus");
    const std::wstring blocked = server.origin + L"/blocked";
    require(oneui_webview2_navigate(view.get(), blocked.c_str()) != 0, "could not start policy test");
    require(waitFor([&] {
        return oneui_webview2_navigation_state(view.get()) == ONEUI_WEBVIEW2_NAVIGATION_FAILED;
    }), "host navigation filter did not cancel a blocked URI");
    require(oneui_webview2_set_document_script(view.get(), L"document.title = 'Session updated'"),
            "could not update the script after a canceled navigation");
    require(waitFor([&] { return title(view.get()) == L"Session updated"; }),
            "a canceled navigation stopped updates to the visible document");
    std::wcout << L"Loaded live HTML, resized to 460x295, and restored " << title(view.get()) << L"\n";
    window.reset();
    require(oneui_webview2_state(view.get()) == ONEUI_WEBVIEW2_FAILED
                && !oneui_webview2_focus(view.get()), "child host stayed active after its OneUI window closed");
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    try {
        return run(argc == 2 && std::string_view(argv[1]) == "--missing-runtime");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
