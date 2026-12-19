#pragma once

#include <cstdint>

namespace oneui::platform::linux_wheel {

// X11 mouse wheel buttons: 4 = vertical up, 5 = vertical down, 6/7 = horizontal tilt.
// Guard all four so horizontal wheel tilt never falls through to MouseButton::Left click.
constexpr bool isWheelButton(unsigned int button) noexcept {
    return button >= 4 && button <= 7;
}

// OneUI MouseWheelEvent::deltaY is measured in logical wheel notches (+1.0f = 1 notch up,
// -1.0f = 1 notch down), matching Win32 (WHEEL_DELTA=120 -> 1.0f) and macOS.
constexpr float x11VerticalWheelSteps(unsigned int button) noexcept {
    return button == 4 ? 1.0f : (button == 5 ? -1.0f : 0.0f);
}

struct WaylandWheelAccumulator {
    double axisY = 0.0;
    std::int32_t discreteY = 0;
    bool hasAxisY = false;

    void addAxisY(double surfaceDeltaY) noexcept {
        axisY += surfaceDeltaY;
        hasAxisY = true;
    }

    void addDiscreteY(std::int32_t steps) noexcept {
        discreteY += steps;
    }

    void reset() noexcept {
        axisY = 0.0;
        discreteY = 0;
        hasAxisY = false;
    }

    // Wayland vertical scroll positive axis values point downward, whereas OneUI
    // MouseWheelEvent::deltaY > 0 means scroll up. Discrete physical wheels report
    // exact integer notches via axis_discrete; continuous touchpads normalize 40
    // surface points to 1 logical wheel step (matching window_macos.mm).
    float consumeFrameSteps() noexcept {
        float steps = 0.0f;
        if (discreteY != 0) {
            steps = -static_cast<float>(discreteY);
        } else if (hasAxisY) {
            steps = -static_cast<float>(axisY / 40.0);
        }
        reset();
        return steps;
    }
};

// Legacy wl_pointer (< v5, without frame/axis_discrete): standard Wayland/libinput
// discrete vertical wheel notch is 15.0 surface units.
constexpr float waylandLegacyAxisSteps(double surfaceDeltaY) noexcept {
    return -static_cast<float>(surfaceDeltaY / 15.0);
}

} // namespace oneui::platform::linux_wheel
