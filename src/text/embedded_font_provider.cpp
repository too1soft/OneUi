#include "embedded_font_registry.h"
#include "include/core/SkFontArguments.h"
#include "include/core/SkTypeface.h"
#include "include/private/base/SkTArray.h"
#include "modules/skparagraph/include/TypefaceFontProvider.h"
#include <mutex>

// Match Skia's RTTI setting only in this provider adapter. Skia containers
// avoid emitting private libc++ exception typeinfo in this translation unit.
namespace oneui::rendering {
namespace {
class EmbeddedStyleSet final : public SkFontStyleSet {
    struct Entry {
        SkFontStyle style;
        sk_sp<SkTypeface> base, instance;
        int weight = 0;
    };
    SkString alias_;
    std::mutex mutex_;
    skia_private::TArray<Entry> entries_;
public:
    explicit EmbeddedStyleSet(SkString alias) : alias_(std::move(alias)) {}
    void append(sk_sp<SkTypeface> face, int lazyWeight = 0) {
        const auto baseStyle = face->fontStyle();
        const auto style = lazyWeight ? SkFontStyle(lazyWeight, baseStyle.width(), baseStyle.slant()) : baseStyle;
        std::lock_guard<std::mutex> lock(mutex_);
        entries_.push_back({style, face, lazyWeight ? nullptr : face, lazyWeight});
    }
    int count() override {
        std::lock_guard<std::mutex> lock(mutex_);
        return static_cast<int>(entries_.size());
    }
    void getStyle(int index, SkFontStyle* style, SkString* name) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (index < 0 || static_cast<size_t>(index) >= entries_.size()) return;
        if (style) *style = entries_[index].style;
        if (name) *name = alias_;
    }
    sk_sp<SkTypeface> createTypeface(int index) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (index < 0 || static_cast<size_t>(index) >= entries_.size()) return nullptr;
        auto& entry = entries_[index];
        if (!entry.instance) {
            const SkFontArguments::VariationPosition::Coordinate coordinate{
                SkFontArguments::VariationPosition::Coordinate::wght, static_cast<float>(entry.weight)};
            SkFontArguments arguments;
            arguments.setVariationDesignPosition({&coordinate, 1});
            entry.instance = entry.base->makeClone(arguments);
            if (!entry.instance) entry.instance = entry.base;
        }
        return entry.instance;
    }
    sk_sp<SkTypeface> matchStyle(const SkFontStyle& style) override {
        return matchStyleCSS3(style);
    }
};

class EmbeddedProvider final : public skia::textlayout::TypefaceFontProvider {
    struct Family { SkString alias; sk_sp<EmbeddedStyleSet> styles; };
    skia_private::TArray<Family> families_;
public:
    void append(sk_sp<SkTypeface> face, const SkString& alias, int lazyWeight = 0) {
        for (const auto& family : families_) {
            if (family.alias == alias) {
                family.styles->append(std::move(face), lazyWeight);
                return;
            }
        }
        // The base provider retains family enumeration and lookup order.
        registerTypeface(face, alias);
        auto styles = sk_make_sp<EmbeddedStyleSet>(alias);
        styles->append(std::move(face), lazyWeight);
        families_.push_back({alias, std::move(styles)});
    }
    sk_sp<SkFontStyleSet> onMatchFamily(const char name[]) const override {
        if (!name) return nullptr;
        for (const auto& family : families_)
            if (family.alias.equals(name)) return family.styles;
        return nullptr;
    }
    sk_sp<SkFontStyleSet> onCreateStyleSet(int index) const override {
        if (index < 0 || index >= onCountFamilies()) return nullptr;
        SkString name;
        onGetFamilyName(index, &name);
        return onMatchFamily(name.c_str());
    }
};

sk_sp<EmbeddedProvider> embeddedProvider() {
    static auto provider = sk_make_sp<EmbeddedProvider>();
    return provider;
}
} // namespace

sk_sp<SkFontMgr> makeEmbeddedFontManager() { return embeddedProvider(); }
void appendEmbeddedFont(sk_sp<SkTypeface> face, const SkString& alias, int lazyWeight) {
    embeddedProvider()->append(std::move(face), alias, lazyWeight);
}
} // namespace oneui::rendering
