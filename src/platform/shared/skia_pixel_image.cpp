#include "skia_pixel_image.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkData.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkSamplingOptions.h"

#include <algorithm>
#include <cmath>

namespace oneui::rendering {
namespace {

const int skiaBackendKey = 0;
constexpr std::int64_t kRealtimeLinearPixelThreshold = 512LL * 512LL;

struct SkiaPixelResource final : PixelImageResource {
    explicit SkiaPixelResource(sk_sp<SkImage> value) : image(std::move(value)) {}
    sk_sp<SkImage> image;
};

SkImageInfo imageInfo(int width, int height, CanvasPixelFormat format) {
    return SkImageInfo::Make(width, height,
        format == CanvasPixelFormat::Rgba8888 ? kRGBA_8888_SkColorType : kBGRA_8888_SkColorType,
        kPremul_SkAlphaType);
}

SkSamplingOptions samplingFor(int width, int height, bool isLiveRaw) {
    // High-resolution remote desktop / video frames (VNC, RDP) draw at 30-60 FPS;
    // 16-tap Mitchell bicubic resampling stalls both CPU raster and GPU upload on
    // Retina desktops, whereas bilinear filtering is 4-8x faster with crisp output.
    if (isLiveRaw || static_cast<std::int64_t>(width) * static_cast<std::int64_t>(height) >= kRealtimeLinearPixelThreshold) {
        return SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kNone);
    }
    return SkSamplingOptions(SkCubicResampler::Mitchell());
}

void paintImage(SkCanvas& canvas, Rect rect, const sk_sp<SkImage>& image, bool isLiveRaw) {
    if (!image || rect.width <= 0.0f || rect.height <= 0.0f) return;
    SkPaint paint;
    paint.setAntiAlias(true);
    canvas.drawImageRect(
        image,
        SkRect::MakeXYWH(rect.x, rect.y, rect.width, rect.height),
        samplingFor(image->width(), image->height(), isLiveRaw),
        &paint);
}

} // namespace

sk_sp<SkImage> skiaPixelImage(const std::shared_ptr<const PixelImage>& image) {
    if (!image) return {};
    auto resource = image->rendererResource(&skiaBackendKey, [&]() -> std::shared_ptr<PixelImageResource> {
        // Retain only the original pixels, not PixelImage (which owns this cache).
        auto owner = std::make_unique<std::shared_ptr<const void>>(image->pixelOwner());
        auto data = SkData::MakeWithProc(image->pixels(), image->pixelBytes(),
            [](const void*, void* context) {
                delete static_cast<std::shared_ptr<const void>*>(context);
            }, owner.get());
        if (!data) return {};
        owner.release();
        auto raster = SkImages::RasterFromData(
            imageInfo(image->width(), image->height(), image->format()),
            std::move(data), static_cast<std::size_t>(image->stride()));
        if (!raster) return {};
        return std::make_shared<SkiaPixelResource>(std::move(raster));
    });
    return resource ? static_cast<SkiaPixelResource&>(*resource).image : nullptr;
}

void drawSkiaPixelImage(SkCanvas& canvas, Rect rect,
                        const std::shared_ptr<const PixelImage>& image) {
    paintImage(canvas, rect, skiaPixelImage(image), false);
}

void drawSkiaPixels(SkCanvas& canvas, Rect rect, const std::uint8_t* pixels,
                    int width, int height, int stride, CanvasPixelFormat format) {
    if (!pixels || width <= 0 || height <= 0 || stride <= 0 ||
        rect.width <= 0.0f || rect.height <= 0.0f) return;

    const SkRect dstRect = SkRect::MakeXYWH(rect.x, rect.y, rect.width, rect.height);
    SkRect clipBounds;
    if (canvas.getLocalClipBounds(&clipBounds)) {
        if (!clipBounds.intersect(dstRect)) return;
        const float invW = static_cast<float>(width) / rect.width;
        const float invH = static_cast<float>(height) / rect.height;
        const int sx0 = std::clamp(static_cast<int>(std::floor((clipBounds.fLeft - rect.x) * invW)) - 1, 0, width - 1);
        const int sy0 = std::clamp(static_cast<int>(std::floor((clipBounds.fTop - rect.y) * invH)) - 1, 0, height - 1);
        const int sx1 = std::clamp(static_cast<int>(std::ceil((clipBounds.fRight - rect.x) * invW)) + 1, sx0 + 1, width);
        const int sy1 = std::clamp(static_cast<int>(std::ceil((clipBounds.fBottom - rect.y) * invH)) + 1, sy0 + 1, height);
        const int subW = sx1 - sx0;
        const int subH = sy1 - sy0;
        const std::int64_t subArea = static_cast<std::int64_t>(subW) * static_cast<std::int64_t>(subH);
        const std::int64_t fullArea = static_cast<std::int64_t>(width) * static_cast<std::int64_t>(height);
        if (subW > 0 && subH > 0 && subArea * 4 < fullArea * 3) {
            const std::uint8_t* subPixels = pixels
                + static_cast<std::size_t>(sy0) * static_cast<std::size_t>(stride)
                + static_cast<std::size_t>(sx0) * 4U;
            const SkPixmap subPixmap(imageInfo(subW, subH, format), subPixels, static_cast<std::size_t>(stride));
            const Rect subDst{
                rect.x + (static_cast<float>(sx0) / static_cast<float>(width)) * rect.width,
                rect.y + (static_cast<float>(sy0) / static_cast<float>(height)) * rect.height,
                (static_cast<float>(subW) / static_cast<float>(width)) * rect.width,
                (static_cast<float>(subH) / static_cast<float>(height)) * rect.height
            };
            paintImage(canvas, subDst, SkImages::RasterFromPixmapCopy(subPixmap), true);
            return;
        }
    }

    const SkPixmap pixmap(imageInfo(width, height, format), pixels, static_cast<std::size_t>(stride));
    paintImage(canvas, rect, SkImages::RasterFromPixmapCopy(pixmap), true);
}

} // namespace oneui::rendering
