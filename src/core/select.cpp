#include "oneui/controls/select.h"

#include "oneui/controls/popup.h"
#include "oneui/style.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace oneui {
void Select::setIndicatorIcon(std::optional<IconSymbol> icon) { indicatorIcon_ = icon; invalidate(); }
namespace {

void applyFocusRingOverride(FocusRingStyle& style, const FocusRingStyleOverride& override) {
    if (override.color) {
        style.color = *override.color;
    }
    if (override.width) {
        style.width = *override.width;
    }
    if (override.offset) {
        style.offset = *override.offset;
    }
    if (override.radius) {
        style.radius = *override.radius;
    }
    if (override.visible) {
        style.visible = *override.visible;
    }
}

void applySelectStateOverride(SelectStyle& style, const SelectStateStyleOverride& override) {
    if (override.fontSize) style.fontSize = *override.fontSize;
    if (override.background) {
        style.background = *override.background;
    }
    if (override.foreground) {
        style.foreground = *override.foreground;
    }
    if (override.border) {
        style.border = *override.border;
    }
    if (override.arrowColor) {
        style.arrowColor = *override.arrowColor;
    }
    if (override.popupBackground) {
        style.popupBackground = *override.popupBackground;
    }
    if (override.popupBorder) {
        style.popupBorder = *override.popupBorder;
    }
    if (override.popupShadow) {
        style.popupShadow = *override.popupShadow;
    }
    if (override.optionBackground) {
        style.optionBackground = *override.optionBackground;
    }
    if (override.optionForeground) {
        style.optionForeground = *override.optionForeground;
    }
    if (override.selectedOptionBackground) {
        style.selectedOptionBackground = *override.selectedOptionBackground;
    }
    if (override.selectedOptionForeground) {
        style.selectedOptionForeground = *override.selectedOptionForeground;
    }
    if (override.borderWidth) {
        style.borderWidth = *override.borderWidth;
    }
    if (override.radius) {
        style.radius = *override.radius;
    }
    if (override.popupRadius) {
        style.popupRadius = *override.popupRadius;
    }
    if (override.optionRadius) {
        style.optionRadius = *override.optionRadius;
    }
    if (override.popupOffset) {
        style.popupOffset = *override.popupOffset;
    }
    if (override.popupShadowOffset) {
        style.popupShadowOffset = *override.popupShadowOffset;
    }
    if (override.padding) {
        style.padding = *override.padding;
    }
    if (override.optionInset) {
        style.optionInset = *override.optionInset;
    }
    if (override.focusRing) {
        applyFocusRingOverride(style.focusRing, *override.focusRing);
    }
}

SelectStyle baseSelectStyle(bool disabled, bool hovered, bool pressed) {
    const auto& t = theme();
    SelectStyle style;
    style.fontSize = t.fontMd;
    style.background = disabled ? t.disabledBackground : (pressed ? t.pressedBackground : (hovered ? t.hoverBackground : t.surface));
    style.foreground = disabled ? t.disabledForeground : t.text;
    style.border = disabled ? t.disabledBorder : (pressed ? t.pressedBorder : (hovered ? t.hoverBorder : t.border));
    style.arrowColor = disabled ? t.disabledForeground : t.textMuted;
    style.popupBackground = t.surface;
    style.popupBorder = t.borderStrong;
    style.popupShadow = t.shadowColor;
    style.optionBackground = Color{0, 0, 0, 0};
    style.optionForeground = t.text;
    style.selectedOptionBackground = t.selectedBackground;
    style.selectedOptionForeground = t.selectedForeground;
    style.borderWidth = 1.0f;
    style.radius = t.radiusMd;
    style.popupRadius = t.radiusMd;
    style.optionRadius = 6.0f;
    style.popupOffset = 4.0f;
    style.popupShadowOffset = 2.0f;
    style.padding = Insets{0.0f, 12.0f};
    style.optionInset = Insets{2.0f, 4.0f};
    style.focusRing = FocusRingStyle{t.focusOutline, t.focusOutlineWidth, t.focusOutlineOffset, t.radiusLg, true};
    return style;
}

PopupOutsidePointerPolicy selectPopupOutsidePointerPolicy() {
    return PopupOutsidePointerPolicy::Close;
}

Rect unboundedSelectPopupViewport(Rect anchor, Size preferredSize, float offset) {
    const float extent = std::numeric_limits<float>::max() / 8.0f;
    const float minimumX = std::min(anchor.x, anchor.x + anchor.width - preferredSize.width) - offset - extent;
    const float minimumY = std::min(anchor.y, anchor.y - preferredSize.height - offset) - extent;
    return Rect{minimumX, minimumY, extent * 2.0f, extent * 2.0f};
}

PopupPlacementRequest selectPopupPlacementRequest(
    Rect anchor,
    Size preferredSize,
    float offset,
    std::optional<Rect> viewport) {
    return PopupPlacementRequest{
        anchor,
        preferredSize,
        viewport.value_or(unboundedSelectPopupViewport(anchor, preferredSize, offset)),
        PopupPreferredPlacement::BottomStart,
        offset
    };
}

} // namespace

