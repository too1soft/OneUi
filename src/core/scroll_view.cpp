#include "oneui/layout/scroll_view.h"
#include "internal/virtual_row_paint.h"

#include "oneui/style.h"
#include "oneui/layout/stack.h"
#include "oneui/layout/virtual_template_list.h"
#include "internal/scroll_trace.h"
#include "internal/ui_clock.h"
#include "internal/wheel_motion.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace oneui {
ScrollView::ScrollView() {
    setPreferredSize(Size{0.0f, 160.0f});
}

void ScrollView::setContent(std::shared_ptr<Widget> content) {
    clearChildren();
    content_ = std::move(content);
    if (content_) {
        if (auto* rows = dynamic_cast<VirtualTemplateList*>(content_.get());
            rows && !rows->tableViewport_ && !rows->tableRowHeightField().empty()) {
            rows->useTableViewport();
        }
        add(content_);
    }
    horizontalScrollOffset_ = clampHorizontalOffset(horizontalScrollOffset_);
    scrollOffset_ = clampOffset(scrollOffset_);
    resetScrollMotion(scrollOffset_);
    invalidate();
}

void ScrollView::setContentWidth(float width) {
    const float next = std::max(0.0f, width);
    if (std::fabs(next - contentWidth_) <= 0.001f) {
        return;
    }
    contentWidth_ = next;
    horizontalScrollOffset_ = clampHorizontalOffset(horizontalScrollOffset_);
    invalidate();
}

void ScrollView::setContentHeight(float height) {
    const float next = std::max(0.0f, height);
    // Declarative bindings re-apply an unchanged height on unrelated refreshes;
    // that must not cancel a wheel scroll that is still animating.
    if (std::fabs(next - contentHeight_) <= 0.001f) {
        return;
    }
    contentHeight_ = next;
    const float clamped = clampOffset(scrollOffset_);
    if (std::fabs(clamped - scrollOffset_) > 0.001f || !scrollMotion_.running()) {
        scrollOffset_ = clamped;
        resetScrollMotion(scrollOffset_);
    }
    invalidate();
}

void ScrollView::setWheelStep(float step) {
    wheelStep_ = std::max(1.0f, step);
}

void ScrollView::setChromeVisible(bool visible) {
    if (chromeVisible_ == visible) {
        return;
    }
    chromeVisible_ = visible;
    invalidate();
}

void ScrollView::setScrollbarMode(ScrollbarMode mode) {
    if (scrollbarMode_ == mode) {
        return;
    }
    scrollbarMode_ = mode;
    if (mode == ScrollbarMode::OverlayAutoHide) {
        scrollbarAlpha_ = 0.0f;
        scrollbarFadeActive_ = false;
    } else if (mode == ScrollbarMode::Always) {
        scrollbarAlpha_ = 1.0f;
        scrollbarFadeActive_ = false;
    } else {
        scrollbarAlpha_ = 0.0f;
        scrollbarFadeActive_ = false;
    }
    layoutChildren();
    invalidate();
}

ScrollbarMode ScrollView::scrollbarMode() const {
    return scrollbarMode_;
}

void ScrollView::setScrollbarStyle(Color color, float thickness) {
    scrollbarColor_ = color;
    scrollbarThickness_ = std::max(1.0f, thickness);
    invalidate();
}
void ScrollView::setScrollbarInset(float inset) {
    scrollbarInset_ = std::max(0.0f, inset);
    invalidate();
}

void ScrollView::setTouchScrollActive(bool active) {
    if (touchScrollActive_ == active) {
        return;
    }
    touchScrollActive_ = active;
    if (scrollbarMode_ == ScrollbarMode::OverlayAutoHide && hasVerticalOverflow()) {
        if (active) {
            notifyScrollbarActivity();
        } else {
            scrollbarFadeStartMs_ = internal::uiTimeMs() + 480.0;
            scrollbarFadeActive_ = true;
            requestAnimationFrame();
        }
    }
}

