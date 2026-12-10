#pragma once

// A single Direct2D effect node for Windows.UI.Composition. Implement the
// metadata interface here so the SDK doesn't need a deployed Win2D runtime.
#include <unknwn.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Effects.h>
#include <winrt/Windows.UI.Composition.h>
#include <windows.graphics.effects.interop.h>
#include <d2d1effects.h>

namespace oneui::win32::frost {
namespace effects = winrt::Windows::Graphics::Effects;
namespace abi = ABI::Windows::Graphics::Effects;
namespace composition = winrt::Windows::UI::Composition;

struct Gaussian : winrt::implements<Gaussian, effects::IGraphicsEffect,
        effects::IGraphicsEffectSource, abi::IGraphicsEffectD2D1Interop> {
    explicit Gaussian(float sigma) : sigma_(sigma) {}
    winrt::hstring Name() const { return name_; }
    void Name(const winrt::hstring& value) { name_ = value; }

    HRESULT STDMETHODCALLTYPE GetEffectId(GUID* id) noexcept override {
        *id = CLSID_D2D1GaussianBlur;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSourceCount(UINT* count) noexcept override {
        *count = 1;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSource(UINT index, abi::IGraphicsEffectSource** source) noexcept override {
        *source = nullptr;
        if (index != 0) return E_INVALIDARG;
        return winrt::get_unknown(input_)->QueryInterface(IID_PPV_ARGS(source));
    }
    HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT* count) noexcept override {
        *count = 3;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetProperty(UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept override {
        *value = nullptr;
        using winrt::Windows::Foundation::PropertyValue;
        try {
            winrt::Windows::Foundation::IInspectable property{nullptr};
            switch (index) {
            case D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION:
                property = PropertyValue::CreateSingle(sigma_);
                break;
            case D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION:
                property = PropertyValue::CreateUInt32(D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED);
                break;
            case D2D1_GAUSSIANBLUR_PROP_BORDER_MODE:
                property = PropertyValue::CreateUInt32(D2D1_BORDER_MODE_HARD);
                break;
            default: return E_INVALIDARG;
            }
            return winrt::get_unknown(property)->QueryInterface(IID_PPV_ARGS(value));
        } catch (...) { return winrt::to_hresult(); }
    }
    HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(LPCWSTR name, UINT* index,
            abi::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept override {
        if (!name || _wcsicmp(name, L"BlurAmount") != 0) return E_INVALIDARG;
        *index = D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION;
        *mapping = abi::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
private:
    float sigma_;
    winrt::hstring name_{L"Frost"};
    composition::CompositionEffectSourceParameter input_{L"Behind"};
};

inline composition::CompositionEffectBrush gaussianBrush(const composition::Compositor& compositor,
        const composition::CompositionBrush& source, float sigma) {
    auto factory = compositor.CreateEffectFactory(winrt::make<Gaussian>(sigma));
    if (factory.ExtendedError()) winrt::throw_hresult(factory.ExtendedError());
    auto brush = factory.CreateBrush();
    brush.SetSourceParameter(L"Behind", source);
    return brush;
}
} // namespace oneui::win32::frost
