#pragma once

#include "oneui/animation.h"
#include "oneui/export.h"
#include "oneui/style_sheet.h"
#include "oneui/view.h"

#include <memory>
#include <optional>

namespace oneui {

enum class ScrollbarMode {
    Always,
    OverlayAutoHide,
    Hidden
};

class ONEUI_API ScrollView final : public View {
public:
    ScrollView();

    void setContent(std::shared_ptr<Widget> content);
    // Synchronize cached content after a prepared native-tree transaction.
    void syncPreparedContent() noexcept;
    void setContentWidth(float width);
    void setContentHeight(float height);
    void setWheelStep(float step);
    void setChromeVisible(bool visible);
    void setScrollbarMode(ScrollbarMode mode);
    ScrollbarMode scrollbarMode() const;
    void setScrollbarStyle(Color color, float thickness);
    void setScrollbarInset(float inset);
    void setTouchScrollActive(bool active);
    void startFling(float velocityPxPerSec);
    void stopFling();
    bool isFlinging() const;
    void setStyleBox(StyleBox style);
    void clearStyleBox();
    void setHorizontalScrollOffset(float offset);
    void setScrollOffset(float offset);
    float horizontalScrollOffset() const;
    float scrollOffset() const;
    float maxHorizontalScrollOffset() const;
    float maxScrollOffset() const;

    Rect paintBounds() const override { return styleBox_ ? stylePaintBounds(frame(), *styleBox_) : frame(); }
    void paint(Canvas& canvas) override;
    bool onMouseMove(const MouseEvent& event) override;
    bool onMouseDown(const MouseEvent& event) override;
    bool onMouseUp(const MouseEvent& event) override;
    bool onMouseWheel(const MouseWheelEvent& event) override;
    bool onKeyDown(const KeyEvent& event) override;
    bool onFocusChanged(bool focused) override;
    bool focusFirstLeaf() override;
    bool focusLastLeaf() override;
    bool requestFocus(Widget* descendant, bool focusVisible = true) override;
    bool tickAnimations(double nowMs) override;

private:
    void scrollFocusedIntoView();
    void layoutChildren() override;
    void resetInteractionState() override;
    Rect horizontalThumbRect() const;
    Rect verticalThumbRect() const;
    // Pointer target for the vertical scrollbar: the full track height and
    // the whole reserved gutter width, so a thin painted thumb stays easy to grab.
    Rect verticalScrollbarHitRect() const;
    float resolvedContentWidth() const;
    float resolvedContentHeight() const;
    float clampHorizontalOffset(float offset) const;
    float clampOffset(float offset) const;
    bool hasHorizontalOverflow() const;
    bool hasVerticalOverflow() const;
    Rect viewportRect() const;
    void resetScrollMotion(float offset);
    bool advanceScrollMotion(double nowMs);
    bool advanceFling(double nowMs);
    bool advanceScrollbarFade(double nowMs);
    void notifyScrollbarActivity();

    std::shared_ptr<Widget> content_;
    float contentWidth_ = 0.0f;
    float contentHeight_ = 0.0f;
    float horizontalScrollOffset_ = 0.0f;
    float scrollOffset_ = 0.0f;
    SmoothScrollMotion scrollMotion_;
    float flingVelocity_ = 0.0f;
    double flingLastMs_ = 0.0;
    bool flingRunning_ = false;
    bool touchScrollActive_ = false;
    ScrollbarMode scrollbarMode_ = ScrollbarMode::Always;
    float scrollbarAlpha_ = 0.0f;
    double scrollbarFadeStartMs_ = 0.0;
    bool scrollbarFadeActive_ = false;
    double scrollTraceLastWheelMs_ = 0.0;
    double scrollTraceLastTickMs_ = 0.0;
    float wheelStep_ = 42.0f;
    bool chromeVisible_ = true;
    Color scrollbarColor_{148, 163, 184, 180};
    float scrollbarThickness_ = 4.0f;
    float scrollbarInset_ = 5.0f;
    std::optional<StyleBox> styleBox_;
    bool draggingHorizontalThumb_ = false;
    float dragStartX_ = 0.0f;
    float dragStartHorizontalOffset_ = 0.0f;
    bool draggingVerticalThumb_ = false;
    float dragStartY_ = 0.0f;
    float dragStartVerticalOffset_ = 0.0f;
};

} // namespace oneui
