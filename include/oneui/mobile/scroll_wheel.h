#pragma once
#include <cmath>
#include <oneui/mobile/presentation.h>
#include <oneui/mobile/scroll_gesture.h>
namespace oneui::mobile {
class ScrollWheelPad final : public Widget {
  public:
    ScrollWheelPad(ControlPalette palette,std::function<void(float)> delta,bool horizontal=false):palette_(palette),gesture_(std::move(delta)),horizontal_(horizontal){
        setAccessibleName(horizontal?L"滑动横向滚轮":L"滑动滚轮");setPreferredSize(horizontal?Size{72,64}:Size{64,72});
    }
    void paint(Canvas &canvas) override{
        auto r=frame();canvas.fillRect(r,pressed_?palette_.pressed:palette_.page,28);
        for(int i=-2;i<=2;++i){float y=r.y+r.height/2+i*6;canvas.drawLine({r.x+r.width/2-9,y},{r.x+r.width/2+9,y},palette_.secondary,i==0?2.f:1.f);}
    }
    bool onMouseDown(const MouseEvent &event) override{if(disabled()||event.button!=MouseButton::Left||!frame().contains(event.position))return false;pressed_=true;gesture_.begin(horizontal_?event.position.x:event.position.y);invalidate();return true;}
    bool onMouseMove(const MouseEvent &event) override{if(!pressed_||disabled())return false;gesture_.move(horizontal_?event.position.x:event.position.y);return true;}
    bool onMouseUp(const MouseEvent &) override{bool old=pressed_;resetInteractionState();return old;}
  protected:
    bool hasInteractionState() const override{return pressed_;}
    void resetInteractionState() override{pressed_=false;gesture_.cancel();invalidate();}
  private:
    ControlPalette palette_;ScrollGesture gesture_;bool horizontal_,pressed_=false;
};
inline std::shared_ptr<Stack> scrollWheel(ControlPalette palette,std::function<void(float)> delta,bool enabled,bool horizontal=false){
    auto body=std::make_shared<Stack>(horizontal?StackDirection::Row:StackDirection::Column);body->setPadding({4,4,4,4});body->setGap(4);
    StyleBox box;box.background.color=palette.surface;box.borderWidth=0;box.radius=28;
    box.shadows.push_back(StyleShadow{Color{0,0,0,42},Point{0,8},24,0,false});body->setStyleBox(box);
    auto up=actionButton(L"",[delta]{delta(120);},palette,ActionKind::Text);up->setAccessibleName(horizontal?L"向左滚动":L"向上滚动");up->setIcon(horizontal?IconSymbol::ChevronLeft:IconSymbol::ChevronUp);up->setPreferredSize(horizontal?Size{48,64}:Size{64,48});up->setDisabled(!enabled);body->add(up);
    auto pad=std::make_shared<ScrollWheelPad>(palette,delta,horizontal);pad->setDisabled(!enabled);body->add(pad);
    auto down=actionButton(L"",[delta]{delta(-120);},palette,ActionKind::Text);down->setAccessibleName(horizontal?L"向右滚动":L"向下滚动");down->setIcon(horizontal?IconSymbol::ChevronRight:IconSymbol::ChevronDown);down->setPreferredSize(horizontal?Size{48,64}:Size{64,48});down->setDisabled(!enabled);body->add(down);
    body->setPreferredSize(horizontal?Size{184,72}:Size{72,184});return body;
}

/// Circular continuous jog-wheel for mobile remote scrolling.
/// Outer ring: rotate clockwise / counter-clockwise continuously without lifting.
/// Center hub: tap to switch vertical / horizontal axis; drag to reposition.
class RotaryScrollWheel final : public Widget {
  public:
    static constexpr float kDiameter = 118.0f;
    static constexpr float kOuterRadius = 54.0f;
    static constexpr float kHubRadius = 23.0f;
    static constexpr float kRadiansPerNotch = 0.28f;

    RotaryScrollWheel(std::function<void(float)> onScroll,
                      bool horizontal = false,
                      std::function<void()> onToggleAxis = {},
                      std::function<void(float, float)> onDragMove = {})
        : onScroll_(std::move(onScroll)),
          onToggleAxis_(std::move(onToggleAxis)),
          onDragMove_(std::move(onDragMove)),
          horizontal_(horizontal) {
        setPreferredSize({kDiameter, kDiameter});
        setAccessibleRole(AccessibilityRole::Button);
        setAccessibleName(horizontal ? L"旋转横向滚轮" : L"旋转滚轮");
    }

    void setHorizontal(bool value) {
        if (horizontal_ == value) return;
        horizontal_ = value;
        setAccessibleName(horizontal_ ? L"旋转横向滚轮" : L"旋转滚轮");
        invalidate();
    }

