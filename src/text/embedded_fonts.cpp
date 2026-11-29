#include "platform/shared/skia_canvas.h"
#include "include/core/SkData.h"
#include "include/core/SkFontArguments.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkTypeface.h"
#include "embedded_font_provider.h"
#include "font_catalog.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <mutex>

namespace oneui::rendering {
namespace {
constexpr std::array<int, 9> weights{100, 200, 300, 400, 500, 600, 700, 800, 900};

std::mutex& embeddedFontMutex() {
    static std::mutex mutex;
    return mutex;
}
struct RegisteredFont { std::string family; sk_sp<SkData> data; };
std::vector<RegisteredFont>& registeredFonts() {
    static std::vector<RegisteredFont> fonts;
    return fonts;
}
bool canCreateWeightsLazily(SkTypeface& face) {
#if ONEUI_LAZY_EMBEDDED_FONTS && defined(_WIN32)
    // Other axes/ranges retain the established eager path. The nine styles
    // must have exactly the same metadata as their native weight instances.
    SkFontParameters::Variation::Axis axis;
    return face.getVariationDesignParameters({&axis, 1}) == 1 &&
           axis.tag == SkFontArguments::VariationPosition::Coordinate::wght &&
           axis.min == 100 && axis.max == 900;
#else
    return false;
#endif
}
} // namespace

namespace {
bool registerFontFromMemoryImpl(const void* data, std::size_t size,
                                const std::string& familyAlias, bool copyData) {
    if (!data || !size || familyAlias.empty()) return false;
    std::lock_guard<std::mutex> lock(embeddedFontMutex());
    for (const auto& font : registeredFonts())
        if (font.family == familyAlias && font.data->size() == size &&
            std::memcmp(font.data->data(), data, size) == 0) return true;
    auto fontData = copyData ? SkData::MakeWithCopy(data, size)
                             : SkData::MakeWithoutCopy(data, size);
    auto base = makeTypefaceFromData(fontData);
    if (!base) return false;
    const SkString alias(familyAlias.c_str());
    size_t registered = 0;
    if (canCreateWeightsLazily(*base)) {
        for (const int weight : weights) appendEmbeddedFont(base, alias, weight);
        registered = weights.size();
    } else if (base->getVariationDesignParameters({}) > 0) {
        for (const int weight : weights) {
            const SkFontArguments::VariationPosition::Coordinate coordinate{
                SkFontArguments::VariationPosition::Coordinate::wght, static_cast<float>(weight)};
            SkFontArguments arguments;
            arguments.setVariationDesignPosition({&coordinate, 1});
            auto instance = base->makeClone(arguments);
            if (instance) {
                appendEmbeddedFont(std::move(instance), alias);
                ++registered;
            }
        }
    }
    if (!registered) appendEmbeddedFont(std::move(base), alias);
    registeredFonts().push_back({familyAlias, std::move(fontData)});
    return true;
}
} // namespace

bool registerFontFromMemory(const void* data, std::size_t size, const std::string& familyAlias) {
    return registerFontFromMemoryImpl(data, size, familyAlias, true);
}

bool registerFontFromStaticMemory(const void* data, std::size_t size, const std::string& familyAlias) {
    return registerFontFromMemoryImpl(data, size, familyAlias, false);
}
std::vector<FontFamilyInfo> registeredFontFamilies() {
    std::lock_guard<std::mutex> lock(embeddedFontMutex());
    return describeFontFamilies(*makeEmbeddedFontManager());
}
} // namespace oneui::rendering
