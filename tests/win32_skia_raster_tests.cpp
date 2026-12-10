#include "include/core/SkMilestone.h"

#if defined(_M_X64) && SK_MILESTONE == 150
#include "platform/win32/skia_raster_sse2.h"
#include "platform/win32/window_win32_frost.h"
#include "src/core/SkBlitMask.h"
#include "src/core/SkBlitRow.h"

#include <iostream>
#include <random>
#include <vector>

// Reproduce the 57% slider setting on the dark theme. The rear material
// must soften contrast while leaving plenty of room for the desktop below.
static bool testFrostBacking() {
    SkBitmap bitmap;
    bitmap.allocN32Pixels(256, 32);
    SkCanvas canvas(bitmap);
    for (bool dark : {true, false}) {
        const auto draw = [&] {
            canvas.clear(SK_ColorTRANSPARENT);
            oneui::win32::backdrop::paintFrost(canvas, dark);
            canvas.drawColor(SkColorSetARGB(138, 32, 32, 34));
        };
        draw();
        std::vector<SkPMColor> original;
        bool grain = false;
        for (int x = 0; x < 256; ++x) {
            const auto alpha = SkColorGetA(bitmap.getColor(x, 10));
            if (alpha <= 138 || alpha > 165) return false;
            original.push_back(*bitmap.getAddr32(x, 10));
            if (original.back() != original.front()) grain = true;
            if (original.back() != original[x % 128]) return false;
        }
        if (!grain) return false;
        canvas.save();
        canvas.clipRect(SkRect::MakeXYWH(53, 7, 172, 12));
        draw();
        canvas.restore();
        for (int x = 0; x < 256; ++x) {
            if (*bitmap.getAddr32(x, 10) != original[x]) return false;
        }
    }
    return true;
}

int main() {
    if (!testFrostBacking()) {
        std::cerr << "Frosted backing lost alpha or changed across a partial repaint\n";
        return 4;
    }
    const auto referenceRow = SkOpts::blit_row_color32;
    const auto referenceMask = SkOpts::blit_mask_d32_a8;
    oneui::win32::installSkiaRasterSse2();
    oneui::win32::installSkiaRasterSse2();
    if (SkOpts::blit_row_color32 == referenceRow || SkOpts::blit_mask_d32_a8 == referenceMask) {
        std::cerr << "SSE2 raster functions were not installed\n";
        return 1;
    }

    constexpr int dstOffset = 1;
    constexpr int maskOffset = 3;
    std::mt19937 random(0x20261122);
    for (int width = 1; width <= 33; ++width) {
        const int height = width % 11 + 3;
        const int dstStride = width + 3;
        const int maskStride = width + 7;
        std::vector<SkPMColor> initial(dstOffset + height * dstStride);
        std::vector<SkAlpha> coverage(maskOffset + height * maskStride);
        for (auto& pixel : initial) pixel = SkPreMultiplyColor(static_cast<SkColor>(random()));
        for (auto& alpha : coverage) alpha = static_cast<SkAlpha>(random());
        coverage[maskOffset] = 0;
        coverage[maskOffset + maskStride] = 255;
        for (int alpha = 0; alpha <= 255; ++alpha) {
            const auto ink = SkColorSetA(static_cast<SkColor>(random()), alpha);
            auto expected = initial;
            auto actual = initial;
            if (alpha > 0 && alpha < 255) {
                const auto premul = SkPreMultiplyColor(ink);
                referenceRow(expected.data() + dstOffset, width, premul);
                SkOpts::blit_row_color32(actual.data() + dstOffset, width, premul);
                if (expected != actual) {
                    std::cerr << "Color row mismatch for width " << width << " at alpha " << alpha << '\n';
                    return 2;
                }
            }
            for (int stride : {0, maskStride}) {
                expected = initial;
                actual = initial;
                referenceMask(expected.data() + dstOffset, dstStride * sizeof(SkPMColor), coverage.data() + maskOffset, stride,
                    ink, width, height);
                SkOpts::blit_mask_d32_a8(actual.data() + dstOffset, dstStride * sizeof(SkPMColor), coverage.data() + maskOffset, stride,
                    ink, width, height);
                if (expected != actual) {
                    std::cerr << "Alpha mask mismatch for width " << width << " at alpha " << alpha
                              << " with mask stride " << stride << '\n';
                    return 3;
                }
            }
        }
    }
    return 0;
}
#else
int main() { return 77; }
#endif