void ScrollView::startFling(float velocityPxPerSec) {
    if (!hasVerticalOverflow() || !std::isfinite(velocityPxPerSec) || std::fabs(velocityPxPerSec) < 28.0f) {
        stopFling();
        return;
    }
    resetScrollMotion(scrollOffset_);
    flingVelocity_ = std::clamp(velocityPxPerSec, -4800.0f, 4800.0f);
    flingLastMs_ = internal::uiTimeMs();
    flingRunning_ = true;
    notifyScrollbarActivity();
    requestAnimationFrame();
}

void ScrollView::stopFling() {
    if (!flingRunning_) {
        return;
    }
    flingRunning_ = false;
    flingVelocity_ = 0.0f;
    if (scrollbarMode_ == ScrollbarMode::OverlayAutoHide && !touchScrollActive_ && scrollbarAlpha_ > 0.001f) {
        scrollbarFadeStartMs_ = internal::uiTimeMs() + 480.0;
        scrollbarFadeActive_ = true;
        requestAnimationFrame();
    }
}

bool ScrollView::isFlinging() const {
    return flingRunning_;
}

void ScrollView::notifyScrollbarActivity() {
    if (scrollbarMode_ != ScrollbarMode::OverlayAutoHide) {
        return;
    }
    if (!hasVerticalOverflow() && !hasHorizontalOverflow()) {
        return;
    }
    const bool wasHidden = scrollbarAlpha_ < 0.99f;
    scrollbarAlpha_ = 1.0f;
    scrollbarFadeStartMs_ = internal::uiTimeMs() + 480.0;
    scrollbarFadeActive_ = true;
    if (wasHidden) {
        invalidate();
    }
    requestAnimationFrame();
}

void ScrollView::setStyleBox(StyleBox style) {
    styleBox_ = std::move(style);
    invalidate();
}

void ScrollView::clearStyleBox() {
    if (!styleBox_) {
        return;
    }
    styleBox_.reset();
    invalidate();
}

void ScrollView::setHorizontalScrollOffset(float offset) {
    const float next = clampHorizontalOffset(offset);
    if (std::fabs(next - horizontalScrollOffset_) <= 0.001f) {
        return;
    }
    horizontalScrollOffset_ = next;
    layoutChildren();
    invalidate();
}

void ScrollView::setScrollOffset(float offset) {
    const float next = clampOffset(offset);
    resetScrollMotion(next);
    if (flingRunning_) {
        flingRunning_ = false;
        flingVelocity_ = 0.0f;
    }
    if (std::fabs(next - scrollOffset_) <= 0.001f) {
        return;
    }
    scrollOffset_ = next;
    notifyScrollbarActivity();
    layoutChildren();
    invalidate();
}

float ScrollView::horizontalScrollOffset() const {
    return horizontalScrollOffset_;
}

float ScrollView::scrollOffset() const {
    return scrollOffset_;
}

float ScrollView::maxHorizontalScrollOffset() const {
    return std::max(0.0f, resolvedContentWidth() - viewportRect().width);
}

float ScrollView::maxScrollOffset() const {
    return std::max(0.0f, resolvedContentHeight() - viewportRect().height);
}

void ScrollView::paint(Canvas& canvas) {
    layoutChildren();

    const Rect viewport = viewportRect();
    if (styleBox_) {
        paintStyleBox(canvas, viewport, *styleBox_);
    } else if (chromeVisible_) {
        const auto& t = theme();
        canvas.fillRect(viewport, t.surface, t.radiusMd);
        canvas.strokeRect(viewport, t.border, t.radiusMd, 1.0f);
    }

    canvas.save();
    canvas.clipRect(viewport);
    if (content_ && content_->visible()) {
        using Paint = internal::VirtualRowPaint;
        if (Paint::fullClientPaint) {
            const Paint::Scope<const Widget*> clipped(Paint::clippedContents, content_.get());
            content_->paint(canvas);
        } else {
            content_->paint(canvas);
        }
    }
    canvas.restore();

    const bool showBars = scrollbarMode_ == ScrollbarMode::Always ||
                          (scrollbarMode_ == ScrollbarMode::OverlayAutoHide && scrollbarAlpha_ > 0.005f);
    if (showBars) {
        Color barColor = scrollbarColor_;
        if (scrollbarMode_ == ScrollbarMode::OverlayAutoHide) {
            barColor.a = static_cast<unsigned char>(std::clamp(
                std::round(static_cast<float>(scrollbarColor_.a) * scrollbarAlpha_), 0.0f, 255.0f));
        }
        if (barColor.a > 0) {
            if (hasVerticalOverflow()) {
                const Rect thumb = verticalThumbRect();
                canvas.fillRect(thumb, barColor, thumb.width / 2.0f);
            }
            if (hasHorizontalOverflow()) {
                const Rect thumb = horizontalThumbRect();
                canvas.fillRect(thumb, barColor, thumb.height / 2.0f);
            }
        }
    }
}