Select::Select() {
    setPreferredSize(Size{180.0f, 36.0f});
}

void Select::setItems(std::vector<std::wstring> items) {
    if (items_ == items && selectedIndex() == effectiveSelectedIndex()) {
        return;
    }
    const int previous = effectiveSelectedIndex();
    items_ = std::move(items);
    const int next = effectiveSelectedIndex();
    selectedBinding_.set(next, selectedIndex_);
    if (previous != next && onChanged_) {
        onChanged_(next);
    }
    if (items_.empty()) {
        closePopupSurface(PopupLightDismissReason::Unavailable);
    } else if (popup_.open) {
        popup_.hoveredIndex = effectiveSelectedIndex();
        popup_.pressedIndex = -1;
        popup_.fieldPressed = false;
    }
    invalidate();
}

void Select::setSelectedIndex(int index) {
    assignSelectedIndex(index);
}

int Select::selectedIndex() const {
    return selectedBinding_.get(selectedIndex_);
}

void Select::bindSelectedIndex(State<int>& state) {
    selectedBinding_ = Binding<int>(state, [this] {
        if (popup_.open) {
            popup_.hoveredIndex = effectiveSelectedIndex();
        }
        invalidate();
    });
    invalidate();
}

void Select::setStyleOverride(SelectStyleOverride style) {
    styleOverride_ = std::move(style);
    invalidate();
}

void Select::clearStyleOverride() {
    styleOverride_.reset();
    invalidate();
}

void Select::setOnChanged(std::function<void(int)> callback) {
    onChanged_ = std::move(callback);
}

