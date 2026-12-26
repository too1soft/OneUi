#pragma once

#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRRect.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkShader.h"
#include "include/core/SkTileMode.h"
#include "include/effects/SkGradientShader.h"
#include <algorithm>
#include <array>
#include <cstdint>

namespace oneui::win32::backdrop {

// A fixed, low-opacity tile softens contrast without sampling desktop pixels.
// Draw at device resolution behind the UI so glyphs remain sharp. A stable
// origin keeps grain aligned across dirty rects, captures and GPU handoffs.
inline SkPaint makeFrostPaint(bool dark) {
    constexpr int side = 128;
    const int alpha = dark ? 10 : 14;
    const int tint = dark ? 44 : 214;
    SkPaint paint;
    paint.setColor(SkColorSetARGB(alpha, tint, tint, tint));
    SkBitmap tile;
    if (!tile.tryAllocN32Pixels(side, side)) return paint;
    std::uint32_t seed = 0xB8739F12u;
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            const int grey = std::clamp(tint + static_cast<int>(seed >> 26) - 32, 0, 255);
            *tile.getAddr32(x, y) = SkPreMultiplyARGB(alpha, grey, grey, grey);
        }
    }
    tile.setImmutable();
    auto shader = tile.makeShader(SkTileMode::kRepeat, SkTileMode::kRepeat, SkSamplingOptions{});
    if (shader) {
        paint.setColor(SK_ColorWHITE);
        paint.setShader(std::move(shader));
    }
    return paint;
}

inline void paintFrost(SkCanvas& canvas, bool dark) {
    static const SkPaint darkPaint = makeFrostPaint(true);
    static const SkPaint lightPaint = makeFrostPaint(false);
    canvas.drawPaint(dark ? darkPaint : lightPaint);
}

// Optical Liquid Glass sheen & top-bevel caustic wash painted behind the UI
// over the live blurred desktop. Adds curved-glass depth without washing out
// foreground text contrast.
inline void paintLiquidGlassSheen(SkCanvas& canvas, float width, float height, bool dark) {
    if (width <= 0.0f || height <= 0.0f) return;
    // 1) Diagonal optical glass sheen (luminous top-left -> crystal clear center -> subtle deep edge)
    const SkPoint diagPts[2] = {SkPoint::Make(0.0f, 0.0f), SkPoint::Make(width, height)};
    const std::array<SkColor4f, 3> diagColors = dark
        ? std::array<SkColor4f, 3>{
            SkColor4f::FromColor(SkColorSetARGB(11, 210, 228, 250)),
            SkColor4f::FromColor(SkColorSetARGB(0, 190, 215, 245)),
            SkColor4f::FromColor(SkColorSetARGB(38, 8, 10, 16))}
        : std::array<SkColor4f, 3>{
            SkColor4f::FromColor(SkColorSetARGB(36, 255, 255, 255)),
            SkColor4f::FromColor(SkColorSetARGB(12, 244, 250, 255)),
            SkColor4f::FromColor(SkColorSetARGB(16, 175, 194, 222))};
    const SkScalar diagPos[3] = {0.0f, 0.42f, 1.0f};
    SkPaint sheenPaint;
    sheenPaint.setShader(SkGradientShader::MakeLinear(
        diagPts, diagColors.data(), nullptr, diagPos, 3, SkTileMode::kClamp, {}, nullptr));
    canvas.drawRect(SkRect::MakeWH(width, height), sheenPaint);

    // 2) Soft top-edge refractive caustic band (simulating light entering the top glass bevel)
    const float causticH = std::min(height * 0.14f, dark ? 68.0f : 96.0f);
    const SkPoint topPts[2] = {SkPoint::Make(0.0f, 0.0f), SkPoint::Make(0.0f, causticH)};
    const std::array<SkColor4f, 2> topColors = dark
        ? std::array<SkColor4f, 2>{
            SkColor4f::FromColor(SkColorSetARGB(11, 225, 238, 255)),
            SkColor4f::FromColor(SkColorSetARGB(0, 225, 238, 255))}
        : std::array<SkColor4f, 2>{
            SkColor4f::FromColor(SkColorSetARGB(28, 255, 255, 255)),
            SkColor4f::FromColor(SkColorSetARGB(0, 255, 255, 255))};
    SkPaint causticPaint;
    causticPaint.setShader(SkGradientShader::MakeLinear(
        topPts, topColors.data(), nullptr, nullptr, 2, SkTileMode::kClamp, {}, nullptr));
    canvas.drawRect(SkRect::MakeWH(width, causticH), causticPaint);
}

} // namespace oneui::win32::backdrop