bool ScrollView::tickAnimations(double nowMs) {
    const bool childrenRunning = View::tickAnimations(nowMs);
    const double frameIntervalMs = scrollTraceLastTickMs_ > 0.0
        ? nowMs - scrollTraceLastTickMs_
        : 0.0;
    scrollTraceLastTickMs_ = nowMs;
    const float previousOffset = scrollOffset_;
    const double tickStartMs = internal::scrollTraceNowMs();
    const bool ticked = advanceScrollMotion(nowMs);
    const bool flung = advanceFling(nowMs);
    const bool fading = advanceScrollbarFade(nowMs);
    if (internal::scrollTraceEnabled() && ticked) {
        internal::writeScrollTrace(internal::ScrollTraceEvent{
            "scroll_view", "animation_tick", reinterpret_cast<std::uintptr_t>(this),
            0.0, scrollOffset_, scrollMotion_.target(), scrollMotion_.velocity(),
            frameIntervalMs,
            maxScrollOffset(), internal::scrollTraceNowMs() - tickStartMs,
            scrollOffset_ - previousOffset,
            content_ ? content_->frame().y : 0.0});
    }
    if (scrollMotion_.running() || flingRunning_ || scrollbarFadeActive_) {
        requestAnimationFrame();
    }
    return childrenRunning || ticked || flung || fading;
}


void ScrollView::layoutChildren() {
    if (!content_) {
        return;
    }

    // 视口或内容尺寸变化后，既有偏移可能越界（例如初次布局前预设了“滚动到底”，
    // 或窗口变大后底部露白），布局时统一回夹到合法区间。
    const float clampedOffset = clampOffset(scrollOffset_);
    if (std::fabs(clampedOffset - scrollOffset_) > 0.001f) {
        scrollOffset_ = clampedOffset;
        resetScrollMotion(clampedOffset);
        if (flingRunning_) {
            flingRunning_ = false;
            flingVelocity_ = 0.0f;
        }
    }
    horizontalScrollOffset_ = clampHorizontalOffset(horizontalScrollOffset_);

    const Rect viewport = viewportRect();
    const bool reserveGutter = scrollbarMode_ == ScrollbarMode::Always && hasVerticalOverflow();
    const float scrollbarReserve = reserveGutter ? scrollbarThickness_ + scrollbarInset_ * 2.0f : 0.0f;
    const float fallbackWidth = std::max(0.0f, viewport.width - scrollbarReserve);
    const bool hasContentWidth = contentWidth_ > 0.0f || (content_ && content_->preferredSize().width > 0.0f);
    const float contentWidth = hasContentWidth ? std::max(fallbackWidth, resolvedContentWidth()) : fallbackWidth;
    const Rect bounds{viewport.x - horizontalScrollOffset_, viewport.y - scrollOffset_,
                      contentWidth, resolvedContentHeight()};
    if (auto* rows = dynamic_cast<VirtualTemplateList*>(content_.get()); rows && rows->tableViewport_) {
        rows->layoutInTable(bounds, viewport);
    } else {
        const Rect current = content_->frame();
        if (std::fabs(current.x - bounds.x) > 0.001f || std::fabs(current.y - bounds.y) > 0.001f ||
            std::fabs(current.width - bounds.width) > 0.001f || std::fabs(current.height - bounds.height) > 0.001f) {
            content_->setFrame(bounds);
        }
    }
}