void Select::paint(Canvas& canvas) {
    if (const auto viewport = canvas.viewportBounds();
        viewport && viewport->width > 0.0f && viewport->height > 0.0f) {
        Rect effective = *viewport;
        if (const auto clip = canvas.clipBounds();
            clip && clip->width > 0.0f && clip->height > 0.0f) {
            const float x1 = std::max(effective.x, clip->x);
            const float y1 = std::max(effective.y, clip->y);
            const float x2 = std::min(effective.x + effective.width, clip->x + clip->width);
            const float y2 = std::min(effective.y + effective.height, clip->y + clip->height);
            if (x2 > x1 && y2 > y1) {
                effective = Rect{x1, y1, x2 - x1, y2 - y1};
            }
        }
        popupViewport_ = effective;
    }
    const Rect rect = frame();
    const SelectStyle fieldStyle = resolvedFieldStyle();

    if (focusVisible() && !disabled() && fieldStyle.focusRing.visible) {
        const float offset = fieldStyle.focusRing.offset;
        canvas.strokeRect(
            Rect{rect.x - offset, rect.y - offset, rect.width + offset * 2.0f, rect.height + offset * 2.0f},
            fieldStyle.focusRing.color,
            fieldStyle.focusRing.radius,
            fieldStyle.focusRing.width);
    }

    canvas.fillRect(rect, fieldStyle.background, fieldStyle.radius);
    canvas.strokeRect(rect, fieldStyle.border, fieldStyle.radius, fieldStyle.borderWidth);
    canvas.drawTextStyledEllipsized(
        selectedText(),
        Rect{
            rect.x + fieldStyle.padding.left,
            rect.y + fieldStyle.padding.top,
            std::max(0.0f, rect.width - fieldStyle.padding.horizontal() - 18.0f),
            std::max(0.0f, rect.height - fieldStyle.padding.vertical())},
        fieldStyle.foreground,
        fieldStyle.fontSize,
        TextAlign::Left);

    const float cx = rect.x + rect.width - 20.0f;
    const float cy = rect.y + rect.height / 2.0f + 1.0f;
    if (indicatorIcon_) {
        paintIcon(canvas, *indicatorIcon_, Rect{cx-6.0f,cy-7.0f,12.0f,12.0f},fieldStyle.arrowColor,Color{0,0,0,0},1.1f);
    } else {
        canvas.drawLine(Point{cx - 5.0f, cy - 3.0f}, Point{cx, cy + 2.0f}, fieldStyle.arrowColor, 1.5f);
        canvas.drawLine(Point{cx, cy + 2.0f}, Point{cx + 5.0f, cy - 3.0f}, fieldStyle.arrowColor, 1.5f);
    }

    if (!popup_.open || !interactive() || items_.empty()) {
        return;
    }

    const Rect popup = popupSurfaceRect();
    canvas.fillRect(Rect{popup.x, popup.y + fieldStyle.popupShadowOffset, popup.width, popup.height}, fieldStyle.popupShadow, fieldStyle.popupRadius);
    canvas.fillRect(popup, fieldStyle.popupBackground, fieldStyle.popupRadius);
    canvas.strokeRect(popup, fieldStyle.popupBorder, fieldStyle.popupRadius, fieldStyle.borderWidth);

    const int selected = effectiveSelectedIndex();
    canvas.save();
    canvas.clipRect(popup);
    const int end = std::min(static_cast<int>(items_.size()), popup_.firstVisibleIndex + popupVisibleRows());
    for (int i = popup_.firstVisibleIndex; i < end; ++i) {
        const Rect row = popupOptionRect(i);
        const SelectStyle optionStyle = resolvedOptionStyle(i);
        if (optionStyle.optionBackground.a > 0) {
            canvas.fillRect(row.inset(optionStyle.optionInset), optionStyle.optionBackground, optionStyle.optionRadius);
        }
        canvas.drawTextStyledEllipsized(
            items_[static_cast<std::size_t>(i)],
            Rect{row.x + optionStyle.padding.left, row.y + optionStyle.padding.top, std::max(0.0f, row.width - optionStyle.padding.horizontal()), std::max(0.0f, row.height - optionStyle.padding.vertical())},
            i == selected ? optionStyle.selectedOptionForeground : optionStyle.optionForeground,
            optionStyle.fontSize,
            TextAlign::Left);
    }
    if (popupVisibleRows() < static_cast<int>(items_.size())) {
        const float total = static_cast<float>(items_.size());
        const float thumbHeight = std::max(12.0f, popup.height * popupVisibleRows() / total);
        const float travel = popup.height - thumbHeight;
        const float position = travel * popup_.firstVisibleIndex / std::max(1, static_cast<int>(items_.size()) - popupVisibleRows());
        canvas.fillRect(Rect{popup.x + popup.width - 4.0f, popup.y + position, 2.0f, thumbHeight}, fieldStyle.arrowColor, 1.0f);
    }
    canvas.restore();
}

bool Select::onMouseMove(const MouseEvent& event) {
    if (!interactive()) {
        closePopupSurface(PopupLightDismissReason::Unavailable);
        return false;
    }
    const bool next = contains(event.position);
    const bool moved=!lastHoverPosition_ || lastHoverPosition_->x!=event.position.x || lastHoverPosition_->y!=event.position.y;
    lastHoverPosition_=event.position;
    // Window hover reconciliation can replay the stationary pointer after a
    // keyboard-driven paint. Only a real move onto an option changes the choice.
    const int hit=popup_.open && moved?hitPopupOptionIndex(event.position):-1;
    const int nextIndex=popup_.open?(hit>=0?hit:popup_.hoveredIndex):-1;
    if (next == hovered_ && nextIndex == popup_.hoveredIndex) {
        return false;
    }
    hovered_ = next;
    popup_.hoveredIndex = nextIndex;
    invalidate();
    return true;
}

bool Select::onMouseDown(const MouseEvent& event) {
    if (!interactive() || items_.empty()) {
        closePopupSurface(PopupLightDismissReason::Unavailable);
        return false;
    }

    if (popup_.open) {
        if (contains(event.position)) {
            popup_.fieldPressed = true;
            popup_.pressedIndex = -1;
            invalidate();
            return true;
        }

        const int index = hitPopupOptionIndex(event.position);
        if (index >= 0) {
            popup_.fieldPressed = true;
            popup_.pressedIndex = index;
            invalidate();
            return true;
        }

        if (selectPopupOutsidePointerPolicy() == PopupOutsidePointerPolicy::Close) {
            closePopupSurface(PopupLightDismissReason::OutsidePointer);
        }
        return false;
    }

    if (!contains(event.position)) {
        return false;
    }

    popup_.fieldPressed = true;
    popup_.pressedIndex = -1;
    invalidate();
    return true;
}

