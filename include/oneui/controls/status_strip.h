#pragma once

#include "oneui/export.h"
#include "oneui/icon.h"
#include "oneui/style_sheet.h"
#include "oneui/widget.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace oneui {

enum class StatusStripActionPresentation {
    Button,
    Link
};

class ONEUI_API StatusStrip final : public Widget {
public:
    StatusStrip(std::wstring title = {}, std::wstring message = {});

    void setTitle(std::wstring title);
    void setMessage(std::wstring message);
    void setIconSymbol(IconSymbol symbol);
    void setPrimaryAction(std::wstring text);
    void setSecondaryAction(std::wstring text);
    void setPrimaryActionPresentation(StatusStripActionPresentation presentation);
    void setPrimaryActionTrailingIcon(std::optional<IconSymbol> symbol);
    void setOnPrimaryAction(std::function<void()> callback);
    void setOnSecondaryAction(std::function<void()> callback);
    void setStyleSheet(std::shared_ptr<StyleSheet> sheet, StyleNode node);

    void paint(Canvas& canvas) override;
    bool onMouseMove(const MouseEvent& event) override;
    bool onMouseDown(const MouseEvent& event) override;
    bool onMouseUp(const MouseEvent& event) override;
    // Tab enters/leaves the strip; arrows/Home/End choose an action,
    // Enter/Space invoke it. Hidden actions are excluded.
    bool onKeyDown(const KeyEvent& event) override;
    bool isFocusable() const override;
    CursorKind cursor(Point point) const override;
    bool onFocusChanged(bool focused) override;

private:
    enum class Action { None, Primary, Secondary };

    struct Layout {
        Rect icon;
        Rect title;
        Rect message;
        Rect primary;
        Rect secondary;
    };

    Layout layout() const;
    StyleBox resolvedStyle() const;
    StyleBox resolvedActionStyle(Action action) const;
    StyleNode childStyleNode(const std::vector<std::string>& classes, StylePseudoMask state) const;
    Action actionAt(Point point) const;
    Action keyboardAction() const;
    void invokeAction(Action action);
    bool hasInteractionState() const override;
    void resetInteractionState() override;

    std::wstring title_;
    std::wstring message_;
    IconSymbol iconSymbol_ = IconSymbol::Bell;
    std::wstring primaryAction_;
    std::wstring secondaryAction_;
    StatusStripActionPresentation primaryActionPresentation_ = StatusStripActionPresentation::Button;
    std::optional<IconSymbol> primaryActionTrailingIcon_;
    std::function<void()> onPrimaryAction_;
    std::function<void()> onSecondaryAction_;
    std::shared_ptr<StyleSheet> styleSheet_;
    StyleNode styleNode_{"status-strip", {"status-strip"}, StyleStateNone};
    Action hoveredAction_ = Action::None;
    Action pressedAction_ = Action::None;
    Action keyboardAction_ = Action::None;
};

} // namespace oneui