void ScrollView::resetInteractionState() {
    View::resetInteractionState();
    draggingHorizontalThumb_ = false;
    draggingVerticalThumb_ = false;
}

Rect ScrollView::verticalScrollbarHitRect() const {
    if (scrollbarMode_ != ScrollbarMode::Always || !hasVerticalOverflow()) {
        return Rect{};
    }
    // The content already leaves this gutter free (see layoutChildren), so
    // the wider target never steals presses from the content.
    const Rect viewport = viewportRect();
    const float width = std::max(10.0f, scrollbarThickness_ + scrollbarInset_ * 2.0f);
    return Rect{viewport.x + viewport.width - width, viewport.y, width, viewport.height};
}

Rect ScrollView::horizontalThumbRect() const {
    if (!hasHorizontalOverflow()) {
        return Rect{};
    }

    const float thumbHeight = scrollbarThickness_;
    const float thumbInset = scrollbarInset_;
    constexpr float minThumbWidth = 24.0f;
    const Rect viewport = viewportRect();
    const float contentWidth = resolvedContentWidth();
    const float thumbWidth = std::max(minThumbWidth, viewport.width * viewport.width / contentWidth);
    const float travel = std::max(0.0f, viewport.width - thumbWidth - thumbInset * 2.0f);
    const float x = viewport.x + thumbInset + (maxHorizontalScrollOffset() <= 0.0f ? 0.0f : horizontalScrollOffset_ / maxHorizontalScrollOffset() * travel);
    return Rect{x, viewport.y + viewport.height - thumbHeight - thumbInset, thumbWidth, thumbHeight};
}

Rect ScrollView::verticalThumbRect() const {
    if (!hasVerticalOverflow()) {
        return Rect{};
    }

    const float thumbWidth = scrollbarThickness_;
    const float thumbInset = scrollbarInset_;
    constexpr float minThumbHeight = 24.0f;
    const Rect viewport = viewportRect();
    const float contentHeight = resolvedContentHeight();
    const float thumbHeight = std::max(minThumbHeight, viewport.height * viewport.height / contentHeight);
    const float travel = std::max(0.0f, viewport.height - thumbHeight - thumbInset * 2.0f);
    const float y = viewport.y + thumbInset + (maxScrollOffset() <= 0.0f ? 0.0f : scrollOffset_ / maxScrollOffset() * travel);
    return Rect{viewport.x + viewport.width - thumbWidth - thumbInset, y, thumbWidth, thumbHeight};
}

float ScrollView::resolvedContentWidth() const {
    if (contentWidth_ > 0.0f) {
        return contentWidth_;
    }
    if (content_ && content_->preferredSize().width > 0.0f) {
        return content_->preferredSize().width;
    }
    return viewportRect().width;
}

float ScrollView::resolvedContentHeight() const {
    if (contentHeight_ > 0.0f) {
        return contentHeight_;
    }
    if (content_ && content_->preferredSize().height > 0.0f) {
        return content_->preferredSize().height;
    }
    // Width-aware content is opt-in; explicit extents and legacy sizing win.
    if (auto* stack = dynamic_cast<Stack*>(content_.get()); stack && stack->engine() == StackEngine::Yoga) {
        const auto viewport = viewportRect();
        const bool explicitWidth = contentWidth_ > 0 || content_->preferredSize().width > 0;
        const float width = explicitWidth ? resolvedContentWidth() : viewport.width;
        auto measured = stack->measure({std::max(0.0f, width), INFINITY});
        if (!explicitWidth && scrollbarMode_ == ScrollbarMode::Always && measured.height > viewport.height + 0.001f) {
            const float gutter = scrollbarThickness_ + scrollbarInset_ * 2.0f;
            measured = stack->measure({std::max(0.0f, width - gutter), INFINITY});
        }
        return std::max(viewport.height, measured.height);
    }
    return viewportRect().height;
}

