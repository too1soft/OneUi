#include "skia_pixel_image.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkData.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkSamplingOptions.h"
#if defined(__ANDROID__) && defined(__ANDROID_API__) && __ANDROID_API__ >= 26
#include "include/core/SkColorSpace.h"
#include "include/gpu/GpuTypes.h"
#include "include/gpu/ganesh/GrExternalTextureGenerator.h"
#include "include/private/gpu/ganesh/GrTextureGenerator.h"
#include "include/private/gpu/ganesh/GrTypesPriv.h"
#include "src/gpu/ganesh/GrAHardwareBufferImageGenerator.h"
#include "src/gpu/ganesh/GrSurfaceProxyView.h"
#include <android/hardware_buffer.h>
#endif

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

#if defined(__ANDROID__) && defined(__ANDROID_API__) && __ANDROID_API__ >= 26
// The application owner (for example an android.media.Image lease) must live as
// long as any SkImage/SkPicture that can still sample the buffer. Holding only an
// AHardwareBuffer reference keeps the memory alive but lets the producer queue
// reuse and overwrite the same buffer while the raster thread is reading it.
class OwnedHardwareBufferGenerator final : public GrTextureGenerator {
public:
    OwnedHardwareBufferGenerator(std::unique_ptr<GrTextureGenerator> inner,
                                 std::shared_ptr<const void> owner)
        : GrTextureGenerator(inner->getInfo()), owner_(std::move(owner)), inner_(std::move(inner)) {}

    GrSurfaceProxyView onGenerateTexture(GrRecordingContext* context, const SkImageInfo& info,
                                         skgpu::Mipmapped mipmapped,
                                         GrImageTexGenPolicy policy) override {
        return inner_->generateTexture(context, info, mipmapped, policy);
    }
    GrSurfaceOrigin origin() const override { return inner_->origin(); }

protected:
    bool onIsValid(SkRecorder* recorder) const override { return inner_->isValid(recorder); }

private:
    // Declared first so it is destroyed last, after inner_ drops its buffer reference.
    std::shared_ptr<const void> owner_;
    std::unique_ptr<GrTextureGenerator> inner_;
};
#endif

SkImageInfo imageInfo(int width, int height, CanvasPixelFormat format) {
    return SkImageInfo::Make(width, height,
        format == CanvasPixelFormat::Rgba8888 ? kRGBA_8888_SkColorType : kBGRA_8888_SkColorType,
        kPremul_SkAlphaType);
}

SkSamplingOptions samplingFor(int srcWidth, int srcHeight, float dstWidth, float dstHeight, bool isLiveRaw) {
    // High-resolution remote desktop / video frames (VNC, RDP) draw at 30-60 FPS;
    // 16-tap Mitchell bicubic resampling stalls both CPU raster and GPU upload on
    // Retina desktops. When downscaling onto a smaller viewport (e.g. 1080p/2K
    // desktop on a phone screen), enable linear mipmaps (trilinear filtering) so
    // thin text strokes and window borders stay crisp without jagged aliasing.
    const bool downscaling = (dstWidth > 0.0f && dstWidth < static_cast<float>(srcWidth) * 0.95f) ||
                             (dstHeight > 0.0f && dstHeight < static_cast<float>(srcHeight) * 0.95f);
    if (isLiveRaw || static_cast<std::int64_t>(srcWidth) * static_cast<std::int64_t>(srcHeight) >= kRealtimeLinearPixelThreshold) {
        return SkSamplingOptions(SkFilterMode::kLinear,
                                 downscaling ? SkMipmapMode::kLinear : SkMipmapMode::kNone);
    }
    return downscaling
        ? SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear)
        : SkSamplingOptions(SkCubicResampler::Mitchell());
}

void paintImage(SkCanvas& canvas, Rect rect, const sk_sp<SkImage>& image, bool isLiveRaw,
                int logicalWidth = 0, int logicalHeight = 0) {
    if (!image || rect.width <= 0.0f || rect.height <= 0.0f) return;
    SkPaint paint;
    paint.setAntiAlias(true);
    const SkRect dstRect = SkRect::MakeXYWH(rect.x, rect.y, rect.width, rect.height);
    // Compute physical pixel destination size using the canvas total matrix scale
    // so HiDPI / Retina mobile screens detect downscaling accurately.
    const SkMatrix& mat = canvas.getTotalMatrix();
    const float sx = std::hypot(mat.getScaleX(), mat.getSkewY());
    const float sy = std::hypot(mat.getSkewX(), mat.getScaleY());
    const float physDstW = rect.width * (sx > 0.0f ? sx : 1.0f);
    const float physDstH = rect.height * (sy > 0.0f ? sy : 1.0f);
    const int srcW = (logicalWidth > 0 && logicalWidth < image->width()) ? logicalWidth : image->width();
    const int srcH = (logicalHeight > 0 && logicalHeight < image->height()) ? logicalHeight : image->height();
    const auto sampling = samplingFor(srcW, srcH, physDstW, physDstH, isLiveRaw);
    if (logicalWidth > 0 && logicalHeight > 0 &&
        (logicalWidth < image->width() || logicalHeight < image->height())) {
        // Hardware decoder buffers are often 16px-aligned (e.g. 1920x1088 for 1080p);
        // crop to the logical frame extent so padding rows/columns never bleed in.
        const SkRect srcRect = SkRect::MakeXYWH(
            0.0f, 0.0f, static_cast<float>(logicalWidth), static_cast<float>(logicalHeight));
        canvas.drawImageRect(image, srcRect, dstRect, sampling, &paint,
                             SkCanvas::kStrict_SrcRectConstraint);
        return;
    }
    canvas.drawImageRect(image, dstRect, sampling, &paint);
}

} // namespace

sk_sp<SkImage> skiaPixelImage(const std::shared_ptr<const PixelImage>& image) {
    if (!image) return {};
    auto resource = image->rendererResource(&skiaBackendKey, [&]() -> std::shared_ptr<PixelImageResource> {
#if defined(__ANDROID__) && defined(__ANDROID_API__) && __ANDROID_API__ >= 26
        if (auto* ahb = static_cast<AHardwareBuffer*>(image->nativeHardwareBuffer())) {
            auto inner = GrAHardwareBufferImageGenerator::Make(
                ahb, kOpaque_SkAlphaType, nullptr, kTopLeft_GrSurfaceOrigin);
            if (!inner) return {};
            auto hw = SkImages::DeferredFromTextureGenerator(
                std::make_unique<OwnedHardwareBufferGenerator>(std::move(inner), image->pixelOwner()));
            if (!hw) return {};
            return std::make_shared<SkiaPixelResource>(std::move(hw));
        }
#endif
        if (!image->pixels()) return {};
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
    if (!image) return;
    const bool isHw = image->nativeHardwareBuffer() != nullptr;
    paintImage(canvas, rect, skiaPixelImage(image), isHw,
               isHw ? image->width() : 0, isHw ? image->height() : 0);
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
