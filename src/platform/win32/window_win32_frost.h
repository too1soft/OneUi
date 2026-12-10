#pragma once

#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkShader.h"
#include "include/core/SkTileMode.h"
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

} // namespace oneui::win32::backdrop