bool Select::onMouseUp(const MouseEvent& event) {
    if (!interactive()) {
        closePopupSurface(PopupLightDismissReason::Unavailable);
        return false;
    }

    const bool wasPressed = popup_.fieldPressed;
    const int wasPressedIndex = popup_.pressedIndex;
    popup_.fieldPressed = false;
    popup_.pressedIndex = -1;

    if (!wasPressed) {
        return false;
    }

    if (popup_.open) {
        const int index = hitPopupOptionIndex(event.position);
        if (wasPressedIndex >= 0 && index == wasPressedIndex) {
            assignSelectedIndex(index);
            closePopupSurface();
        } else if (wasPressedIndex < 0 && contains(event.position)) {
            closePopupSurface();
        }
        invalidate();
        return true;
    }

    if (contains(event.position) && !items_.empty()) {
        openPopupSurface();
    }

    invalidate();
    return wasPressed;
}

bool Select::onMouseWheel(const MouseWheelEvent& event) {
    if (!interactive() || !popup_.open || !popupSurfaceRect().contains(event.position)) { return false; }
    if (!std::isfinite(event.deltaY)) { return false; }
    const float nextRemainder = popup_.wheelRemainder + (-event.deltaY * 3.0f);
    const int delta = static_cast<int>(std::trunc(nextRemainder));
    popup_.wheelRemainder = nextRemainder - static_cast<float>(delta);
    const int maxFirst = std::max(0, static_cast<int>(items_.size()) - popupVisibleRows());
    const int nextFirst = std::clamp(popup_.firstVisibleIndex + delta, 0, maxFirst);
    if ((nextFirst == 0 && popup_.wheelRemainder < 0.0f) || (nextFirst == maxFirst && popup_.wheelRemainder > 0.0f)) {
        popup_.wheelRemainder = 0.0f;
    }
    popup_.firstVisibleIndex = nextFirst;
    popup_.hoveredIndex = hitPopupOptionIndex(event.position);
    popup_.pressedIndex = -1;
    invalidate();
    return true;
}

bool Select::onKeyDown(const KeyEvent& event) {
    if (!interactive() || items_.empty()) {
        closePopupSurface(PopupLightDismissReason::Unavailable);
        return false;
    }

    if (!popup_.open) {
        if (event.key == Key::Space || event.key == Key::Enter || event.key == Key::Down || event.key == Key::Up) {
            openPopupSurface();
            return true;
        }
        return false;
    }

    if (event.key == Key::Down) {
        popup_.hoveredIndex = std::min(static_cast<int>(items_.size()) - 1, std::max(0, popup_.hoveredIndex) + 1);
        revealPopupIndex(popup_.hoveredIndex);
        invalidate();
        return true;
    }

    if (event.key == Key::Up) {
        popup_.hoveredIndex = std::max(0, (popup_.hoveredIndex < 0 ? effectiveSelectedIndex() : popup_.hoveredIndex) - 1);
        revealPopupIndex(popup_.hoveredIndex);
        invalidate();
        return true;
    }

    if (event.key == Key::Home || event.key == Key::End || event.key == Key::PageUp || event.key == Key::PageDown) {
        const int current = std::max(0, popup_.hoveredIndex);
        popup_.hoveredIndex = event.key == Key::Home ? 0 : event.key == Key::End ? static_cast<int>(items_.size()) - 1
            : std::clamp(current + (event.key == Key::PageDown ? popupVisibleRows() : -popupVisibleRows()), 0, static_cast<int>(items_.size()) - 1);
        revealPopupIndex(popup_.hoveredIndex);
        invalidate();
        return true;
    }
    if (event.key == Key::Escape) {
        closePopupSurface(PopupLightDismissReason::EscapeKey);
        invalidate();
        return true;
    }

    if (event.key == Key::Space || event.key == Key::Enter) {
        assignSelectedIndex(popup_.hoveredIndex < 0 ? effectiveSelectedIndex() : popup_.hoveredIndex);
        closePopupSurface();
        invalidate();
        return true;
    }

    return false;
}

bool Select::isFocusable() const {
    return interactive() && !items_.empty();
}

