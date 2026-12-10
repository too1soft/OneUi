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
    constexpr int alpha = 42;
    const int tint = dark ? 105 : 214;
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
            const int grey = tint + static_cast<int>(seed >> 26) - 32;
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
            SkColor4f::FromColor(SkColorSetARGB(34, 218, 236, 255)),
            SkColor4f::FromColor(SkColorSetARGB(10, 190, 215, 245)),
            SkColor4f::FromColor(SkColorSetARGB(22, 10, 14, 24))}
        : std::array<SkColor4f, 3>{
            SkColor4f::FromColor(SkColorSetARGB(84, 255, 255, 255)),
            SkColor4f::FromColor(SkColorSetARGB(28, 244, 250, 255)),
            SkColor4f::FromColor(SkColorSetARGB(22, 185, 205, 232))};
    const SkScalar diagPos[3] = {0.0f, 0.42f, 1.0f};
    SkPaint sheenPaint;
    sheenPaint.setShader(SkGradientShader::MakeLinear(
        diagPts, diagColors.data(), nullptr, diagPos, 3, SkTileMode::kClamp, {}, nullptr));
    canvas.drawRect(SkRect::MakeWH(width, height), sheenPaint);

    // 2) Soft top-edge refractive caustic band (simulating light entering the top glass bevel)
    const float causticH = std::min(height * 0.22f, 140.0f);
    const SkPoint topPts[2] = {SkPoint::Make(0.0f, 0.0f), SkPoint::Make(0.0f, causticH)};
    const std::array<SkColor4f, 2> topColors = dark
        ? std::array<SkColor4f, 2>{
            SkColor4f::FromColor(SkColorSetARGB(28, 235, 245, 255)),
            SkColor4f::FromColor(SkColorSetARGB(0, 235, 245, 255))}
        : std::array<SkColor4f, 2>{
            SkColor4f::FromColor(SkColorSetARGB(72, 255, 255, 255)),
            SkColor4f::FromColor(SkColorSetARGB(0, 255, 255, 255))};
    SkPaint causticPaint;
    causticPaint.setShader(SkGradientShader::MakeLinear(
        topPts, topColors.data(), nullptr, nullptr, 2, SkTileMode::kClamp, {}, nullptr));
    canvas.drawRect(SkRect::MakeWH(width, causticH), causticPaint);
}

// Crisp specular refractive rim drawn around the window perimeter after UI
// composition, giving the window a true physical Liquid Glass edge highlight.
// `cornerRadiusPx` must match the window's actual physical corner radius (0 when
// square, borderless-maximized, or fullscreen).
inline void paintLiquidGlassRim(SkCanvas& canvas, float width, float height, float scale, bool dark, float cornerRadiusPx) {
    if (width <= 4.0f || height <= 4.0f) return;
    const float strokeW = std::max(1.0f, 1.0f * scale);
    const float half = strokeW * 0.5f;
    const float radius = std::max(0.0f, cornerRadiusPx - half);
    const SkRect bounds = SkRect::MakeLTRB(half, half, width - half, height - half);
    const SkPoint pts[2] = {SkPoint::Make(0.0f, 0.0f), SkPoint::Make(width, height)};
    const std::array<SkColor4f, 4> colors = dark
        ? std::array<SkColor4f, 4>{
            SkColor4f::FromColor(SkColorSetARGB(92, 255, 255, 255)),
            SkColor4f::FromColor(SkColorSetARGB(34, 220, 238, 255)),
            SkColor4f::FromColor(SkColorSetARGB(20, 180, 210, 245)),
            SkColor4f::FromColor(SkColorSetARGB(50, 245, 250, 255))}
        : std::array<SkColor4f, 4>{
            SkColor4f::FromColor(SkColorSetARGB(185, 255, 255, 255)),
            SkColor4f::FromColor(SkColorSetARGB(115, 255, 255, 255)),
            SkColor4f::FromColor(SkColorSetARGB(68, 220, 232, 248)),
            SkColor4f::FromColor(SkColorSetARGB(135, 255, 255, 255))};
    const SkScalar pos[4] = {0.0f, 0.35f, 0.72f, 1.0f};
    SkPaint rim;
    rim.setAntiAlias(true);
    rim.setStyle(SkPaint::kStroke_Style);
    rim.setStrokeWidth(strokeW);
    rim.setShader(SkGradientShader::MakeLinear(
        pts, colors.data(), nullptr, pos, 4, SkTileMode::kClamp, {}, nullptr));
    if (radius > 0.5f) {
        canvas.drawRRect(SkRRect::MakeRectXY(bounds, radius, radius), rim);
    } else {
        canvas.drawRect(bounds, rim);
    }
}

} // namespace oneui::win32::backdrop
