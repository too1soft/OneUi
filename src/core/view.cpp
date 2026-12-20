#include "internal/frame_profile.h"
#include "internal/developer_tools.h"
#include "oneui/view.h"
#include "internal/key_dispatch_scope.h"
#include "internal/virtual_row_paint.h"
#include "oneui/controls/popup.h"
#include "oneui/controls/interactive_surface.h"

#include <algorithm>
#include <stdexcept>
#include <unordered_set>

namespace oneui {

struct View::ChildAnimationRelay {
    View* parent;

    void operator()() const { parent->requestAnimationFrame(); }
};

std::shared_ptr<Widget> View::activeFocusChild() const {
    if (!interactive()) return {};
    for (const auto& child : children_)
        if (child.get() == focusedChild_ && isChildInteractive(child.get()) && child->focused()) return child;
    return {};
}
void View::setTextEnvironment(std::wstring family, float scale) {
    Widget::setTextEnvironment(family, scale);
    family = textFontFamily();
    const auto children = children_;
    for (const auto& child : children) child->setTextEnvironment(family, scale);
}
namespace {

bool intersects(Rect lhs, Rect rhs) {
    return lhs.x < rhs.x + rhs.width &&
           lhs.x + lhs.width > rhs.x &&
           lhs.y < rhs.y + rhs.height &&
           lhs.y + lhs.height > rhs.y;
}

} // namespace

void View::layoutSubtree() {
    internal::layoutWidgetSubtree(*this);
}

View::~View() {
    // Destruction only detaches ownership. Emitting invalidation while a view
    // hierarchy is being torn down can re-enter an ancestor that is itself in
    // destruction. Explicit add/clear mutations still invalidate normally.
    Widget::setInvalidator({});
    Widget::setRectInvalidator({});
    Widget::setAnimationScheduler({});
    clearChildren();
}

void View::add(std::shared_ptr<Widget> child) {
    if (!child) {
        return;
    }
    installChildCallbacks(*child);
    children_.push_back(std::move(child));
    invalidate();
}

void View::clearChildren() {
    const bool hadChildren = !children_.empty();
    if (focusedChild_) {
        focusedChild_->onFocusChanged(false);
    }
    focusedChild_ = nullptr;
    pressedChild_ = nullptr;
    hoveredChild_ = nullptr;
    for (const auto& child : children_) {
        child->detachFromOwner(this);
    }
    children_.clear();
    if (hadChildren) {
        invalidate();
    }
}

const std::vector<std::shared_ptr<Widget>>& View::children() const {
    return children_;
}

void View::setInvalidator(std::function<void()> invalidator) {
    // Child callbacks forward through this View, so they keep using its current
    // invalidators after attachment or reparenting.
    Widget::setInvalidator(std::move(invalidator));
}

void View::setRectInvalidator(std::function<void(Rect)> invalidator) {
    Widget::setRectInvalidator(std::move(invalidator));
}

void View::setAnimationScheduler(std::function<void()> scheduler) {
    const auto* relay = scheduler.target<ChildAnimationRelay>();
    const bool assemblingDetached = relay && !relay->parent->hasAnimationScheduler();
    Widget::setAnimationScheduler(std::move(scheduler));
    // Each existing child already forwards through this View. When its new
    // parent cannot schedule frames yet, replaying child setters cannot wake
    // the tree. An installed window scheduler still reaches every owned leaf.
    if (assemblingDetached) return;
    for (const auto& child : children_) {
        child->refreshAnimationSchedulerFromOwner(
            this,
            [this] { requestAnimationFrame(); });
    }
}

void View::styleScopeChanged() {
    Widget::styleScopeChanged();
    const auto children = children_;
    for (const auto& child : children) child->inheritStyleScope(styleScope(), this);
}

void View::installChildCallbacks(Widget& child) {
    child.inheritStyleScope(styleScope(), this);
    child.setTextEnvironment(textFontFamily(), textDpiScale());
    child.attachToOwner(
        this,
        [this] { invalidate(); },
        [this](Rect rect) { invalidateChildRect(rect); },
        ChildAnimationRelay{this});
}

Rect View::paintBounds() const {
    Rect bounds=frame();
    for(const auto& child:children_)if(child->visible()) {
        const auto b=child->paintBounds();
        const float x=(std::min)(bounds.x,b.x),y=(std::min)(bounds.y,b.y);
        bounds={x,y,(std::max)(bounds.x+bounds.width,b.x+b.width)-x,(std::max)(bounds.y+bounds.height,b.y+b.height)-y};
    }
    return bounds;
}

void View::paint(Canvas& canvas) {
    {
        internal::FrameSpan span(internal::FrameStage::Layout);
        using Paint = internal::VirtualRowPaint;
        if (Paint::clippedContents == this) {
            const Paint::Scope<const Widget*> layout(Paint::layoutForPaint, this);
            layoutChildren();
        } else {
            layoutChildren();
        }
    }
    const auto clip = canvas.clipBounds();
    const bool canCullByClip = clip && clip->width > 0.0f && clip->height > 0.0f;
    const auto intersectsClip = [&](const Widget& child) {
        // An on-clip frame can paint directly. Check the expanded bounds when
        // the frame misses the clip, since shadows and popups can extend past it.
        return !canCullByClip || intersects(child.frame(), *clip) ||
               intersects(child.paintBounds(), *clip);
    };
    bool hasAboveSiblings = false;
    for (const auto& child : children_) {
        if (!child->visible()) {
            continue;
        }
        if (!intersectsClip(*child)) {
            continue;
        }
        if (child->paintsAboveSiblings()) {
            hasAboveSiblings = true;
            continue;
        }
        internal::DiagnosticPaintSpan diagnostic(*child);
        child->paint(canvas);
    }

    if (!hasAboveSiblings) {
        return;
    }

    for (const auto& child : children_) {
        if (!child->visible() || !child->paintsAboveSiblings()) {
            continue;
        }
        if (!intersectsClip(*child)) {
            continue;
        }
        internal::DiagnosticPaintSpan diagnostic(*child);
        child->paint(canvas);
    }
}

bool View::onMouseMove(const MouseEvent& event) {
    if (!interactive()) {
        clearInteractionState();
        return false;
    }

    if (pressedChild_ && isChildInteractive(pressedChild_)) {
        const bool changed = pressedChild_->onMouseMove(event);
        if (changed) {
            if (hoveredChild_ && hoveredChild_ != pressedChild_) {
                clearHoveredChildExcept(pressedChild_);
            }
            hoveredChild_ = pressedChild_;
        }
        return changed;
    }

    Widget* child = hitTestChild(event.position);
    bool changed = false;
    if (child != hoveredChild_) {
        changed = clearHoveredChildExcept(child);
        hoveredChild_ = child;
    }

    if (!child || !isChildInteractive(child)) {
        return changed;
    }

    return child->onMouseMove(event) || changed;
}

bool View::onMouseDown(const MouseEvent& event) {
    if (!interactive()) {
        clearInteractionState();
        focusChild(nullptr);
        return false;
    }

    for (auto it = children_.rbegin(); it != children_.rend(); ++it) {
        Widget& child = **it;
        if (!child.visible() || child.disabled() || !child.paintsAboveSiblings() || !child.hitTest(event.position)) {
            continue;
        }

        pressedChild_ = &child;
        const bool handled = child.onMouseDown(event);
        if (handled) {
            if (child.takesFocusOnPointer()) focusChild(&child, false);
            return true;
        }
        pressedChild_ = nullptr;
    }

    for (auto it = children_.rbegin(); it != children_.rend(); ++it) {
        Widget& child = **it;
        if (!child.visible() || child.disabled() || child.paintsAboveSiblings() || !child.hitTest(event.position)) {
            continue;
        }

        pressedChild_ = &child;
        const bool handled = child.onMouseDown(event);
        if ((handled || child.isFocusable()) && child.takesFocusOnPointer()) {
            focusChild(&child, false);
        } else if (!handled && !child.isFocusable() && focusedChild_ && focusedChild_ != &child) {
            focusChild(nullptr);
        }
        // Composite views participate in keyboard focus because they own
        // focusable descendants. An otherwise unhandled pointer event inside
        // that view must remain available to an interactive parent surface.
        return handled;
    }

    focusChild(nullptr);
    pressedChild_ = nullptr;
    return false;
}

bool View::takesFocusOnPointer() const {
    return Widget::takesFocusOnPointer() && (!pressedChild_ || pressedChild_->takesFocusOnPointer());
}

bool View::onMouseUp(const MouseEvent& event) {
    if (!interactive()) {
        pressedChild_ = nullptr;
        return false;
    }

    if (!pressedChild_) {
        return false;
    }

    Widget* child = pressedChild_;
    pressedChild_ = nullptr;
    if (!isChildInteractive(child)) {
        return false;
    }
    return child->onMouseUp(event);
}

bool View::onMouseWheel(const MouseWheelEvent& event) {
    if (!interactive()) {
        return false;
    }

    for (const bool above : {true, false}) {
        for (auto it = children_.rbegin(); it != children_.rend(); ++it) {
            Widget& child = **it;
            if (child.paintsAboveSiblings() != above || !child.visible() || child.disabled() || !child.hitTest(event.position)) {
                continue;
            }
            if (child.onMouseWheel(event)) {
                return true;
            }
        }
    }

    return false;
}

#include "view_keyboard.inc"

CursorKind View::cursor(Point point) const {
    if (!interactive() || !hitTest(point)) {
        return CursorKind::Default;
    }

    if (pressedChild_ && pressedChild_->visible() && pressedChild_->hitTest(point)) {
        return pressedChild_->cursor(point);
    }

    if (hoveredChild_ && hoveredChild_->visible() && hoveredChild_->hitTest(point)) {
        return hoveredChild_->cursor(point);
    }

    for (auto it = children_.rbegin(); it != children_.rend(); ++it) {
        const auto& child = *it;
        if (!child->visible() || !child->paintsAboveSiblings() || !child->hitTest(point)) {
            continue;
        }
        return child->cursor(point);
    }

    for (auto it = children_.rbegin(); it != children_.rend(); ++it) {
        const auto& child = *it;
        if (!child->visible() || child->paintsAboveSiblings() || !child->hitTest(point)) {
            continue;
        }
        return child->cursor(point);
    }

    return Widget::cursor(point);
}

const std::wstring* View::tooltipAt(Point point) const {
    if (!visible() || disabled() || !hitTest(point)) {
        return nullptr;
    }
    for (auto it = children_.rbegin(); it != children_.rend(); ++it) {
        const auto& child = *it;
        if (!child || !child->visible() || !child->hitTest(point)) {
            continue;
        }
        if (const auto* text = child->tooltipAt(point)) {
            return text;
        }
        // An open overlay (popup, select menu) owns its pointer region;
        // ancestors' tooltips must not appear on top of it.
        if (child->paintsAboveSiblings()) {
            return nullptr;
        }
    }
    return Widget::tooltipAt(point);
}

void View::setFocusVisible(bool visible) {
    Widget::setFocusVisible(visible);
    if (focusedChild_) {
        focusedChild_->setFocusVisible(visible);
    }
}

bool View::tickAnimations(double nowMs) {
    bool running = false;
    for (const auto& child : children_) {
        if (child->visible()) {
            running = child->tickAnimations(nowMs) || running;
        }
    }
    return running;
}

void View::layoutChildren() {}

bool View::hasInteractionState() const {
    return pressedChild_ != nullptr || hoveredChild_ != nullptr || focusedChild_ != nullptr || focused();
}

void View::resetInteractionState() {
    pressedChild_ = nullptr;
    hoveredChild_ = nullptr;
    for (const auto& child : children_) {
        child->clearInteractionState();
    }
}

Widget* View::focusedChild() const {
    return focusedChild_;
}

void View::focusChild(Widget* child, bool focusVisible) {
    if (focusedChild_ == child) {
        if (focusedChild_) {
            focusedChild_->setFocusVisible(focusVisible);
        }
        return;
    }

    if (focusedChild_) {
        focusedChild_->onFocusChanged(false);
    }

    focusedChild_ = child;

    if (focusedChild_) {
        focusedChild_->onFocusChanged(true);
        focusedChild_->setFocusVisible(focusVisible);
    }
}

bool View::hitTest(Point point) const {
    if (Widget::hitTest(point)) {
        return true;
    }

    // Popup-like descendants may intentionally paint outside an intermediate
    // container. Surface their hit region through every ancestor so pointer
    // dispatch follows the same elevated subtree that painting uses.
    return std::any_of(children_.begin(), children_.end(), [point](const auto& child) {
        return child->visible() && child->paintsAboveSiblings() && child->hitTest(point);
    });
}

bool View::paintsAboveSiblings() const {
    return std::any_of(children_.begin(), children_.end(), [](const auto& child) {
        return child->visible() && child->paintsAboveSiblings();
    });
}

bool View::isChildInteractive(const Widget* child) {
    return child && child->visible() && !child->disabled();
}

Widget* View::hitTestChild(Point point) const {
    for (auto it = children_.rbegin(); it != children_.rend(); ++it) {
        Widget* child = it->get();
        if (child->visible() && child->paintsAboveSiblings() && child->hitTest(point)) {
            return child;
        }
    }

    for (auto it = children_.rbegin(); it != children_.rend(); ++it) {
        Widget* child = it->get();
        if (child->visible() && !child->paintsAboveSiblings() && child->hitTest(point)) {
            return child;
        }
    }

    return nullptr;
}

bool View::clearHoveredChildExcept(Widget* child) {
    if (!hoveredChild_ || hoveredChild_ == child) {
        return false;
    }

    if (isChildInteractive(hoveredChild_)) {
        // An elevated subtree owns a popup/light-dismiss surface. Its anchor
        // and popup can cross intermediate layout boundaries, which may make
        // an ancestor's immediate hover child change while the pointer is
        // still inside that same logical interaction. Let the elevated
        // control process the move/outside click instead of force-resetting
        // the subtree and closing it before mouse-down is dispatched.
        if (hoveredChild_->paintsAboveSiblings()) {
            return false;
        }
        return hoveredChild_->clearInteractionState();
    }

    return false;
}

std::vector<Widget*> View::focusableChildren() const {
    std::vector<Widget*> result;
    for (const auto& child : children_) {
        if (child->visible() && !child->disabled() && child->tabStop() && child->isFocusable()) {
            result.push_back(child.get());
        }
    }
    return result;
}

} // namespace oneui
