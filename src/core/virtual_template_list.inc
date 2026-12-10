#include "oneui/layout/virtual_template_list.h"
#include "internal/scroll_trace.h"
#include "internal/virtual_row_paint.h"
#include <limits>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace oneui {
void VirtualTemplateList::setFactory(Factory factory, Retire retire) {
    if (!mounted_.empty()) throw std::logic_error("Factory replacement requires an empty list");
    factory_ = std::move(factory);
    retire_ = std::move(retire);
}
void VirtualTemplateList::positions() {
    tops_.assign(keys_.size() + 1, 0);
    for (size_t i = 0; i < keys_.size(); ++i) {
        const auto h = heights_.find(keys_[i]);
        const float height = tableViewport_ && !tableHeights_.empty()
            ? tableHeights_[i] : (h == heights_.end() ? estimate_ : h->second);
        tops_[i + 1] = tops_[i] + height;
    }
}
size_t VirtualTemplateList::indexAt(float offset) const {
    if (keys_.empty()) return 0;
    return std::min(keys_.size() - 1, size_t(std::upper_bound(tops_.begin(), tops_.end(), offset) - tops_.begin() - 1));
}
float VirtualTemplateList::maxScrollOffset() const {
    return std::max(0.0f, tops_.back() - std::max(0.0f, frame().height));
}
VirtualTemplateList::Anchor VirtualTemplateList::anchor() const {
    if (keys_.empty()) return {{}, 0, following_ && !dragging_ && !pinRequestedKey_};
    const auto i = indexAt(offset_);
    return {keys_[i], offset_ - tops_[i],
            !dragging_ && !pinRequestedKey_ && following_ && offset_ >= std::max(0.0f, tops_.back() - height_) - 1};
}
void VirtualTemplateList::restore(const Anchor& a) {
    if (a.end) offset_ = maxScrollOffset();
    else {
        auto i = std::find(keys_.begin(), keys_.end(), a.key);
        if (i != keys_.end()) offset_ = tops_[size_t(i - keys_.begin())] + a.inset;
    }
    offset_ = std::clamp(offset_, 0.0f, maxScrollOffset());
}
void VirtualTemplateList::setKeys(std::vector<std::string> keys, bool refreshNow) {
    setTableRows(std::move(keys), {}, refreshNow);
}
void VirtualTemplateList::setTableRows(std::vector<std::string> keys, std::vector<float> heights, bool refreshNow) {
    if ((!heights.empty() && heights.size() != keys.size()) ||
        std::any_of(heights.begin(), heights.end(), [](float h) { return !std::isfinite(h) || h < 0.0f; }))
        throw std::invalid_argument("Invalid virtual table row heights");
    if (!heights.empty() && keys == keys_ && heights == tableHeights_) {
        if (refreshNow) refresh();
        return;
    }
    std::set<std::string> unique;
    for (const auto& key : keys)
        if (key.empty() || !unique.insert(key).second) throw std::invalid_argument("Empty or duplicate virtual key");
    const auto a = anchor();
    keys_ = std::move(keys);
    tableHeights_ = std::move(heights);
    tableLayoutPending_ = true;
    for (auto it = heights_.begin(); it != heights_.end();)
        if (!unique.count(it->first)) it = heights_.erase(it); else ++it;
    positions();
    restore(a);
    if (refreshNow) refresh();
}
void VirtualTemplateList::setEstimatedHeight(float height) {
    if (!std::isfinite(height) || height < 16) throw std::invalid_argument("Virtual row estimate must be >= 16");
    auto a = anchor();
    estimate_ = height;
    tableLayoutPending_ = true;
    positions();
    restore(a);
    refresh();
}
void VirtualTemplateList::setOverscan(size_t rows) {
    overscan_ = std::min(size_t(16), rows);
    tableLayoutPending_ = true;
    refresh();
}
void VirtualTemplateList::setFollowEnd(bool enabled) { following_ = enabled; }
void VirtualTemplateList::setScrollOffset(float offset) {
    if (!std::isfinite(offset)) throw std::invalid_argument("Invalid virtual scroll offset");
    offset_ = std::clamp(offset, 0.0f, maxScrollOffset());
    refresh();
}
bool VirtualTemplateList::scrollToKey(const std::string& key) {
    const auto match = std::find(keys_.begin(), keys_.end(), key);
    if (match == keys_.end()) return false;
    const size_t index = static_cast<size_t>(match - keys_.begin());
    positions();
    pinRequestedKey_ = true;
    struct ResetPin { bool& flag; ~ResetPin() { flag = false; } } reset{pinRequestedKey_};
    offset_ = std::clamp(tops_[index], 0.0f, maxScrollOffset());
    refresh();
    // Re-clamp once newly mounted rows around the target are measured.
    offset_ = std::clamp(tops_[index], 0.0f, maxScrollOffset());
    refresh();
    return true;
}
void VirtualTemplateList::scrollToEnd() {
    positions();
    offset_ = maxScrollOffset();
    refresh();
    offset_ = maxScrollOffset();
    refresh();
}
void VirtualTemplateList::refresh() { layoutChildren(); invalidate(); }
void VirtualTemplateList::invalidateKey(const std::string& key) {
    auto row = mounted_.find(key);
    if (row == mounted_.end()) return;
    std::vector<std::shared_ptr<Widget>> next;
    for (const auto& child : children()) if (child != row->second.widget) next.push_back(child);
    reconcileChildren(std::move(next));
    mounted_.erase(row);
    tableLayoutPending_ = true;
    if (retire_) retire_(key);
}
Rect VirtualTemplateList::rowFrame(const std::string& key) const {
    auto row = mounted_.find(key);
    return row == mounted_.end() ? Rect{} : row->second.widget->frame();
}
void VirtualTemplateList::layoutChildren() {
    if (layingOut_ || !factory_) return;
    layingOut_ = true;
    struct Reset { bool& value; ~Reset() { value = false; } } reset{layingOut_};
    if (tableViewport_) {
        layoutTableRows();
        return;
    }
    auto a = anchor();
    const auto viewport = frame();
    height_ = viewport.height;
    if (width_ != viewport.width) {
        width_ = viewport.width;
        heights_.clear();
        positions();
        restore(a);
    }
    // Re-measure retained rows first. Streaming only changes the last row's
    // measure revision; stable rows keep the same widget and focus chain.
    auto measure = [&](const std::string& key, Row& row) {
        const auto size = row.widget->measure({std::max(0.0f, width_ - 12), std::numeric_limits<float>::infinity()});
        row.height = std::isfinite(size.height) ? std::max({16.0f, size.height, row.widget->preferredSize().height}) : estimate_;
        heights_[key] = row.height;
    };
    for (auto& [key, row] : mounted_) measure(key, row);
    positions();
    restore(a);
    // A bounded stabilization pass fills the viewport when estimates were too
    // large. The 16px minimum bounds mount count independently of data length.
    const size_t budget = size_t(std::max(0.0f, viewport.height) / 16) + 2 * overscan_ + 3;
    for (size_t pass = 0; pass < budget && !keys_.empty() && viewport.height > 0 && width_ > 0; ++pass) {
        size_t first = indexAt(offset_), last = indexAt(offset_ + viewport.height);
        first = first > overscan_ ? first - overscan_ : 0;
        last = std::min(keys_.size() - 1, last + overscan_);
        bool added = false;
        for (size_t i = first; i <= last; ++i) if (!mounted_.count(keys_[i])) {
            measure(keys_[i], mountRow(i));
            added = true;
        }
        positions();
        restore(a);
        if (!added) break;
    }
    std::set<std::string> keep;
    if (!keys_.empty() && viewport.height > 0 && width_ > 0) {
        size_t first = indexAt(offset_), last = indexAt(offset_ + viewport.height);
        first = first > overscan_ ? first - overscan_ : 0;
        last = std::min(keys_.size() - 1, last + overscan_);
        for (size_t i = first; i <= last; ++i) keep.insert(keys_[i]);
    }
    publishRows(std::move(keep), {viewport.x, viewport.y, std::max(0.0f, width_ - 12), viewport.height}, offset_);
    if (internal::scrollTraceEnabled() && !this->children().empty()) {
        const Rect first = this->children().front()->frame();
        internal::writeScrollTrace(internal::ScrollTraceEvent{
            "virtual_template", "layout", reinterpret_cast<std::uintptr_t>(this),
            viewport.height, offset_, tops_.back(), double(mounted_.size()), width_,
            maxScrollOffset(), 0.0, first.y, first.height});
    }
}
VirtualTemplateList::Row& VirtualTemplateList::mountRow(size_t index) {
    auto widget = factory_(index, keys_[index]);
    if (!widget) throw std::runtime_error("Virtual row factory returned null");
    return mounted_.emplace(keys_[index], Row{std::move(widget), 0}).first->second;
}
void VirtualTemplateList::publishRows(std::set<std::string> keep, Rect content, float offset) {
    for (const auto& [key, row] : mounted_) {
        if (row.widget.get() != focusedChild() &&
            (!tableViewport_ || row.widget.get() != pressedChild())) continue;
        const auto match = std::find(keys_.begin(), keys_.end(), key);
        if (match == keys_.end()) continue;
        const auto index = static_cast<size_t>(match - keys_.begin());
        if (!tableViewport_ || tops_[index + 1] > tops_[index]) keep.insert(key);
    }
    std::vector<std::shared_ptr<Widget>> children;
    std::vector<std::string> removed;
    for (size_t i = 0; i < keys_.size(); ++i) {
        auto row = mounted_.find(keys_[i]);
        if (row != mounted_.end() && keep.count(keys_[i])) {
            row->second.widget->setFrame({content.x, content.y + tops_[i] - offset,
                                          content.width, tops_[i + 1] - tops_[i]});
            children.push_back(row->second.widget);
        }
    }
    for (const auto& [key, row] : mounted_) if (!keep.count(key)) removed.push_back(key);
    {
        using Paint = internal::VirtualRowPaint;
        const Widget* covered = tableViewport_ && Paint::layoutForPaint == this &&
            (removed.empty() || Paint::resizeOverlay)
            ? this : nullptr;
        const Paint::Scope<const Widget*> publication(Paint::publishingRows, covered);
        reconcileChildren(std::move(children));
    }
    for (const auto& key : removed) { mounted_.erase(key); if (retire_) retire_(key); }
}
Rect VirtualTemplateList::scrollbarHitRect() const {
    const auto f = frame();
    if (tableViewport_ || maxScrollOffset() <= 0.0f || f.height <= 0.0f) return {};
    constexpr float hitWidth = 12.0f;
    return {f.x + f.width - hitWidth, f.y, hitWidth, f.height};
}
Rect VirtualTemplateList::thumb() const {
    const auto f = frame();
    if (maxScrollOffset() <= 0.0f || f.height <= 0.0f) return {};
    constexpr float inset = 4.0f;
    const float trackHeight = std::max(0.0f, f.height - inset * 2.0f);
    if (trackHeight <= 0.0f) return {};
    const float h = std::min(trackHeight, std::max(28.0f, trackHeight * f.height / tops_.back()));
    const float w = (dragging_ || scrollbarHovered_) ? 8.0f : 6.0f;
    const float x = f.x + f.width - w - 2.0f;
    const float y = f.y + inset + (trackHeight - h) * offset_ / maxScrollOffset();
    return {x, y, w, h};
}
void VirtualTemplateList::dragThumbToY(float y) {
    const auto f = frame();
    const auto t = thumb();
    constexpr float inset = 4.0f;
    const float travel = std::max(0.0f, (f.height - inset * 2.0f) - t.height);
    const float maxOffset = maxScrollOffset();
    if (travel <= 0.001f || maxOffset <= 0.001f) return;
    const float desiredTop = y - dragGrabOffset_;
    const float ratio = std::clamp((desiredTop - (f.y + inset)) / travel, 0.0f, 1.0f);
    setScrollOffset(ratio * maxOffset);
}
void VirtualTemplateList::paint(Canvas& canvas) {
    if (tableViewport_) {
        View::paint(canvas);
        return;
    }
    layoutChildren();
    canvas.save();
    canvas.clipRect(frame());
    View::paint(canvas);
    canvas.restore();
    const auto t = thumb();
    if (t.height > 0.0f) {
        if (dragging_ || scrollbarHovered_) {
            const auto f = frame();
            Color track = theme().textMuted;
            track.a = 36;
            canvas.fillRect({f.x + f.width - 10.0f, f.y + 4.0f, 8.0f, std::max(0.0f, f.height - 8.0f)}, track, 4.0f);
        }
        Color color = dragging_ ? theme().primary : (scrollbarHovered_ ? theme().text : theme().textMuted);
        if (!dragging_ && !scrollbarHovered_) color.a = 175;
        canvas.fillRect(t, color, t.width * 0.5f);
    }
}
bool VirtualTemplateList::onMouseWheel(const MouseWheelEvent& event) {
    if (tableViewport_) return View::onMouseWheel(event);
    if (!interactive() || !hitTest(event.position)) return false;
    if (View::onMouseWheel(event)) return true;
    const float old = offset_;
    setScrollOffset(offset_ - event.deltaY * 48);
    return old != offset_;
}
bool VirtualTemplateList::onMouseDown(const MouseEvent& event) {
    if (tableViewport_) return View::onMouseDown(event);
    if (!interactive() || !hitTest(event.position)) return false;
    if (event.button == MouseButton::Left && scrollbarHitRect().contains(event.position)) {
        const auto t = thumb();
        dragging_ = true;
        scrollbarHovered_ = true;
        dragY_ = event.position.y;
        dragOffset_ = offset_;
        if (event.position.y >= t.y && event.position.y <= t.y + t.height) {
            dragGrabOffset_ = event.position.y - t.y;
            invalidate();
        } else {
            // Clicking the track jumps the thumb center directly to the cursor and begins dragging.
            dragGrabOffset_ = t.height * 0.5f;
            dragThumbToY(event.position.y);
        }
        return true;
    }
    return View::onMouseDown(event);
}
bool VirtualTemplateList::onMouseMove(const MouseEvent& event) {
    if (tableViewport_) return View::onMouseMove(event);
    if (!interactive()) {
        if (dragging_ || scrollbarHovered_) {
            dragging_ = false;
            scrollbarHovered_ = false;
            invalidate();
        }
        return false;
    }
    if (dragging_) {
        dragThumbToY(event.position.y);
        return true;
    }
    const bool overScrollbar = scrollbarHitRect().contains(event.position);
    if (overScrollbar != scrollbarHovered_) {
        scrollbarHovered_ = overScrollbar;
        invalidate();
    }
    if (overScrollbar) {
        return true;
    }
    return View::onMouseMove(event);
}
bool VirtualTemplateList::onMouseUp(const MouseEvent& event) {
    if (tableViewport_) return View::onMouseUp(event);
    if (dragging_) {
        dragging_ = false;
        scrollbarHovered_ = scrollbarHitRect().contains(event.position);
        invalidate();
        return true;
    }
    return View::onMouseUp(event);
}
CursorKind VirtualTemplateList::cursor(Point point) const {
    if (!tableViewport_ && (dragging_ || scrollbarHitRect().contains(point))) {
        return CursorKind::Default;
    }
    return View::cursor(point);
}
void VirtualTemplateList::resetInteractionState() {
    View::resetInteractionState();
    if (dragging_ || scrollbarHovered_) {
        dragging_ = false;
        scrollbarHovered_ = false;
        invalidate();
    }
}
bool VirtualTemplateList::onKeyDown(const KeyEvent& event) {
    if (tableViewport_) return onTableKeyDown(event);
    if (View::onKeyDown(event)) return true;
    if (!interactive()) return false;
    if (event.key == Key::PageDown) setScrollOffset(offset_ + frame().height);
    else if (event.key == Key::PageUp) setScrollOffset(offset_ - frame().height);
    else if (event.key == Key::Home) setScrollOffset(0);
    else if (event.key == Key::End) setScrollOffset(maxScrollOffset());
    else return false;
    return true;
}
} // namespace oneui

#include "virtual_template_table.inc"