CursorKind Select::cursor(Point point) const {
    if (!interactive()) {
        return CursorKind::Default;
    }
    return (contains(point) || hitPopupOptionIndex(point) >= 0)
        ? CursorKind::Pointer : CursorKind::Default;
}

bool Select::onFocusChanged(bool focused) {
    Widget::onFocusChanged(focused);
    if (!focused || !interactive()) {
        closePopupSurface(PopupLightDismissReason::FocusLost);
    }
    return true;
}

bool Select::hitTest(Point point) const {
    if (!interactive()) {
        return false;
    }
    const bool inAnchor = contains(point);
    const bool inPopup = popup_.open && !items_.empty() && popupSurfaceRect().contains(point);
    const bool capturesOutside = popup_.open && !items_.empty() && selectPopupOutsidePointerPolicy() != PopupOutsidePointerPolicy::PassThrough;
    return inAnchor || inPopup || capturesOutside;
}

bool Select::paintsAboveSiblings() const {
    return interactive() && popup_.open && !items_.empty();
}

Rect Select::paintBounds() const {
    const Rect field = frame();
    if (!paintsAboveSiblings()) {
        return field;
    }
    // The inline popup paints outside the field; hover and scroll changes must
    // invalidate it, including the drop shadow below the surface.
    const Rect popup = popupSurfaceRect();
    const float shadow = std::max(0.0f, resolvedFieldStyle().popupShadowOffset);
    const float x = std::min(field.x, popup.x);
    const float y = std::min(field.y, popup.y);
    const float right = std::max(field.x + field.width, popup.x + popup.width);
    const float bottom = std::max(field.y + field.height, popup.y + popup.height + shadow);
    return Rect{x, y, right - x, bottom - y};
}

AccessibilityInfo Select::accessibilityInfo() const {
    auto info = Widget::accessibilityInfo();
    if (info.role == AccessibilityRole::None) {
        info.role = AccessibilityRole::ComboBox;
    }
    info.value = selectedText();
    info.state.expanded = interactive() && popup_.open && !items_.empty();
    return info;
}

void Select::assignSelectedIndex(int index) {
    if (items_.empty()) {
        const int previous = selectedIndex();
        selectedBinding_.set(0, selectedIndex_);
        invalidate();
        if (previous != 0 && onChanged_) {
            onChanged_(0);
        }
        return;
    }

    const int maxIndex = static_cast<int>(items_.size()) - 1;
    const int previous = std::clamp(selectedIndex(), 0, maxIndex);
    const int next = std::clamp(index, 0, maxIndex);

    selectedBinding_.set(next, selectedIndex_);
    if (previous != next && popup_.open) {
        popup_.hoveredIndex = next;
        revealPopupIndex(next);
    }
    invalidate();
    if (previous != next && onChanged_) {
        onChanged_(next);
    }
}

std::wstring Select::selectedText() const {
    if (items_.empty()) {
        return L"";
    }

    const int index = std::clamp(selectedIndex(), 0, static_cast<int>(items_.size()) - 1);
    return items_[static_cast<std::size_t>(index)];
}

SelectStyle Select::resolvedFieldStyle() const {
    SelectStyle style = baseSelectStyle(disabled(), hovered_, popup_.fieldPressed);
    if (!styleOverride_) {
        return style;
    }

    if (styleOverride_->normal) {
        applySelectStateOverride(style, *styleOverride_->normal);
    }
    if (disabled() && styleOverride_->disabled) {
        applySelectStateOverride(style, *styleOverride_->disabled);
    } else if (popup_.fieldPressed && styleOverride_->pressed) {
        applySelectStateOverride(style, *styleOverride_->pressed);
    } else if (hovered_ && styleOverride_->hovered) {
        applySelectStateOverride(style, *styleOverride_->hovered);
    }
    if (focusVisible() && styleOverride_->focusVisible) {
        applySelectStateOverride(style, *styleOverride_->focusVisible);
    }
    return style;
}