    bool hitTest(Point point) const override {
        if (!visible()) return false;
        const Rect r = frame();
        const float cx = r.x + r.width * 0.5f;
        const float cy = r.y + r.height * 0.5f;
        return std::hypot(point.x - cx, point.y - cy) <= kOuterRadius + 4.0f;
    }

    void paint(Canvas &canvas) override {
        constexpr float kPi = 3.14159265358979323846f;
        constexpr float kTwoPi = kPi * 2.0f;
        const Rect r = frame();
        const float cx = r.x + r.width * 0.5f;
        const float cy = r.y + r.height * 0.5f;
        const Rect outerRect{cx - kOuterRadius, cy - kOuterRadius, kOuterRadius * 2.0f, kOuterRadius * 2.0f};
        const bool rotating = mode_ == Mode::Rotate;
        const bool hubActive = mode_ == Mode::Hub;
        const Color accent = horizontal_ ? Color{96, 165, 250} : Color{34, 197, 94};
        const uint8_t alphaMul = disabled() ? 135 : 255;

        canvas.drawBoxShadow(outerRect, BoxShadow{Color{0, 0, 0, 96}, Point{0.0f, 6.0f}, 20.0f, 0.0f}, kOuterRadius);
        canvas.fillEllipse(outerRect, Color{20, 22, 28, static_cast<uint8_t>((224 * alphaMul) / 255)});
        canvas.strokeEllipse(outerRect,
                             rotating ? Color{accent.r, accent.g, accent.b, 185} : Color{255, 255, 255, 44},
                             rotating ? 1.75f : 1.0f);

        const float rTrack = (kOuterRadius + kHubRadius) * 0.5f;
        const Rect trackRect{cx - rTrack, cy - rTrack, rTrack * 2.0f, rTrack * 2.0f};
        canvas.strokeEllipse(trackRect, Color{255, 255, 255, rotating ? uint8_t(30) : uint8_t(16)}, 1.0f);

        // 24 rotating knurled ticks around the ring
        constexpr int kTicks = 24;
        for (int i = 0; i < kTicks; ++i) {
            const float a = dialAngle_ + (kTwoPi * static_cast<float>(i)) / static_cast<float>(kTicks);
            const bool major = (i % 6) == 0;
            const float r0 = major ? (kOuterRadius - 12.5f) : (kOuterRadius - 9.5f);
            const float r1 = kOuterRadius - 4.5f;
            const float ca = std::cos(a);
            const float sa = std::sin(a);
            const Color tickColor = major
                ? (rotating ? Color{accent.r, accent.g, accent.b, 215} : Color{255, 255, 255, 165})
                : Color{255, 255, 255, rotating ? uint8_t(108) : uint8_t(72)};
            canvas.drawLine({cx + ca * r0, cy + sa * r0}, {cx + ca * r1, cy + sa * r1}, tickColor, major ? 1.8f : 1.15f);
        }

        // Thumb indicator knob on the ring
        const float knobAngle = rotating ? fingerAngle_ : (dialAngle_ - kPi * 0.5f);
        const float kx = cx + std::cos(knobAngle) * rTrack;
        const float ky = cy + std::sin(knobAngle) * rTrack;
        if (rotating) {
            const float haloR = 11.0f;
            canvas.fillEllipse({kx - haloR, ky - haloR, haloR * 2.0f, haloR * 2.0f},
                               Color{accent.r, accent.g, accent.b, 68});
        }
        const float dotR = rotating ? 5.2f : 4.2f;
        canvas.fillEllipse({kx - dotR, ky - dotR, dotR * 2.0f, dotR * 2.0f},
                           rotating ? accent : Color{240, 244, 248, 225});

        // Center hub (tap to toggle vertical/horizontal, drag to move)
        const Rect hubRect{cx - kHubRadius, cy - kHubRadius, kHubRadius * 2.0f, kHubRadius * 2.0f};
        canvas.fillEllipse(hubRect, hubActive ? Color{56, 62, 74, 245} : Color{34, 38, 46, 240});
        canvas.strokeEllipse(hubRect, hubActive ? Color{accent.r, accent.g, accent.b, 175} : Color{255, 255, 255, 38}, 1.0f);

        const Color hubInk = disabled() ? Color{150, 156, 168} : Color{242, 245, 248};
        if (horizontal_) {
            // Left / right arrows above label
            const float ay = cy - 6.0f;
            canvas.drawLine({cx - 8.0f, ay}, {cx + 8.0f, ay}, accent, 1.5f);
            canvas.drawLine({cx - 8.0f, ay}, {cx - 4.5f, ay - 3.2f}, accent, 1.5f);
            canvas.drawLine({cx - 8.0f, ay}, {cx - 4.5f, ay + 3.2f}, accent, 1.5f);
            canvas.drawLine({cx + 8.0f, ay}, {cx + 4.5f, ay - 3.2f}, accent, 1.5f);
            canvas.drawLine({cx + 8.0f, ay}, {cx + 4.5f, ay + 3.2f}, accent, 1.5f);
        } else {
            // Up / down arrows above label
            const float ay = cy - 7.0f;
            canvas.drawLine({cx, ay - 5.5f}, {cx, ay + 5.5f}, accent, 1.5f);
            canvas.drawLine({cx, ay - 5.5f}, {cx - 3.2f, ay - 2.2f}, accent, 1.5f);
            canvas.drawLine({cx, ay - 5.5f}, {cx + 3.2f, ay - 2.2f}, accent, 1.5f);
            canvas.drawLine({cx, ay + 5.5f}, {cx - 3.2f, ay + 2.2f}, accent, 1.5f);
            canvas.drawLine({cx, ay + 5.5f}, {cx + 3.2f, ay + 2.2f}, accent, 1.5f);
        }
        canvas.drawTextStyled(horizontal_ ? L"横向" : L"纵向",
                              {cx - kHubRadius, cy + 2.0f, kHubRadius * 2.0f, 15.0f},
                              hubInk, 10.5f, TextAlign::Center, 600);
    }

