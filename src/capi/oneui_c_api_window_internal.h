#pragma once
#include "oneui/platform/window.h"
#include "oneui/style_sheet.h"

struct OneUiWindow {
    std::unique_ptr<oneui::Window> window;
    std::shared_ptr<oneui::StyleSheet> styleSheet;
    std::shared_ptr<oneui::Widget> rootContent;
    std::string pendingLayoutSnapshot;
    bool hasPendingLayoutSnapshot = false;
    std::vector<std::uint8_t> pendingClientRgba;
    std::uint32_t pendingClientWidth = 0;
    std::uint32_t pendingClientHeight = 0;
    bool hasPendingClientRgba = false;
};