SelectStyle Select::resolvedOptionStyle(int index) const {
    const bool active = index == effectiveSelectedIndex();
    const bool hovered = index == popup_.hoveredIndex;
    const bool pressed = index == popup_.pressedIndex;
    SelectStyle style = baseSelectStyle(disabled(), hovered, pressed);
    if (active) {
        style.optionBackground = style.selectedOptionBackground;
    } else if (hovered) {
        style.optionBackground = theme().hoverBackground;
    }

    if (!styleOverride_) {
        return style;
    }

    if (styleOverride_->normal) {
        applySelectStateOverride(style, *styleOverride_->normal);
    }
    if (active) {
        style.optionBackground = style.selectedOptionBackground;
    }
    if (disabled() && styleOverride_->disabled) {
        applySelectStateOverride(style, *styleOverride_->disabled);
    } else if (pressed && styleOverride_->pressed) {
        applySelectStateOverride(style, *styleOverride_->pressed);
    } else if (active && styleOverride_->selected) {
        applySelectStateOverride(style, *styleOverride_->selected);
        style.optionBackground = style.selectedOptionBackground;
    } else if (hovered && styleOverride_->hovered) {
        applySelectStateOverride(style, *styleOverride_->hovered);
    }
    if (focusVisible() && styleOverride_->focusVisible) {
        applySelectStateOverride(style, *styleOverride_->focusVisible);
    }
    return style;
}

bool Select::hasInteractionState() const {
    return hovered_ || popup_.open || popup_.fieldPressed || popup_.hoveredIndex >= 0 || popup_.pressedIndex >= 0;
}

void Select::resetInteractionState() {
    hovered_ = false;
    popup_ = LightDismissModel{};
}

float Select::popupRowHeight() const {
    const Rect rect = frame();
    return std::max(28.0f, rect.height);
}

int Select::popupVisibleRows() const {
    float available = popupRowHeight() * 8.0f;
    if (popupViewport_) {
        const auto viewport = *popupViewport_;
        const auto rect = frame();
        const float above = rect.y - viewport.y - 8.0f;
        const float below = viewport.y + viewport.height - rect.y - rect.height - 8.0f;
        available = std::min(available, std::max(above, below));
    }
    return std::max(1, std::min(static_cast<int>(items_.size()), static_cast<int>(available / popupRowHeight())));
}

void Select::revealPopupIndex(int index) {
    const int rows = popupVisibleRows();
    if (index < popup_.firstVisibleIndex) { popup_.firstVisibleIndex = index; }
    if (index >= popup_.firstVisibleIndex + rows) { popup_.firstVisibleIndex = index - rows + 1; }
    popup_.firstVisibleIndex = std::clamp(popup_.firstVisibleIndex, 0, std::max(0, static_cast<int>(items_.size()) - rows));
}

Rect Select::popupSurfaceRect() const {
    const Rect rect = frame();
    const float rowHeight = popupRowHeight();
    const SelectStyle style = resolvedFieldStyle();
    const Size popupSize{rect.width, rowHeight * static_cast<float>(popupVisibleRows())};
    return PopupPlacement::resolve(
        selectPopupPlacementRequest(rect, popupSize, style.popupOffset, popupViewport_)).rect;
}

Rect Select::popupOptionRect(int index) const {
    const Rect popup = popupSurfaceRect();
    const float rowHeight = popupRowHeight();
    return Rect{popup.x, popup.y + rowHeight * static_cast<float>(index - popup_.firstVisibleIndex), popup.width, rowHeight};
}

int Select::hitPopupOptionIndex(Point point) const {
    if (!popup_.open || items_.empty() || !popupSurfaceRect().contains(point)) {
        return -1;
    }
    for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
        if (popupOptionRect(i).contains(point)) {
            return i;
        }
    }
    return -1;
}

int Select::effectiveSelectedIndex() const {
    if (items_.empty()) {
        return 0;
    }
    return std::clamp(selectedIndex(), 0, static_cast<int>(items_.size()) - 1);
}

void Select::openPopupSurface() {
    if (!interactive() || items_.empty()) {
        closePopupSurface();
        return;
    }

    const bool changed = !popup_.open || popup_.hoveredIndex != effectiveSelectedIndex() || popup_.pressedIndex != -1 || popup_.fieldPressed;
    popup_.open = true;
    popup_.hoveredIndex = effectiveSelectedIndex();
    revealPopupIndex(popup_.hoveredIndex);
    popup_.pressedIndex = -1;
    popup_.fieldPressed = false;
    if (changed) {
        invalidate();
    }
}

void Select::closePopupSurface(PopupLightDismissReason reason) {
    (void)reason;
    const bool changed = popup_.open || popup_.hoveredIndex != -1 || popup_.pressedIndex != -1 || popup_.fieldPressed;
    popup_ = LightDismissModel{};
    if (changed) {
        invalidate();
    }
}

} // namespace oneui