    bool onMouseDown(const MouseEvent &event) override {
        if (disabled() || event.button != MouseButton::Left) return false;
        const Rect r = frame();
        const float cx = r.x + r.width * 0.5f;
        const float cy = r.y + r.height * 0.5f;
        const float dx = event.position.x - cx;
        const float dy = event.position.y - cy;
        const float dist = std::hypot(dx, dy);
        if (dist > kOuterRadius + 4.0f) return false;
        if (dist <= kHubRadius) {
            mode_ = Mode::Hub;
            pressPos_ = event.position;
            lastDragPos_ = event.position;
            hubDragged_ = false;
        } else {
            mode_ = Mode::Rotate;
            lastAngle_ = std::atan2(dy, dx);
            fingerAngle_ = lastAngle_;
            accumRadians_ = 0.0f;
        }
        invalidate();
        return true;
    }

    bool onMouseMove(const MouseEvent &event) override {
        if (disabled() || mode_ == Mode::None) return false;
        if (mode_ == Mode::Hub) {
            const float totalDist = std::hypot(event.position.x - pressPos_.x, event.position.y - pressPos_.y);
            if (!hubDragged_ && totalDist >= 6.0f) hubDragged_ = true;
            if (hubDragged_ && onDragMove_) {
                const float moveX = event.position.x - lastDragPos_.x;
                const float moveY = event.position.y - lastDragPos_.y;
                lastDragPos_ = event.position;
                if (moveX != 0.0f || moveY != 0.0f) onDragMove_(moveX, moveY);
            }
            return true;
        }
        const Rect r = frame();
        const float cx = r.x + r.width * 0.5f;
        const float cy = r.y + r.height * 0.5f;
        const float dx = event.position.x - cx;
        const float dy = event.position.y - cy;
        if (std::hypot(dx, dy) < 8.0f) return true;
        constexpr float kPi = 3.14159265358979323846f;
        const float angle = std::atan2(dy, dx);
        float dTheta = angle - lastAngle_;
        while (dTheta > kPi) dTheta -= 2.0f * kPi;
        while (dTheta < -kPi) dTheta += 2.0f * kPi;
        lastAngle_ = angle;
        fingerAngle_ = angle;
        dialAngle_ += dTheta;
        accumRadians_ += dTheta;
        int steps = static_cast<int>(accumRadians_ / kRadiansPerNotch);
        if (steps != 0) {
            accumRadians_ -= static_cast<float>(steps) * kRadiansPerNotch;
            // Clockwise (dTheta > 0) scrolls down (or right in horizontal mode): negative Windows wheel delta.
            if (onScroll_) onScroll_(static_cast<float>(-steps) * 120.0f);
        }
        invalidate();
        return true;
    }

    bool onMouseUp(const MouseEvent &event) override {
        if (mode_ == Mode::None) return false;
        const bool toggleAxis = (mode_ == Mode::Hub && !hubDragged_ && !disabled());
        (void)event;
        resetInteractionState();
        if (toggleAxis && onToggleAxis_) onToggleAxis_();
        return true;
    }

  protected:
    bool hasInteractionState() const override { return mode_ != Mode::None; }
    void resetInteractionState() override {
        mode_ = Mode::None;
        accumRadians_ = 0.0f;
        hubDragged_ = false;
        invalidate();
    }

  private:
    enum class Mode { None, Rotate, Hub };
    std::function<void(float)> onScroll_;
    std::function<void()> onToggleAxis_;
    std::function<void(float, float)> onDragMove_;
    bool horizontal_ = false;
    Mode mode_ = Mode::None;
    float dialAngle_ = 0.0f;
    float lastAngle_ = 0.0f;
    float fingerAngle_ = 0.0f;
    float accumRadians_ = 0.0f;
    Point pressPos_{};
    Point lastDragPos_{};
    bool hubDragged_ = false;
};
}
