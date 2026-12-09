#pragma once
#include "oneui/mobile/c_api.h"
#include "oneui/layout/scroll_view.h"
#include <array>
namespace oneui::mobile {
// Native vertical-pan and inertia fling arbitration for retained ScrollView pages.
class TouchScroll {
  public:
    bool dispatch(const std::shared_ptr<Widget> &root, const OneUiMobilePointerV1 &event);
    void reset();
  private:
    struct Sample {
        float y = 0.0f;
        uint64_t timeNs = 0;
    };
    void recordSample(float y, uint64_t timeNs);
    float computeVelocity(uint64_t upTimeNs) const;

    std::weak_ptr<ScrollView> target_;
    Point start_{};
    float offset_ = 0.0f;
    bool dragging_ = false, horizontal_ = false, stoppedFling_ = false;
    std::array<Sample, 8> samples_{};
    std::size_t sampleCount_ = 0;
    std::size_t sampleHead_ = 0;
};
} // namespace oneui::mobile
