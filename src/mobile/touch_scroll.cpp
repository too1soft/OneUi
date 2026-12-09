#include "touch_scroll.h"
#include "oneui/layout/overlay_host.h"
#include <algorithm>
#include <cmath>
namespace oneui::mobile {
namespace {
std::shared_ptr<ScrollView> findScroll(const std::shared_ptr<Widget> &widget, Point point) {
    if (!widget || !widget->visible() || widget->disabled() || !widget->hitTest(point)) return {};
    if(auto host=std::dynamic_pointer_cast<OverlayHost>(widget)){
        std::vector<const OverlayEntry*> order;
        for(auto i=host->overlays().rbegin();i!=host->overlays().rend();++i)
            if(i->child&&i->child->visible()&&!i->child->disabled())order.push_back(&*i);
        std::stable_sort(order.begin(),order.end(),[](const auto *a,const auto *b){return a->layer>b->layer;});
        for(const auto *entry:order){
            if(entry->child->hitTest(point))return findScroll(entry->child,point);
            if(entry->blocksOutsidePointer)return {};
        }
        return findScroll(host->content(),point);
    }
    if (auto view = std::dynamic_pointer_cast<View>(widget)) {
        for (auto i = view->children().rbegin(); i != view->children().rend(); ++i)
            if (auto scroll = findScroll(*i, point)) return scroll;
    }
    auto scroll = std::dynamic_pointer_cast<ScrollView>(widget);
    return scroll && scroll->maxScrollOffset() > 0 ? scroll : nullptr;
}
} // namespace
void TouchScroll::reset() {
    if (dragging_) {
        if (auto target = target_.lock()) {
            target->setTouchScrollActive(false);
        }
    }
    target_.reset();
    dragging_ = horizontal_ = stoppedFling_ = false;
    sampleCount_ = sampleHead_ = 0;
}

void TouchScroll::recordSample(float y, uint64_t timeNs) {
    samples_[sampleHead_] = Sample{y, timeNs};
    sampleHead_ = (sampleHead_ + 1) % samples_.size();
    if (sampleCount_ < samples_.size()) {
        ++sampleCount_;
    }
}

float TouchScroll::computeVelocity(uint64_t upTimeNs) const {
    if (sampleCount_ < 2) {
        return 0.0f;
    }
    const std::size_t newestIdx = (sampleHead_ + samples_.size() - 1) % samples_.size();
    const Sample newest = samples_[newestIdx];
    // If finger paused for more than 80ms before lifting, treat as zero velocity.
    if (upTimeNs > newest.timeNs && (upTimeNs - newest.timeNs) > 80'000'000ULL) {
        return 0.0f;
    }
    Sample oldest = newest;
    for (std::size_t i = 1; i < sampleCount_; ++i) {
        const std::size_t idx = (sampleHead_ + samples_.size() - 1 - i) % samples_.size();
        const Sample candidate = samples_[idx];
        if (newest.timeNs > candidate.timeNs && (newest.timeNs - candidate.timeNs) <= 110'000'000ULL) {
            oldest = candidate;
        } else {
            break;
        }
    }
    if (newest.timeNs <= oldest.timeNs) {
        return 0.0f;
    }
    const double dtSec = static_cast<double>(newest.timeNs - oldest.timeNs) / 1e9;
    if (dtSec < 0.004) {
        return 0.0f;
    }
    return static_cast<float>((newest.y - oldest.y) / dtSec);
}

bool TouchScroll::dispatch(const std::shared_ptr<Widget> &root, const OneUiMobilePointerV1 &event) {
    if (event.phase == ONEUI_MOBILE_CANCEL) {
        if (event.id == -1 || event.primary) reset();
        return false;
    }
    if (!event.primary || event.kind != ONEUI_MOBILE_TOUCH) return false;
    if (event.phase == ONEUI_MOBILE_DOWN) {
        reset();
        start_ = {event.x, event.y};
        recordSample(event.y, event.time_ns);
        auto target = findScroll(root, start_);
        target_ = target;
        if (target) {
            if (target->isFlinging()) {
                target->stopFling();
                stoppedFling_ = true;
                root->clearInteractionState();
            }
            offset_ = target->scrollOffset();
        }
        return stoppedFling_;
    }
    auto target = target_.lock();
    if (!target) return false;
    if (event.phase == ONEUI_MOBILE_MOVE && !horizontal_) {
        recordSample(event.y, event.time_ns);
        const float dx = event.x - start_.x, dy = event.y - start_.y;
        if (!dragging_ && std::hypot(dx, dy) >= 8) {
            horizontal_ = std::fabs(dx) >= std::fabs(dy);
            if (!horizontal_) {
                dragging_ = true;
                stoppedFling_ = false;
                target->stopFling();
                target->setTouchScrollActive(true);
                root->clearInteractionState(); // Cancel a press without generating a click.
            }
        }
        if (dragging_) target->setScrollOffset(offset_ - dy);
        return dragging_ || stoppedFling_;
    }
    if (event.phase == ONEUI_MOBILE_UP) {
        const bool wasDragging = dragging_;
        const bool wasStopped = stoppedFling_;
        float flingVelocity = 0.0f;
        if (wasDragging) {
            const float vy = computeVelocity(event.time_ns);
            if (std::fabs(vy) >= 110.0f) {
                flingVelocity = -vy;
            }
        }
        reset();
        if (wasDragging && std::fabs(flingVelocity) >= 110.0f) {
            target->startFling(flingVelocity);
        }
        return wasDragging || wasStopped;
    }
    return dragging_ || stoppedFling_;
}
} // namespace oneui::mobile
