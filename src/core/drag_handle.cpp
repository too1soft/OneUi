#include "oneui/controls/drag_handle.h"
#include "oneui/canvas.h"
#include "oneui/style_sheet.h"
#include <cmath>
#include <unordered_map>
#include <unordered_set>
namespace oneui {
namespace {
// Out-of-line extension preserves the frozen DragHandle object layout.
thread_local std::unordered_map<const DragHandle*,std::function<void(const MouseEvent&)>> activations;
thread_local std::unordered_set<const DragHandle*> hoveredHandles;
void activate(const DragHandle* owner,const MouseEvent& event) {
    auto found=activations.find(owner);
    if(found!=activations.end()) {auto callback=found->second;callback(event);}
}
}
DragHandle::~DragHandle(){activations.erase(this);hoveredHandles.erase(this);}
void DragHandle::setOnActivated(std::function<void(const MouseEvent&)> callback) {
    if(callback)activations[this]=std::move(callback);else activations.erase(this);
}
void DragHandle::paint(Canvas& canvas) {
    if(!dragging_ && interactive() && hoveredHandles.count(this)>0 && activations.find(this)!=activations.end()) {
        if(auto sheet=styleScope()) {
            const StyleBox box=sheet->resolve(StyleNode{"drag-handle", {}, StyleStateHover});
            if(box.background.color && box.background.color->a>0) {
                canvas.fillRect(frame(), *box.background.color, box.radius.value_or(0.0f));
            }
        }
    }
    View::paint(canvas);
}
CursorKind DragHandle::cursor(Point point) const {
    if(!interactive()||!contains(point))return CursorKind::Default;
    if(dragging_)return CursorKind::Grab;
    const auto child=View::cursor(point);
    if(child!=CursorKind::Default)return child;
    return (activations.find(this)!=activations.end()||static_cast<bool>(callback_))
        ? CursorKind::Pointer : CursorKind::Default;
}
bool DragHandle::onMouseDown(const MouseEvent& event) {
    if(!interactive())return false;
    if(View::onMouseDown(event))return true;
    if(event.button==MouseButton::Right){activate(this,event);return true;}
    if(event.button!=MouseButton::Left)return false;
    start_=point_=event.position;armed_=true;return true;
}
bool DragHandle::onMouseMove(const MouseEvent& event) {
    if(!armed_) {
        const bool childChanged=View::onMouseMove(event);
        const bool nextHover=interactive() && contains(event.position) &&
            activations.find(this)!=activations.end() &&
            View::cursor(event.position)==CursorKind::Default;
        const bool wasHover=hoveredHandles.count(this)>0;
        if(nextHover!=wasHover) {
            if(nextHover)hoveredHandles.insert(this);else hoveredHandles.erase(this);
            invalidate();
            return true;
        }
        return childChanged;
    }
    point_=event.position;
    if(!dragging_ && std::hypot(point_.x-start_.x,point_.y-start_.y)>=threshold) {
        dragging_=true;hoveredHandles.erase(this);if(callback_)callback_(0,point_);
    }
    if(dragging_ && callback_)callback_(1,point_);
    return true;
}
bool DragHandle::onMouseUp(const MouseEvent& event) {
    if(!armed_)return View::onMouseUp(event);
    auto dragging=dragging_;armed_=dragging_=false;
    if(dragging && callback_)callback_(2,event.position);
    if(!dragging)activate(this,event);
    return true;
}
bool DragHandle::onKeyDown(const KeyEvent& event) {
    if(armed_ && event.pressed && event.key==Key::Escape){resetInteractionState();return true;}
    if(!armed_ && event.pressed && (event.key==Key::Enter||event.key==Key::Space)) {
        auto r=frame();activate(this,{{r.x,r.y},MouseButton::Left,false,false,false,1});return true;
    }
    return View::onKeyDown(event);
}
bool DragHandle::hasInteractionState() const {
    return armed_ || hoveredHandles.count(this)>0 || View::hasInteractionState();
}
void DragHandle::resetInteractionState() {
    auto dragging=dragging_;const bool wasHover=hoveredHandles.erase(this)>0;
    armed_=dragging_=false;View::resetInteractionState();
    if(wasHover)invalidate();
    if(dragging && callback_)callback_(3,point_);
}
} // namespace oneui