float ScrollView::clampHorizontalOffset(float offset) const {
    return std::max(0.0f, std::min(offset, maxHorizontalScrollOffset()));
}

float ScrollView::clampOffset(float offset) const {
    return std::max(0.0f, std::min(offset, maxScrollOffset()));
}

bool ScrollView::hasHorizontalOverflow() const {
    return resolvedContentWidth() > viewportRect().width + 0.001f;
}

bool ScrollView::hasVerticalOverflow() const {
    return resolvedContentHeight() > viewportRect().height + 0.001f;
}

Rect ScrollView::viewportRect() const {
    return frame();
}

void ScrollView::resetScrollMotion(float offset) {
    scrollMotion_.reset(offset);
}

bool ScrollView::advanceScrollMotion(double nowMs) {
    if (!scrollMotion_.running()) {
        return false;
    }

    const float previous = scrollOffset_;
    scrollMotion_.tick(nowMs);
    scrollOffset_ = clampOffset(internal::wheelPresentationOffset(scrollMotion_, previous, textDpiScale()));
    if (std::fabs(scrollOffset_ - previous) > 0.001f) {
        notifyScrollbarActivity();
        layoutChildren();
        invalidate();
    }
    return true;
}

bool ScrollView::advanceFling(double nowMs) {
    if (!flingRunning_) {
        return false;
    }
    if (!hasVerticalOverflow()) {
        stopFling();
        return false;
    }
    const double dtSec = std::clamp((nowMs - flingLastMs_) / 1000.0, 0.0, 0.05);
    flingLastMs_ = nowMs;
    if (dtSec <= 0.0) {
        return true;
    }
    constexpr double kDeceleration = 3.2; // Natural mobile inertia decay (s^-1)
    const double decay = std::exp(-kDeceleration * dtSec);
    const float delta = static_cast<float>(flingVelocity_ * (1.0 - decay) / kDeceleration);
    flingVelocity_ = static_cast<float>(flingVelocity_ * decay);

    const float previous = scrollOffset_;
    const float maxOffset = maxScrollOffset();
    const float next = std::clamp(scrollOffset_ + delta, 0.0f, maxOffset);
    scrollOffset_ = next;
    const bool hitEdge = (next <= 0.001f && flingVelocity_ < 0.0f) ||
                         (next >= maxOffset - 0.001f && flingVelocity_ > 0.0f);
    if (std::fabs(scrollOffset_ - previous) > 0.001f) {
        notifyScrollbarActivity();
        layoutChildren();
        invalidate();
    }
    if (hitEdge || std::fabs(flingVelocity_) < 28.0f) {
        flingRunning_ = false;
        flingVelocity_ = 0.0f;
        if (scrollbarMode_ == ScrollbarMode::OverlayAutoHide && !touchScrollActive_ && scrollbarAlpha_ > 0.001f) {
            scrollbarFadeStartMs_ = nowMs + 480.0;
            scrollbarFadeActive_ = true;
        }
    }
    return true;
}

bool ScrollView::advanceScrollbarFade(double nowMs) {
    if (scrollbarMode_ != ScrollbarMode::OverlayAutoHide || !scrollbarFadeActive_) {
        return false;
    }
    if (touchScrollActive_ || flingRunning_ || scrollMotion_.running()) {
        scrollbarAlpha_ = 1.0f;
        scrollbarFadeStartMs_ = nowMs + 480.0;
        return true;
    }
    if (nowMs < scrollbarFadeStartMs_) {
        return true;
    }
    constexpr double kFadeDurationMs = 240.0;
    const double progress = std::clamp((nowMs - scrollbarFadeStartMs_) / kFadeDurationMs, 0.0, 1.0);
    const float nextAlpha = static_cast<float>(1.0 - progress);
    if (std::fabs(nextAlpha - scrollbarAlpha_) > 0.004f) {
        scrollbarAlpha_ = nextAlpha;
        invalidate();
    }
    if (progress >= 1.0) {
        scrollbarAlpha_ = 0.0f;
        scrollbarFadeActive_ = false;
        invalidate();
        return false;
    }
    return true;
}

} // namespace oneui
