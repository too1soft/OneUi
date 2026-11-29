#include "font_catalog.h"
#include "platform/shared/skia_canvas.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkTypeface.h"
#include <algorithm>
#include <stdexcept>

namespace oneui::rendering {
std::vector<FontFamilyInfo> describeFontFamilies(SkFontMgr& manager) {
    std::vector<FontFamilyInfo> result;
    const int count = manager.countFamilies();
    for (int i = 0; i < count; ++i) {
        SkString name;
        manager.getFamilyName(i, &name);
        if (name.isEmpty()) continue;
        auto styles = manager.createStyleSet(i);
        auto face = styles ? styles->matchStyle(SkFontStyle::Normal()) : nullptr;
        result.push_back({std::string(name.c_str(), name.size()), face && face->isFixedPitch()});
    }
    return result;
}
} // namespace oneui::rendering

namespace oneui {
namespace {
std::vector<FontFamilyInfo> fontCatalog(bool includeRegistered) {
    auto manager = rendering::makePlatformFontManager();
    if (!manager && !includeRegistered) throw std::runtime_error("System font manager unavailable");
    auto result = includeRegistered ? rendering::registeredFontFamilies() : std::vector<FontFamilyInfo>{};
    if (manager) {
        auto system = rendering::describeFontFamilies(*manager);
        result.insert(result.end(), system.begin(), system.end());
    }
    if (!manager && result.empty()) throw std::runtime_error("System font manager unavailable");
    // Match painting: application fonts take precedence over installed names.
    std::stable_sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        return a.family < b.family;
    });
    result.erase(std::unique(result.begin(), result.end(), [](const auto& a, const auto& b) {
        return a.family == b.family;
    }), result.end());
    return result;
}
} // namespace

std::vector<FontFamilyInfo> enumerateSystemFonts() { return fontCatalog(false); }
std::vector<FontFamilyInfo> enumerateAvailableFonts() { return fontCatalog(true); }
} // namespace oneui
