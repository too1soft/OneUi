#include "platform/win32/window_win32_gaussian.h"
#include "platform/win32/window_win32_host_frost.h"
#include <winrt/Windows.System.h>
#include <dispatcherqueue.h>
#include <cstdio>

int main() {
    using namespace oneui::win32::frost;
    using namespace winrt::Windows::System;
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    try {
        DispatcherQueueController queue{nullptr};
        DispatcherQueueOptions options{sizeof(options), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE};
        winrt::check_hresult(CreateDispatcherQueueController(options,
            reinterpret_cast<PDISPATCHERQUEUECONTROLLER*>(winrt::put_abi(queue))));
        composition::Compositor compositor;
        // Exercise the real WinRT factory, including all three D2D properties,
        // without taking a screenshot or requiring a particular user's wallpaper.
        auto sprite = compositor.CreateSpriteVisual();
        auto host = compositor.CreateHostBackdropBrush();
        for (auto dpi : {96u, 144u, 192u}) {
            auto effect = gaussianBrush(compositor, host, sigmaForDpi(dpi));
            sprite.Brush(effect);
            if (!sprite.Brush() || effect.GetSourceParameter(L"Behind") != host) return 1;
            sprite.Brush(nullptr);

            auto glass = liquidGlassBrush(compositor, host, liquidGlassSigmaForDpi(dpi));
            sprite.Brush(glass);
            if (!sprite.Brush() || glass.GetSourceParameter(L"Behind") != host) return 1;
            sprite.Brush(nullptr);
        }
    } catch (const winrt::hresult_error& error) {
        std::fprintf(stderr, "Cannot bind Gaussian effect: 0x%08x\n", static_cast<unsigned>(error.code().value));
        return 1;
    }
    return 0;
}
