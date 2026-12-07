#include "oneui/error.h"
#include "internal/animation_wake.h"
#include "internal/ui_clock.h"
#include <stdexcept>
#include "oneui/controls/terminal_view.h"
#include "support/platform_keys.h"
#include "oneui/controls/button.h"
#include "text/text_layout.h"
#include "oneui/controls/button_bridge.h"
#include "oneui/controls/badge.h"
#include "oneui/controls/card.h"
#include "oneui/controls/checkbox.h"
#include "oneui/controls/drag_handle.h"
#include "oneui/controls/form_field.h"
#include "oneui/controls/icon_view.h"
#include "oneui/controls/image_view.h"
#include "oneui/controls/list.h"
#include "oneui/controls/menu.h"
#include "oneui/controls/virtual_list.h"
#include "oneui/layout/virtual_template_list.h"
#include "oneui/controls/nav_item.h"
#include "oneui/controls/popup.h"
#include "oneui/controls/progress_bar.h"
#include "oneui/controls/sparkline.h"
#include "oneui/controls/radio_group.h"
#include "oneui/controls/select.h"
#include "oneui/controls/separator.h"
#include "oneui/controls/slider.h"
#include "oneui/controls/status_strip.h"
#include "oneui/controls/state_view.h"
#include "oneui/controls/switch.h"
#include "oneui/controls/tabs.h"
#include "oneui/controls/table.h"
#include "oneui/controls/text_field.h"
#include "oneui/controls/text_input_bridge.h"
#include "oneui/controls/tree_view.h"
#include "oneui/controls/tile.h"
#include "oneui/controls/toast.h"
#include "oneui/controls/validation_message.h"
#include "oneui/controls/window_title_bar.h"
#include "oneui/layout/app_shell.h"
#include "oneui/layout/dock_view.h"
#include "oneui/layout/overlay_host.h"
#include "oneui/layout/panel.h"
#include "oneui/layout/product_shell.h"
#include "oneui/layout/reorderable_grid.h"
#include "oneui/layout/scroll_view.h"
#include "oneui/layout/sidebar_nav_bridge.h"
#include "oneui/layout/split_view.h"
#include "oneui/platform/dpi.h"
#include "oneui/layout/stack.h"
#include "oneui/layout/title_bar_bridge.h"
#include "oneui/layout/wrap.h"
#include "oneui/controls/label.h"
#include "oneui/ui_template_support.h"
#include "oneui/controls/log_view.h"
#include "oneui/animation.h"
#include "oneui/icon.h"
#include "oneui/material3_tokens.h"
#include "oneui/reactive.h"
#include "oneui/style.h"
#include "oneui/style_adapter.h"
#include "oneui/style_sheet.h"
#include "oneui/style_transition.h"
#include "oneui/view.h"
#include "support/recording_canvas.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {

int failures = 0;

void testFontFamilyCascadesAndSurvivesWindowChanges() {
    oneui::StyleSheet sheet;
    std::string error;
    if (!sheet.addRulesFromCss(".code { font-family: 'Cascadia Mono', Consolas, monospace; } .inherit { font-family: inherit; }", &error)) {
        std::cerr << error << '\n'; ++failures; return;
    }
    oneui::StyleNode node;
    node.classes = {"code"};
    const auto family = sheet.resolve(node).fontFamily;
    if (!family || family->find(L"Consolas") == std::wstring::npos) { ++failures; return; }
    auto root = std::make_shared<oneui::Stack>();
    auto nested = std::make_shared<oneui::Stack>();
    auto field = std::make_shared<oneui::TextField>();
    nested->add(field); root->add(nested);
    root->setTextEnvironment(L"Segoe UI", 1.0f);
    nested->setFontFamily(*family);
    root->setTextEnvironment(L"Arial", 1.5f);
    if (field->textFontFamily() != *family || field->textDpiScale() != 1.5f) ++failures;
    field->setFontFamily(L"Consolas");
    node.classes = {"inherit"};
    nested->setFontFamily(sheet.resolve(node).fontFamily.value());
    if (nested->textFontFamily() != L"Arial" || field->textFontFamily() != L"Consolas") ++failures;
    // Verify actual text measurement, not only stored style metadata.
    oneui::Label narrow(L"iiii"), wide(L"WWWW");
    narrow.setTextEnvironment(L"Arial", 1.0f); wide.setTextEnvironment(L"Arial", 1.0f);
    narrow.setFontFamily(L"monospace"); wide.setFontFamily(L"monospace");
    if (std::abs(narrow.naturalTextSize().width - wide.naturalTextSize().width) > 0.1f) ++failures;
    field->setFontFamily(L"");
    if (field->textFontFamily() != L"Arial") ++failures;
}

void testDisabledButtonOpacityCompositesTheWholeControl() {
    oneui::StyleSheet sheet;
    std::string error;
    if (!sheet.addRulesFromCss(".primary { background: #0066cc; color: #ffffff; } .primary:disabled { opacity: 0.4; }", &error)) { ++failures; return; }
    oneui::StyleNode node; node.tag = "button"; node.classes = {"primary"};
    oneui::Button button(L"Send");
    button.setFrame({0, 0, 100, 32});
    button.setStyleOverride(oneui::buttonStyleOverrideFromStyleSheet(sheet, node));
    oneui::test_support::RecordingCanvas normal;
    button.paint(normal);
    if (!normal.opacityLayers.empty()) ++failures;
    button.setDisabled(true);
    oneui::test_support::RecordingCanvas disabled;
    button.paint(disabled);
    if (disabled.opacityLayers.size() != 1 || std::abs(disabled.opacityLayers[0].opacity - 0.4f) > .001f || disabled.saves != disabled.restores) ++failures;
    if (disabled.fillRects.empty() || disabled.fillRects[0].color.r != 0 || disabled.fillRects[0].color.b != 204) ++failures;
}

using namespace oneui::test_support;

class MouseUpProbe final : public oneui::Widget {
public:
    void paint(oneui::Canvas&) override {}

    bool onMouseDown(const oneui::MouseEvent& event) override {
        return contains(event.position);
    }

    bool onMouseUp(const oneui::MouseEvent&) override {
        ++mouseUps;
        return true;
    }

    int mouseUps = 0;
};

class MouseMoveProbe final : public oneui::Widget {
public:
    void paint(oneui::Canvas&) override {}

    bool onMouseMove(const oneui::MouseEvent& event) override {
        const bool next = contains(event.position);
        if (next == hovered) {
            return false;
        }
        hovered = next;
        invalidate();
        return true;
    }

    bool hovered = false;

private:
    bool hasInteractionState() const override {
        return hovered;
    }

    void resetInteractionState() override {
        hovered = false;
    }
};

class LayoutProbe final : public oneui::Widget {
public:
    explicit LayoutProbe(oneui::Size preferred) {
        setPreferredSize(preferred);
    }

    void paint(oneui::Canvas&) override {}
};

class PaintProbe final : public oneui::Widget {
public:
    void paint(oneui::Canvas&) override {
        ++paintCalls;
    }

    void requestPaintInvalidation() {
        invalidatePaint();
    }

    int paintCalls = 0;
};

void expectEqual(const char* name, int actual, int expected) {
    if (actual != expected) {
        std::cerr << name << ": expected " << expected << ", got " << actual << '\n';
        ++failures;
    }
}

void expectTrue(const char* name, bool value) {
    expectEqual(name, value ? 1 : 0, 1);
}

void expectWideEqual(const char* name, const std::wstring& actual, const std::wstring& expected) {
    if (actual != expected) {
        std::cerr << name << ": unexpected wide string value\n";
        ++failures;
    }
}

void expectNear(const char* name, float actual, float expected) {
    if (std::fabs(actual - expected) > 0.001f) {
        std::cerr << name << ": expected " << expected << ", got " << actual << '\n';
        ++failures;
    }
}

void expectRect(const char* name, oneui::Rect actual, oneui::Rect expected) {
    expectNear((std::string(name) + " x").c_str(), actual.x, expected.x);
    expectNear((std::string(name) + " y").c_str(), actual.y, expected.y);
    expectNear((std::string(name) + " width").c_str(), actual.width, expected.width);
    expectNear((std::string(name) + " height").c_str(), actual.height, expected.height);
}

void testStyleBorderStaysInsideItsClip() {
    RecordingCanvas canvas;
    oneui::StyleBox style;
    style.borderColor = oneui::Color{191, 204, 219, 41};
    style.borderWidth = 1.0f;
    style.radius = 3.0f;
    oneui::paintStyleBox(canvas, {10, 20, 100, 60}, style);
    expectEqual("Inside border drawn once", static_cast<int>(canvas.strokeRects.size()), 1);
    expectRect("Inside border centerline", canvas.strokeRects[0].rect, {10.5f, 20.5f, 99, 59});
    expectNear("Inside border preserves outer radius", canvas.strokeRects[0].radius, 2.5f);
    expectNear("Inside border preserves specified width", canvas.strokeRects[0].width, 1.0f);
    style.borderWidth = 0.0f;
    oneui::paintStyleBox(canvas, {10, 20, 100, 60}, style);
    expectEqual("Zero width does not become a hairline", static_cast<int>(canvas.strokeRects.size()), 1);
}

void testSingleLineTextEllipsizesByMeasuredWidth() {
    RecordingCanvas canvas;
    const std::wstring fitted = canvas.ellipsizeText(L"Cloud synchronization", 52.0f, 14.0f);
    expectEqual("Canvas ellipsis preserves a visible prefix", fitted.size() > 1 ? 1 : 0, 1);
    expectEqual("Canvas ellipsis uses one semantic ellipsis glyph", fitted.back() == L'\u2026' ? 1 : 0, 1);
    expectEqual(
        "Canvas ellipsis respects the measured width",
        canvas.measureTextWidth(fitted, 14.0f) <= 52.0f ? 1 : 0,
        1);

    oneui::Label label(L"A long host name that must not be abruptly clipped");
    label.setFrame(oneui::Rect{0.0f, 0.0f, 72.0f, 22.0f});
    label.paint(canvas);
    expectEqual("Label paints exactly one fitted line", static_cast<int>(canvas.texts.size()), 1);
    expectTrue("Label delegates overflow to the paragraph engine", canvas.textBlocks.size() == 1 && canvas.textBlocks.back().style.ellipsis && canvas.textBlocks.back().style.maxLines == 1);
}

void testWrappedLabelRespectsWidthHeightAndMaxLines() {
    RecordingCanvas canvas;
    oneui::Label label(L"alpha beta gamma delta epsilon");
    label.setTextWrapping(true);
    label.setMaxLines(2);
    label.setLineHeight(18.0f);
    label.setFrame(oneui::Rect{4.0f, 6.0f, 58.0f, 50.0f});
    label.paint(canvas);

    expectTrue("Wrapped Label exposes enabled state", label.textWrapping());
    expectEqual("Wrapped Label exposes max lines", label.maxLines(), 2);
    expectNear("Wrapped Label exposes line height", label.lineHeight(), 18.0f);
    expectEqual("Wrapped Label paints one shared paragraph", static_cast<int>(canvas.texts.size()), 1);
    expectNear("Wrapped Label first line starts at frame top", canvas.texts[0].rect.y, 6.0f);
    const auto& style = canvas.textBlocks.at(0).style;
    expectTrue("Wrapped Label requests word wrapping and ellipsis", style.options.wrap == oneui::TextWrapMode::WordWrap && style.ellipsis && style.maxLines == 2);
    oneui::text::LayoutOptions options;
    options.size = style.fontSize; options.lineHeight = style.lineHeight;
    options.width = 58; options.text = style.options; options.maxLines = 2; options.ellipsis = true;
    const auto layout = oneui::text::Layout::make(label.text(), options);
    expectEqual("Wrapped Label layout has two visible lines", static_cast<int>(layout->lines().size()), 2);
    expectNear("Wrapped Label advances by line height", layout->lines().at(1).top - layout->lines().at(0).top, 18);
    expectTrue("Wrapped Label layout respects width", layout->width() <= 58.1f);
    expectEqual("Wrapped Label clips once", static_cast<int>(canvas.clips.size()), 1);
}

void testRichLabelPreservesInlineStylesAsOneParagraph() {
    RecordingCanvas canvas;
    oneui::Label label(L"normal strong code");
    oneui::TextStyleSpan strong;
    strong.start = 7;
    strong.end = 13;
    strong.fontWeight = 650;
    strong.italic = true;
    oneui::TextStyleSpan code;
    code.start = 14;
    code.end = 18;
    code.monospace = true;
    code.background = oneui::Color{59, 130, 246, 32};
    label.setRichText(label.text(), {strong, code});
    label.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 28.0f});
    label.paint(canvas);

    expectEqual("Rich Label paints one paragraph", static_cast<int>(canvas.textBlocks.size()), 1);
    expectEqual("Rich Label forwards two inline spans", static_cast<int>(canvas.textBlocks.at(0).style.spans.size()), 2);
    expectEqual("Rich Label forwards strong weight", canvas.textBlocks.at(0).style.spans.at(0).fontWeight, 650);
    expectTrue("Rich Label forwards monospace code background",
               canvas.textBlocks.at(0).style.spans.at(1).monospace &&
               canvas.textBlocks.at(0).style.spans.at(1).background.a == 32);
    label.setText(L"plain");
    label.paint(canvas);
    expectTrue("Plain Label update clears stale rich ranges", canvas.textBlocks.back().style.spans.empty());
}

void testWidgetAccessibilityInfoReflectsSemanticAndDynamicState() {
    LayoutProbe widget(oneui::Size{100.0f, 30.0f});
    widget.setAccessibleRole(oneui::AccessibilityRole::TextBox);
    widget.setAccessibleName(L"Project name");
    widget.setAccessibleDescription(L"Required project display name");
    widget.setAccessibleValue(L"OneUI");

    oneui::AccessibilityState authoredState;
    authoredState.required = true;
    authoredState.invalid = true;
    widget.setAccessibilityState(authoredState);

    widget.onFocusChanged(true);
    widget.setFocusVisible(true);

    const auto focusedInfo = widget.accessibilityInfo();
    expectEqual("Widget accessibility role", static_cast<int>(focusedInfo.role), static_cast<int>(oneui::AccessibilityRole::TextBox));
    expectWideEqual("Widget accessibility name", focusedInfo.name, L"Project name");
    expectWideEqual("Widget accessibility description", focusedInfo.description, L"Required project display name");
    expectWideEqual("Widget accessibility value", focusedInfo.value, L"OneUI");
    expectEqual("Widget accessibility focused", focusedInfo.state.focused ? 1 : 0, 1);
    expectEqual("Widget accessibility focusVisible", focusedInfo.state.focusVisible ? 1 : 0, 1);
    expectEqual("Widget accessibility required", focusedInfo.state.required ? 1 : 0, 1);
    expectEqual("Widget accessibility invalid", focusedInfo.state.invalid ? 1 : 0, 1);

    widget.setDisabled(true);

    const auto disabledInfo = widget.accessibilityInfo();
    expectEqual("Widget accessibility disabled follows runtime state", disabledInfo.state.disabled ? 1 : 0, 1);
    expectEqual("Widget accessibility disabled clears focus", disabledInfo.state.focused ? 1 : 0, 0);
    expectEqual("Widget accessibility disabled clears focusVisible", disabledInfo.state.focusVisible ? 1 : 0, 0);
    expectEqual("Widget accessibility authored state survives dynamic merge", disabledInfo.state.required ? 1 : 0, 1);
}

void testCommonControlsExposeDefaultAccessibilityInfo() {
    oneui::Button button(L"Save");
    button.setFrame(oneui::Rect{0.0f, 0.0f, 96.0f, 36.0f});

    auto buttonInfo = button.accessibilityInfo();
    expectEqual("Button accessibility role", static_cast<int>(buttonInfo.role), static_cast<int>(oneui::AccessibilityRole::Button));
    expectWideEqual("Button accessibility default name", buttonInfo.name, L"Save");

    oneui::Button iconOnly(L"");
    iconOnly.setTooltip(L"Cloud sync settings");
    expectWideEqual("Icon button uses its complete tooltip as accessible name", iconOnly.accessibilityInfo().name, L"Cloud sync settings");
    button.setAccessibleName(L"Save project");
    button.onMouseDown(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});
    buttonInfo = button.accessibilityInfo();
    expectWideEqual("Button accessibility explicit name wins", buttonInfo.name, L"Save project");
    expectEqual("Button accessibility pressed follows runtime state", buttonInfo.state.pressed ? 1 : 0, 1);

    oneui::TextField textField(L"Project name");
    textField.setText(L"OneUI");
    auto textInfo = textField.accessibilityInfo();
    expectEqual("TextField accessibility role", static_cast<int>(textInfo.role), static_cast<int>(oneui::AccessibilityRole::TextBox));
    expectWideEqual("TextField accessibility default name from placeholder", textInfo.name, L"Project name");
    expectWideEqual("TextField accessibility value", textInfo.value, L"OneUI");

    oneui::Checkbox checkbox(L"Enable preview");
    checkbox.setChecked(true);
    auto checkboxInfo = checkbox.accessibilityInfo();
    expectEqual("Checkbox accessibility role", static_cast<int>(checkboxInfo.role), static_cast<int>(oneui::AccessibilityRole::CheckBox));
    expectWideEqual("Checkbox accessibility default name", checkboxInfo.name, L"Enable preview");
    expectWideEqual("Checkbox accessibility value checked", checkboxInfo.value, L"checked");
    expectEqual("Checkbox accessibility checked state", checkboxInfo.state.checked ? 1 : 0, 1);

    oneui::Select select;
    select.setItems({L"Windows", L"Linux", L"macOS"});
    select.setSelectedIndex(1);
    auto selectInfo = select.accessibilityInfo();
    expectEqual("Select accessibility role", static_cast<int>(selectInfo.role), static_cast<int>(oneui::AccessibilityRole::ComboBox));
    expectWideEqual("Select accessibility value", selectInfo.value, L"Linux");
    expectEqual("Select accessibility collapsed state", selectInfo.state.expanded ? 1 : 0, 0);

    select.onKeyDown(oneui::KeyEvent{oneui::Key::Space});
    selectInfo = select.accessibilityInfo();
    expectEqual("Select accessibility expanded state", selectInfo.state.expanded ? 1 : 0, 1);
}

void testSelectionAndDataControlsExposeDefaultAccessibilityInfo() {
    oneui::Slider slider;
    slider.setRange(0.0, 10.0);
    slider.setValue(4.5);
    auto sliderInfo = slider.accessibilityInfo();
    expectEqual("Slider accessibility role", static_cast<int>(sliderInfo.role), static_cast<int>(oneui::AccessibilityRole::Slider));
    expectWideEqual("Slider accessibility value", sliderInfo.value, L"4.500000");

    oneui::RadioGroup radio;
    radio.setItems({L"Compact", L"Balanced", L"Comfortable"});
    radio.setSelectedIndex(2);
    auto radioInfo = radio.accessibilityInfo();
    expectEqual("RadioGroup accessibility role", static_cast<int>(radioInfo.role), static_cast<int>(oneui::AccessibilityRole::RadioGroup));
    expectWideEqual("RadioGroup accessibility value", radioInfo.value, L"Comfortable");
    expectEqual("RadioGroup accessibility selected state", radioInfo.state.selected ? 1 : 0, 1);

    oneui::Tabs tabs;
    tabs.setItems({L"Props", L"State", L"Events"});
    tabs.setSelectedIndex(1);
    auto tabsInfo = tabs.accessibilityInfo();
    expectEqual("Tabs accessibility role", static_cast<int>(tabsInfo.role), static_cast<int>(oneui::AccessibilityRole::TabList));
    expectWideEqual("Tabs accessibility value", tabsInfo.value, L"State");
    expectEqual("Tabs accessibility selected state", tabsInfo.state.selected ? 1 : 0, 1);

    oneui::List list;
    list.setItems({
        oneui::ListItem{L"Acme", L"Live"},
        oneui::ListItem{L"Billing", L"Review"},
    });
    list.setSelectedIndex(1);
    auto listInfo = list.accessibilityInfo();
    expectEqual("List accessibility role", static_cast<int>(listInfo.role), static_cast<int>(oneui::AccessibilityRole::List));
    expectWideEqual("List accessibility value", listInfo.value, L"Billing - Review");
    expectEqual("List accessibility selected state", listInfo.state.selected ? 1 : 0, 1);

    oneui::List emptyList;
    const auto emptyListInfo = emptyList.accessibilityInfo();
    expectEqual(
        "Empty list accessibility role",
        static_cast<int>(emptyListInfo.role),
        static_cast<int>(oneui::AccessibilityRole::List));
    expectWideEqual("Empty list accessibility value", emptyListInfo.value, L"");
    expectEqual("Empty list accessibility selected state", emptyListInfo.state.selected ? 1 : 0, 0);

    oneui::Table table;
    table.setColumns({oneui::TableColumn{L"Name"}, oneui::TableColumn{L"Status"}});
    table.setRows({{L"Acme", L"Live"}, {L"Billing", L"Review"}});
    auto tableInfo = table.accessibilityInfo();
    expectEqual("Table accessibility role", static_cast<int>(tableInfo.role), static_cast<int>(oneui::AccessibilityRole::Table));
    expectWideEqual("Table accessibility value", tableInfo.value, L"2 rows, 2 columns");
}

bool sameColor(oneui::Color left, oneui::Color right) {
    return left.r == right.r && left.g == right.g && left.b == right.b && left.a == right.a;
}

int countPrimaryOrThickStrokeRects(const RecordingCanvas& canvas) {
    int count = 0;
    for (const auto& stroke : canvas.strokeRects) {
        if (sameColor(stroke.color, oneui::theme().primary) || stroke.width > 1.0f) {
            ++count;
        }
    }
    return count;
}

int countFillRectsWithColor(const RecordingCanvas& canvas, oneui::Color color) {
    int count = 0;
    for (const auto& fill : canvas.fillRects) {
        if (sameColor(fill.color, color)) {
            ++count;
        }
    }
    return count;
}

int countStrokeRectsWithColor(const RecordingCanvas& canvas, oneui::Color color) {
    int count = 0;
    for (const auto& stroke : canvas.strokeRects) {
        if (sameColor(stroke.color, color)) {
            ++count;
        }
    }
    return count;
}

int countCaretRects(const RecordingCanvas& canvas) {
    int count = 0;
    for (const auto& fill : canvas.fillRects) {
        if (fill.rect.width <= 1.25f && fill.rect.height >= 9.0f && fill.rect.height <= 16.0f) {
            ++count;
        }
    }
    return count;
}

double testSteadyTimeMs() {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration<double, std::milli>(now).count();
}

int countFillEllipsesWithColor(const RecordingCanvas& canvas, oneui::Color color) {
    int count = 0;
    for (const auto& fill : canvas.fillEllipses) {
        if (sameColor(fill.color, color)) {
            ++count;
        }
    }
    return count;
}

int countStrokeEllipsesWithColor(const RecordingCanvas& canvas, oneui::Color color) {
    int count = 0;
    for (const auto& stroke : canvas.strokeEllipses) {
        if (sameColor(stroke.color, color)) {
            ++count;
        }
    }
    return count;
}

int countLinesWithColor(const RecordingCanvas& canvas, oneui::Color color) {
    int count = 0;
    for (const auto& line : canvas.lines) {
        if (sameColor(line.color, color)) {
            ++count;
        }
    }
    return count;
}

int countTextsWithColor(const RecordingCanvas& canvas, oneui::Color color) {
    int count = 0;
    for (const auto& text : canvas.texts) {
        if (sameColor(text.color, color)) {
            ++count;
        }
    }
    return count;
}

int countTextsWithTextAndColor(const RecordingCanvas& canvas, const std::wstring& textValue, oneui::Color color) {
    int count = 0;
    for (const auto& text : canvas.texts) {
        if (text.text == textValue && sameColor(text.color, color)) {
            ++count;
        }
    }
    return count;
}

int countTextsWithText(const RecordingCanvas& canvas, const std::wstring& textValue) {
    int count = 0;
    for (const auto& text : canvas.texts) {
        if (text.text == textValue) {
            ++count;
        }
    }
    return count;
}

void testCheckboxNoopOnChanged() {
    oneui::Checkbox checkbox(L"Checked");
    int changes = 0;
    checkbox.setOnChanged([&](bool) {
        ++changes;
    });

    checkbox.setChecked(true);
    changes = 0;
    checkbox.setChecked(true);

    expectEqual("Checkbox same-value setChecked", changes, 0);
}

void testBoundCheckboxNoopOnChanged() {
    oneui::State<bool> checked(true);
    oneui::Checkbox checkbox(L"Bound checked");
    checkbox.bindChecked(checked);

    int changes = 0;
    checkbox.setOnChanged([&](bool) {
        ++changes;
    });

    checkbox.setChecked(true);

    expectEqual("Checkbox bound same-value setChecked", changes, 0);
}

void testSwitchNoopOnChanged() {
    oneui::Switch control(L"Enabled");
    int changes = 0;
    control.setOnChanged([&](bool) {
        ++changes;
    });

    control.setChecked(true);
    changes = 0;
    control.setChecked(true);

    expectEqual("Switch same-value setChecked", changes, 0);
}

void testSliderNoopOnChanged() {
    oneui::Slider slider;
    int changes = 0;
    slider.setOnChanged([&](double) {
        ++changes;
    });

    slider.setValue(0.5);
    changes = 0;
    slider.setValue(0.5);

    expectEqual("Slider same-value setValue", changes, 0);
}

void testTabsNoopOnChanged() {
    oneui::Tabs tabs;
    tabs.setItems({L"One", L"Two", L"Three"});
    int changes = 0;
    tabs.setOnChanged([&](int) {
        ++changes;
    });

    tabs.setSelectedIndex(1);
    changes = 0;
    tabs.setSelectedIndex(1);

    expectEqual("Tabs same-value setSelectedIndex", changes, 0);
}

void testTabsInlineEditingUsesNativeTextAndStableLifecycle() {
    oneui::Tabs tabs;
    tabs.setItems({L"Source", L"Other"});
    tabs.setFrame({0, 0, 340, 32});
    tabs.setSizingMode(oneui::TabsSizingMode::Compact);
    tabs.setReorderEnabled(true);
    tabs.setClosable(true);
    tabs.onFocusChanged(true);
    int events = 0, edited = -1, reordered = 0;
    std::wstring result;
    oneui::TabEditReason reason{};
    tabs.setOnEditFinished([&](int index, const std::wstring& value, oneui::TabEditReason why) {
        ++events; edited = index; result = value; reason = why;
    });
    tabs.setOnReorderRequested([&](int, int) { ++reordered; });
    RecordingCanvas canvas;
    tabs.paint(canvas);
    expectEqual("Inline edit rejects invalid index", tabs.beginEdit(99), false);
    expectEqual("Inline edit starts", tabs.beginEdit(0), true);
    const auto input = tabs.textInputState();
    expectEqual("Inline edit selects all", input.anchor == 0 && input.caret == 6, true);
    tabs.onTextCommitted(L"中文 🙂");
    tabs.onKeyDown({oneui::Key::Enter});
    expectEqual("Inline edit submit once", events, 1);
    expectEqual("Inline edit index", edited, 0);
    expectWideEqual("Inline edit atomic Unicode", result, L"中文 🙂");
    expectEqual("Inline edit reason", static_cast<int>(reason), 0);
    expectWideEqual("Inline edit keeps model owned by caller", tabs.items()[0], L"Source");
    expectEqual("Inline edit relinquishes text input", tabs.textInputState().editable, false);
    tabs.beginEdit(1);
    tabs.onTextCommitted(L"Discard");
    tabs.onKeyDown({oneui::Key::Escape});
    expectEqual("Inline edit cancel", static_cast<int>(reason), 1);
    tabs.onFocusChanged(false);
    expectEqual("Cancelled edit does not submit on blur", events, 2);
    tabs.onFocusChanged(true);
    tabs.beginEdit(0);
    tabs.onTextCommitted(L"Blur");
    tabs.onFocusChanged(false);
    expectEqual("Inline edit blur reason", static_cast<int>(reason), 2);
    expectWideEqual("Inline edit blur value", result, L"Blur");
    tabs.onFocusChanged(true);
    tabs.beginEdit(0);
    tabs.setTextComposition(L"拼", 1);
    tabs.onKeyDown({oneui::Key::Enter});
    expectEqual("IME Enter does not commit the label", tabs.editingIndex(), 0);
    tabs.onKeyDown({oneui::Key::Escape});
    expectEqual("IME Escape only clears preedit", tabs.editingIndex(), 0);
    expectEqual("IME preedit cleared", tabs.hasTextComposition(), false);
    tabs.clearInteractionState();
    expectEqual("Pointer leaving tab does not cancel text edit", tabs.editingIndex(), 0);
    tabs.setItems({L"Replacement", L"Other"});
    expectEqual("Replacing items cancels old edit", tabs.editingIndex(), -1);
    expectEqual("Replacing items reports cancellation", static_cast<int>(reason), 1);
    tabs.beginEdit(0);
    tabs.paint(canvas);
    const auto editor = tabs.activeFocusChild();
    const auto rect = editor->frame();
    tabs.onMouseDown({{rect.x + 1, rect.y + 4}, oneui::MouseButton::Left});
    tabs.onMouseMove({{rect.x + 80, rect.y + 4}, oneui::MouseButton::Left});
    tabs.onMouseUp({{rect.x + 80, rect.y + 4}, oneui::MouseButton::Left});
    expectEqual("Selecting label text never reorders tabs", reordered, 0);
    expectEqual("Editor stays inside tab", rect.x >= 0 && rect.x + rect.width <= 340, true);
    int invalidations = 0;
    tabs.setInvalidator([&] { ++invalidations; });
    tabs.paint(canvas);
    invalidations = 0;
    tabs.paint(canvas);
    expectEqual("Painting inline edit does not schedule continuous layout", invalidations, 0);
    tabs.setDisabled(true);
    expectEqual("Disabled tab cancels edit", tabs.editingIndex(), -1);
}

void testTitleBarRoutesInlineEditorFocusAndTextThroughTheRealViewTree() {
    oneui::View root;
    auto title = std::make_shared<oneui::WindowTitleBar>(L"OneUI Demo");
    auto tabs = std::make_shared<oneui::Tabs>();
    auto other = std::make_shared<oneui::Button>(L"Other");
    tabs->setItems({L"Original"});
    title->setAccessory(tabs);
    title->setFrame({0, 0, 800, 39});
    other->setFrame({10, 80, 100, 32});
    root.setFrame({0, 0, 800, 400});
    root.add(title);
    root.add(other);
    RecordingCanvas canvas;
    root.paint(canvas);
    expectEqual("Titlebar tab accepts native focus path", root.requestFocus(tabs.get(), true), true);
    expectEqual("Titlebar inline edit starts", tabs->beginEdit(0), true);
    std::wstring value;
    auto reason = oneui::TabEditReason::Cancelled;
    tabs->setOnEditFinished([&](int, const std::wstring& text, oneui::TabEditReason why) { value = text; reason = why; });
    root.onTextCommitted(L"真实焦点路径");
    root.onKeyDown({oneui::Key::Enter});
    expectWideEqual("Root text reaches titlebar editor", value, L"真实焦点路径");
    expectEqual("Root Enter submits editor", static_cast<int>(reason), 0);
    tabs->beginEdit(0);
    root.onTextCommitted(L"Blur target");
    expectEqual("Other control gets focus", root.requestFocus(other.get(), true), true);
    expectWideEqual("Root focus handoff commits editor", value, L"Blur target");
    expectEqual("Root focus handoff keeps blur reason", static_cast<int>(reason), 2);
    expectEqual("Focus is not reclaimed by tabs", other->focused(), true);
}

void testTabsCompactSizingAndCloseInteraction() {
    oneui::Tabs tabs;
    tabs.setItems({L"SSH - production"});
    tabs.setFrame(oneui::Rect{0.0f, 0.0f, 600.0f, 32.0f});
    tabs.setSizingMode(oneui::TabsSizingMode::Compact);
    tabs.setItemWidthRange(120.0f, 220.0f);
    tabs.setClosable(true);
    RecordingCanvas canvas;
    tabs.paint(canvas);

    int closed = -1;
    tabs.setOnCloseRequested([&](int index) { closed = index; });

    // Compact tabs leave unused toolbar space outside the bounded tab width.
    expectEqual(
        "Tabs compact unused toolbar space is not interactive",
        tabs.onMouseDown(oneui::MouseEvent{oneui::Point{300.0f, 16.0f}}) ? 1 : 0,
        0);

    tabs.onMouseMove(oneui::MouseEvent{oneui::Point{112.0f, 16.0f}});
    tabs.onMouseDown(oneui::MouseEvent{oneui::Point{112.0f, 16.0f}});
    tabs.onMouseUp(oneui::MouseEvent{oneui::Point{112.0f, 16.0f}});
    expectEqual("Tabs compact close callback", closed, 0);
}

void testDocumentTabsIndicatorAndOutlineStayWithSelectedItem() {
    oneui::StyleSheet sheet;
    std::string error;
    const auto typed = oneui::ui::syntax::css("Text.metric {letter-spacing:-0.65px;font-variant-numeric:tabular-nums;}");
    oneui::StyleSheet typedSheet;
    expectTrue("typed numeric label styling reaches the native parser", typedSheet.addRulesFromCss(typed, &error));
    const auto typedNumeric = typedSheet.resolve({"label", {"one-Text", "metric"}, oneui::StyleStateNone});
    expectNear("typed metric tracking is retained", typedNumeric.letterSpacing.value_or(0), -0.65f);
    expectTrue("typed metric tabular figures are retained", typedNumeric.tabularNumbers.value_or(false));
    expectTrue("document styling parses", sheet.addRulesFromCss(
        "tabs { tab-indicator-inset: 11px; tab-indicator-height: 2px; tab-outline-width: 1px; tab-trailing-inset: 2px; tab-indicator-color: #007aff; }"
        "label { letter-spacing: -.44px; font-variant-numeric: tabular-nums; }"
        "label.normal { letter-spacing: normal; font-variant-numeric: normal; }", &error));
    const auto box = sheet.resolve({"tabs", {}, oneui::StyleStateNone});
    expectNear("indicator inset resolves", box.tabIndicatorInset.value_or(-1), 11);
    const auto numeric = sheet.resolve({"label", {}, oneui::StyleStateNone});
    expectNear("tracking resolves", numeric.letterSpacing.value_or(0), -.44f);
    expectTrue("tabular numeric resolves", numeric.tabularNumbers.value_or(false));
    const auto normal = sheet.resolve({"label", {"normal"}, oneui::StyleStateNone});
    expectNear("normal tracking resets through cascade", normal.letterSpacing.value_or(-1), 0);
    expectTrue("normal numeric resets through cascade", !normal.tabularNumbers.value_or(true));
    oneui::Tabs tabs;
    tabs.setItems({L"A", L"B"}); tabs.setDocumentMode(true);
    tabs.setSizingMode(oneui::TabsSizingMode::Compact);
    tabs.setItemWidthRange(140,140); tabs.setFrame({10,20,300,38});
    oneui::TabsStateStyleOverride style;
    style.indicatorColor = box.tabIndicatorColor;
    style.indicatorInset = box.tabIndicatorInset;
    style.indicatorHeight = box.tabIndicatorHeight;
    style.documentOutlineWidth = box.tabOutlineWidth;
    style.trailingInset = box.tabTrailingInset;
    style.itemRadius = 5.0f; style.selectedItemBorder = oneui::Color{80,80,80};
    oneui::TabsStyleOverride overrides; overrides.normal = style;
    tabs.setStyleOverride(overrides);
    for (int index : {0,1}) {
        tabs.setSelectedIndex(index);
        RecordingCanvas canvas; tabs.paint(canvas);
        const auto item=tabs.itemFrame(index);
        const auto line=std::find_if(canvas.fillRects.begin(),canvas.fillRects.end(),[](const auto& call){return call.color.b==255 && call.color.g==122;});
        expectTrue("indicator exists",line!=canvas.fillRects.end());
        if(line!=canvas.fillRects.end()) {
            expectNear("indicator follows selection",line->rect.x,item.x+11);
            expectNear("indicator has inset on both sides",line->rect.width,item.width-24);
            expectNear("indicator stays at bottom",line->rect.y,item.y+36);
        }
        expectTrue("selected outline paints independently", std::any_of(canvas.strokeRects.begin(),canvas.strokeRects.end(),[](const auto& call){return call.color.r==80 && call.radius==5;}));
        tabs.setSelectedIndex(1-index);
        tabs.onMouseDown(oneui::MouseEvent{{item.x+item.width-1,item.y+19}});
        tabs.onMouseUp(oneui::MouseEvent{{item.x+item.width-1,item.y+19}});
        expectEqual("trailing gutter does not select the other tab",tabs.selectedIndex(),1-index);
    }
    style.indicatorInset=1000; overrides.normal=style; tabs.setStyleOverride(overrides);
    RecordingCanvas clamped;tabs.paint(clamped);
    expectTrue("oversized inset never paints a negative width",std::all_of(clamped.fillRects.begin(),clamped.fillRects.end(),[](const auto& call){return call.rect.width>=0;}));
}

void testDocumentTabsKeepGeometryAndStatusAcrossHover() {
    oneui::Tabs tabs;
    tabs.setItems({L"Production",L"Database"});
    tabs.setSizingMode(oneui::TabsSizingMode::Compact);
    tabs.setItemWidthRange(160,210);
    tabs.setFrame({0,0,500,38});
    tabs.setClosable(true);
    tabs.setDocumentMode(true);
    tabs.setItemStatusColors({{54,214,155,255},{239,105,120,255}});
    RecordingCanvas before;
    tabs.paint(before);
    const auto a=tabs.itemTextFrame(1);
    const auto item=tabs.itemFrame(1);
    tabs.onMouseMove(oneui::MouseEvent{{item.x+20,19}});
    RecordingCanvas after;
    tabs.paint(after);
    const auto b=tabs.itemTextFrame(1);
    expectEqual("Document hover keeps text width", a.width==b.width ? 1:0,1);
    expectEqual("Document hover keeps text origin", a.x==b.x ? 1:0,1);
    expectEqual("Document draws both persistent status dots", static_cast<int>(after.fillEllipses.size()),2);
    expectEqual("Document status size", after.fillEllipses[0].rect.width==6 ? 1:0,1);
    expectEqual("Document does not draw outer frame", std::any_of(after.strokeRects.begin(),after.strokeRects.end(),[](const auto& c){return c.rect.width==500;}) ? 1:0,0);
    int closed=-1;tabs.setOnCloseRequested([&](int i){closed=i;});
    // The 24px target includes whitespace beyond the 13px close glyph.
    const oneui::Point close{item.x+item.width-28,19};
    tabs.onMouseMove(oneui::MouseEvent{close});tabs.onMouseDown(oneui::MouseEvent{close});tabs.onMouseUp(oneui::MouseEvent{close});
    expectEqual("Document close uses reserved 24px target",closed,1);
    tabs.setDisabled(true);closed=-1;
    tabs.onMouseDown(oneui::MouseEvent{close});tabs.onMouseUp(oneui::MouseEvent{close});
    expectEqual("Document disabled close ignored",closed,-1);
    tabs.setDisabled(false);
    tabs.setSelectedIndex(0);
    tabs.setFrame(oneui::Rect{0,0,220,38});
    RecordingCanvas clipped;
    tabs.paint(clipped);
    expectEqual("Document partial tab is counted as overflow",tabs.overflowItemCount(),1);
    expectEqual("Document partial tab is not painted",static_cast<int>(clipped.fillEllipses.size()),1);
    const auto partial=tabs.itemFrame(1);
    tabs.onMouseDown(oneui::MouseEvent{{partial.x+1,19}});
    tabs.onMouseUp(oneui::MouseEvent{{partial.x+1,19}});
    expectEqual("Document hidden partial tab cannot be clicked",tabs.selectedIndex(),0);
    tabs.onKeyDown(oneui::KeyEvent{oneui::Key::End});
    RecordingCanvas last;
    tabs.paint(last);
    expectEqual("Document hidden tab stays reachable by keyboard",tabs.selectedIndex(),1);

    tabs.setItems({L"A", L"A very long session name", L"B"});
    tabs.setItemWidthRange(100,210);
    tabs.setSelectedIndex(0);
    tabs.setFrame({0,0,250,38});
    RecordingCanvas packed; tabs.paint(packed);
    expectTrue("Document preserves logical order across overflow", tabs.itemFrame(1).x < tabs.itemFrame(2).x);
    tabs.onMouseWheel({{100,19},-10});
    tabs.paint(packed);
    expectTrue("Document wheel reveals the last tab",tabs.itemFrame(2).x+tabs.itemFrame(2).width<=250.5f);
    const float scrolled=tabs.itemFrame(2).x;
    tabs.paint(packed);
    expectNear("Repaint preserves document scroll",tabs.itemFrame(2).x,scrolled);
    const auto shortTab=tabs.itemFrame(2);
    tabs.onMouseDown(oneui::MouseEvent{{shortTab.x+20,19}});
    tabs.onMouseUp(oneui::MouseEvent{{shortTab.x+20,19}});
    expectEqual("Scrolled tab keeps its original session index",tabs.selectedIndex(),2);
    tabs.setSelectedIndex(1); tabs.paint(packed);
    expectTrue("Selecting a hidden long tab reserves its full width",tabs.itemFrame(1).width > 0);
    expectEqual("Selecting a long tab evicts the tail without clipping",tabs.overflowItemCount(),2);
}

void testTabsCompactUsesMeasuredContentWidths() {
    oneui::Tabs tabs;
    tabs.setItems({L"A", L"A much longer terminal title"});
    tabs.setFrame(oneui::Rect{0.0f, 0.0f, 600.0f, 32.0f});
    tabs.setSizingMode(oneui::TabsSizingMode::Compact);
    tabs.setItemWidthRange(72.0f, 240.0f);

    RecordingCanvas canvas;
    tabs.paint(canvas);

    expectEqual("Tabs compact measures every title", canvas.measureCalls >= 2 ? 1 : 0, 1);
    expectEqual(
        "Tabs compact first title leaves later toolbar space untouched",
        tabs.onMouseDown(oneui::MouseEvent{oneui::Point{260.0f, 16.0f}}) ? 1 : 0,
        0);
    tabs.onMouseDown(oneui::MouseEvent{oneui::Point{100.0f, 16.0f}});
    tabs.onMouseUp(oneui::MouseEvent{oneui::Point{100.0f, 16.0f}});
    expectEqual("Tabs compact measured offsets select second title", tabs.selectedIndex(), 1);
}

void testTabsCompactOverflowWheelAndKeyboardNavigation() {
    oneui::Tabs tabs;
    tabs.setItems({L"One", L"Two", L"Three", L"Four", L"Five"});
    tabs.setFrame(oneui::Rect{0.0f, 0.0f, 260.0f, 32.0f});
    tabs.setSizingMode(oneui::TabsSizingMode::Compact);
    tabs.setItemWidthRange(120.0f, 160.0f);

    const bool wheelHandled = tabs.onMouseWheel(
        oneui::MouseWheelEvent{oneui::Point{20.0f, 16.0f}, -3.0f});
    expectEqual("Tabs compact overflow wheel handled", wheelHandled ? 1 : 0, 1);
    tabs.onMouseDown(oneui::MouseEvent{oneui::Point{20.0f, 16.0f}});
    tabs.onMouseUp(oneui::MouseEvent{oneui::Point{20.0f, 16.0f}});
    expectEqual("Tabs compact scrolled hit testing", tabs.selectedIndex(), 1);

    tabs.onKeyDown(oneui::KeyEvent{oneui::Key::End});
    expectEqual("Tabs End selects final tab", tabs.selectedIndex(), 4);
    tabs.onKeyDown(oneui::KeyEvent{oneui::Key::Home});
    expectEqual("Tabs Home selects first tab", tabs.selectedIndex(), 0);
}

void testTabsContextMenuReportsStableTarget() {
    oneui::Tabs tabs;
    tabs.setItems({L"One", L"Two", L"Three"});
    tabs.setFrame(oneui::Rect{0.0f, 0.0f, 300.0f, 32.0f});

    int requested = -1;
    oneui::Point requestedAt{};
    tabs.setOnContextMenuRequested([&](int index, oneui::Point point) {
        requested = index;
        requestedAt = point;
    });

    tabs.onMouseDown(oneui::MouseEvent{oneui::Point{150.0f, 16.0f}, oneui::MouseButton::Right});
    tabs.onMouseUp(oneui::MouseEvent{oneui::Point{150.0f, 16.0f}, oneui::MouseButton::Right});

    expectEqual("Tabs context menu target", requested, 1);
    expectEqual("Tabs context menu preserves pointer x", static_cast<int>(requestedAt.x), 150);
}

void testTabsReorderReportsRequestWithoutMutatingSelection() {
    oneui::Tabs tabs;
    tabs.setItems({L"One", L"Two", L"Three"});
    tabs.setFrame(oneui::Rect{0.0f, 0.0f, 300.0f, 32.0f});
    tabs.setSelectedIndex(1);
    tabs.setReorderEnabled(true);

    int source = -1;
    int target = -1;
    tabs.setOnReorderRequested([&](int nextSource, int nextTarget) {
        source = nextSource;
        target = nextTarget;
    });

    tabs.onMouseDown(oneui::MouseEvent{oneui::Point{50.0f, 16.0f}});
    tabs.onMouseMove(oneui::MouseEvent{oneui::Point{250.0f, 16.0f}});
    tabs.onMouseUp(oneui::MouseEvent{oneui::Point{250.0f, 16.0f}});

    expectEqual("Tabs reorder source", source, 0);
    expectEqual("Tabs reorder target", target, 2);
    expectEqual("Tabs reorder keeps controlled selection", tabs.selectedIndex(), 1);
}

void testTabsDragOutHandsGestureToOwnerUntilRelease() {
    oneui::Tabs tabs;
    tabs.setItems({L"One", L"Two", L"Three"});
    tabs.setFrame(oneui::Rect{0.0f, 0.0f, 300.0f, 32.0f});
    tabs.setReorderEnabled(true);
    int reordered = 0;
    tabs.setOnReorderRequested([&](int, int) { ++reordered; });
    std::vector<std::pair<int, int>> events;
    float lastY = 0.0f;
    tabs.setOnTabDragOut([&](int index, int phase, oneui::Point point) {
        events.push_back({index, phase});
        lastY = point.y;
    });

    tabs.onMouseDown(oneui::MouseEvent{oneui::Point{150.0f, 16.0f}});
    tabs.onMouseMove(oneui::MouseEvent{oneui::Point{160.0f, 20.0f}});
    tabs.onMouseMove(oneui::MouseEvent{oneui::Point{160.0f, 120.0f}});
    tabs.onMouseMove(oneui::MouseEvent{oneui::Point{60.0f, 16.0f}});
    tabs.onMouseUp(oneui::MouseEvent{oneui::Point{60.0f, 240.0f}});

    expectEqual("Tabs drag-out reports start, moves and drop", static_cast<int>(events.size()), 4);
    expectEqual("Tabs drag-out source", events.front().first, 1);
    expectEqual("Tabs drag-out starts", events[0].second, 0);
    expectEqual("Tabs drag-out keeps reporting inside the strip", events[2].second, 1);
    expectEqual("Tabs drag-out drops", events.back().second, 2);
    expectEqual("Tabs drag-out drop position", static_cast<int>(lastY), 240);
    expectEqual("Tabs drag-out does not reorder", reordered, 0);

    events.clear();
    tabs.onMouseDown(oneui::MouseEvent{oneui::Point{50.0f, 16.0f}});
    tabs.onMouseMove(oneui::MouseEvent{oneui::Point{50.0f, 90.0f}});
    tabs.clearInteractionState();
    expectEqual("Tabs drag-out cancels on interaction reset", events.back().second, 3);
}

void testTabsPaintOptionalLeadingIconsWithoutCrowdingText() {
    oneui::Tabs tabs;
    tabs.setItems({L"SSH - production", L"Local shell"});
    tabs.setItemIcons({oneui::IconSymbol::Terminal, std::nullopt});
    tabs.setFrame(oneui::Rect{0.0f, 0.0f, 360.0f, 32.0f});
    tabs.setSizingMode(oneui::TabsSizingMode::Compact);
    tabs.setItemWidthRange(160.0f, 180.0f);

    RecordingCanvas canvas;
    tabs.paint(canvas);

    expectEqual("Tabs leading icon paints native primitives", canvas.lines.empty() ? 0 : 1, 1);
    expectEqual("Tabs leading icons keep both labels", static_cast<int>(canvas.texts.size()), 2);
    if (canvas.texts.size() == 2) {
        expectEqual(
            "Tabs icon reserves leading label space",
            canvas.texts[0].rect.x >= 28.0f ? 1 : 0,
            1);
    }
}

void testRadioGroupNoopOnChanged() {
    oneui::RadioGroup group;
    group.setItems({L"One", L"Two", L"Three"});
    int changes = 0;
    group.setOnChanged([&](int) {
        ++changes;
    });

    group.setSelectedIndex(2);
    changes = 0;
    group.setSelectedIndex(2);

    expectEqual("RadioGroup same-value setSelectedIndex", changes, 0);
}

void testLongSelectScrollsWithinViewportAndRevealsKeyboardSelection() {
    oneui::Select select;
    select.setFrame({20.0f, 20.0f, 200.0f, 32.0f});
    std::vector<std::wstring> items;
    for (int i = 0; i < 100; ++i) { items.push_back(L"Option " + std::to_wstring(i)); }
    select.setItems(items);
    RecordingCanvas canvas;
    canvas.viewportOverride = oneui::Rect{0.0f,0.0f,800.0f,700.0f};
    select.paint(canvas);
    select.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    RecordingCanvas opened;
    opened.viewportOverride = canvas.viewportOverride;
    select.paint(opened);
    expectTrue("Long select limits rendered rows", opened.texts.size() <= 9);
    expectTrue("Long select handles wheel", select.onMouseWheel({{30.0f,65.0f},-2.0f}));
    select.onMouseDown({{30.0f,65.0f}});
    select.onMouseUp({{30.0f,65.0f}});
    expectEqual("Wheel exposes later options", select.selectedIndex(),6);
    select.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    select.onKeyDown(oneui::KeyEvent{oneui::Key::End});
    RecordingCanvas atEnd;
    atEnd.viewportOverride = canvas.viewportOverride;
    select.paint(atEnd);
    expectTrue("End option is painted", std::any_of(atEnd.texts.begin(),atEnd.texts.end(),[](const auto& call){return call.text==L"Option 99";}));
    select.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    expectEqual("End commits last option",select.selectedIndex(),99);
    select.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    select.onKeyDown(oneui::KeyEvent{oneui::Key::Home});
    select.onKeyDown(oneui::KeyEvent{oneui::Key::Escape});
    expectEqual("Escape preserves long select value",select.selectedIndex(),99);
}

void testOpenSelectOwnsTooltipAndPaintBoundsOfItsPopup() {
    auto parent = std::make_shared<oneui::View>();
    parent->setFrame({0.0f, 0.0f, 400.0f, 60.0f});
    parent->setTooltip(L"toolbar summary");
    auto select = std::make_shared<oneui::Select>();
    select->setFrame({20.0f, 14.0f, 200.0f, 32.0f});
    select->setItems({L"All", L"SSH", L"RDP", L"VNC"});
    parent->add(select);
    RecordingCanvas canvas;
    canvas.viewportOverride = oneui::Rect{0.0f, 0.0f, 800.0f, 600.0f};
    parent->paint(canvas);
    expectTrue("Closed select keeps parent tooltip", parent->tooltipAt({300.0f, 30.0f}) != nullptr);
    expectNear("Closed select paints only its field", select->paintBounds().height, 32.0f);
    select->onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    parent->paint(canvas);
    const oneui::Point inPopup{40.0f, 90.0f};
    expectTrue("Open select popup is hit through the parent", parent->hitTest(inPopup));
    expectTrue("Open select popup hides the parent tooltip", parent->tooltipAt(inPopup) == nullptr);
    expectTrue("Open select paint bounds cover its popup", select->paintBounds().height > 100.0f);
}

void testSelectNoopOnChanged() {
    oneui::Select select;
    select.setItems({L"One", L"Two", L"Three"});
    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    select.setSelectedIndex(1);
    changes = 0;
    select.setSelectedIndex(1);

    expectEqual("Select same-value setSelectedIndex", changes, 0);
}

void testListNoopOnChanged() {
    oneui::List list;
    list.setItems({
        oneui::ListItem{L"One", L"First"},
        oneui::ListItem{L"Two", L"Second"},
        oneui::ListItem{L"Three", L"Third"},
    });
    int changes = 0;
    list.setOnChanged([&](int) {
        ++changes;
    });

    list.setSelectedIndex(1);
    changes = 0;
    list.setSelectedIndex(1);

    expectEqual("List same-value setSelectedIndex", changes, 0);
}

void testListSupportsOptionalSelection() {
    oneui::List list;
    list.setItems({
        oneui::ListItem{L"One", L"First"},
        oneui::ListItem{L"Two", L"Second"},
    });
    list.setSelectionRequired(false);
    list.setSelectedIndex(-1);

    expectEqual("Optional List preserves no selection", list.selectedIndex(), -1);

    list.setSelectionRequired(true);
    expectEqual("Required List restores the first selection", list.selectedIndex(), 0);
}

void testBoundListSelectedIndex() {
    oneui::State<int> selected(0);
    oneui::List list;
    list.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 90.0f});
    list.setItems({
        oneui::ListItem{L"One", L"First"},
        oneui::ListItem{L"Two", L"Second"},
        oneui::ListItem{L"Three", L"Third"},
    });
    list.bindSelectedIndex(selected);

    int changes = 0;
    list.setOnChanged([&](int) {
        ++changes;
    });

    const oneui::MouseEvent thirdRow{oneui::Point{20.0f, 75.0f}};
    list.onMouseDown(thirdRow);
    list.onMouseUp(thirdRow);

    expectEqual("List mouse updates bound selectedIndex", selected.get(), 2);
    expectEqual("List mouse emits onChanged once", changes, 1);

    list.onKeyDown(oneui::KeyEvent{oneui::Key::Up});
    expectEqual("List Up updates bound selectedIndex", selected.get(), 1);
    expectEqual("List Up emits onChanged once", changes, 2);

    list.onKeyDown(oneui::KeyEvent{oneui::Key::Down});
    expectEqual("List Down updates bound selectedIndex", selected.get(), 2);
    expectEqual("List Down emits onChanged once", changes, 3);

    list.onKeyDown(oneui::KeyEvent{oneui::Key::Down});
    expectEqual("List Down at end keeps bound selectedIndex", selected.get(), 2);
    expectEqual("List Down at end skips duplicate onChanged", changes, 3);
}

void testBoundSelectEffectiveNoopOnChanged() {
    oneui::State<int> selected(99);
    oneui::Select select;
    select.setItems({L"One", L"Two", L"Three"});
    select.bindSelectedIndex(selected);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    select.setSelectedIndex(2);

    expectEqual("Select bound same effective setSelectedIndex", changes, 0);
}

void testSelectSetItemsShrinkClampsAndEmitsOnce() {
    oneui::Select select;
    select.setItems({L"One", L"Two", L"Three"});
    select.setSelectedIndex(2);

    int changes = 0;
    int lastIndex = -1;
    select.setOnChanged([&](int index) {
        ++changes;
        lastIndex = index;
    });

    select.setItems({L"One"});

    expectEqual("Select setItems shrink clamps selectedIndex", select.selectedIndex(), 0);
    expectEqual("Select setItems shrink emits once", changes, 1);
    expectEqual("Select setItems shrink emits clamped index", lastIndex, 0);
}

void testBoundSelectSetItemsShrinkUpdatesStateAndEmitsOnce() {
    oneui::State<int> selected(2);
    oneui::Select select;
    select.setItems({L"One", L"Two", L"Three"});
    select.bindSelectedIndex(selected);

    int changes = 0;
    int lastIndex = -1;
    select.setOnChanged([&](int index) {
        ++changes;
        lastIndex = index;
    });

    select.setItems({L"One"});

    expectEqual("Bound Select setItems shrink updates state", selected.get(), 0);
    expectEqual("Bound Select setItems shrink emits once", changes, 1);
    expectEqual("Bound Select setItems shrink emits clamped index", lastIndex, 0);
}

void testSelectSetItemsSameEffectiveIndexDoesNotEmit() {
    oneui::Select select;
    select.setItems({L"One", L"Two", L"Three"});
    select.setSelectedIndex(1);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    select.setItems({L"Uno", L"Dos", L"Tres"});

    expectEqual("Select setItems same effective index preserves selectedIndex", select.selectedIndex(), 1);
    expectEqual("Select setItems same effective index skips onChanged", changes, 0);
}

void testSelectSetItemsEmptyClosesAndEmitsWhenSelectionChanges() {
    oneui::State<int> selected(2);
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.bindSelectedIndex(selected);

    int changes = 0;
    int lastIndex = -1;
    select.setOnChanged([&](int index) {
        ++changes;
        lastIndex = index;
    });

    const oneui::MouseEvent fieldClick{oneui::Point{10.0f, 10.0f}};
    const oneui::Point optionPoint{10.0f, 79.0f};
    select.onMouseDown(fieldClick);
    select.onMouseUp(fieldClick);
    expectEqual("Select setItems empty starts above siblings", select.paintsAboveSiblings() ? 1 : 0, 1);

    select.setItems({});

    expectEqual("Select setItems empty updates state", selected.get(), 0);
    expectEqual("Select setItems empty emits once", changes, 1);
    expectEqual("Select setItems empty emits clamped index", lastIndex, 0);
    expectEqual("Select setItems empty closes popup", select.paintsAboveSiblings() ? 1 : 0, 0);
    expectEqual("Select setItems empty stops hit-testing dropdown", select.hitTest(optionPoint) ? 1 : 0, 0);
}

void testSelectFieldClickOpensWithoutCycling() {
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.setSelectedIndex(0);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    const oneui::MouseEvent fieldClick{oneui::Point{10.0f, 10.0f}};
    select.onMouseDown(fieldClick);
    select.onMouseUp(fieldClick);

    expectEqual("Select field click does not cycle selectedIndex", select.selectedIndex(), 0);
    expectEqual("Select field click does not emit onChanged", changes, 0);
}

void testSelectOptionClickSelectsExactlyOnce() {
    oneui::State<int> selected(0);
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.bindSelectedIndex(selected);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    const oneui::MouseEvent fieldClick{oneui::Point{10.0f, 10.0f}};
    const oneui::MouseEvent optionClick{oneui::Point{10.0f, 79.0f}};

    select.onMouseDown(fieldClick);
    select.onMouseUp(fieldClick);
    select.onMouseDown(optionClick);
    select.onMouseUp(optionClick);

    expectEqual("Select option click updates bound selectedIndex", selected.get(), 1);
    expectEqual("Select option click emits onChanged once", changes, 1);
}

void testSelectSameOptionClickDoesNotEmitOnChanged() {
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.setSelectedIndex(1);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    const oneui::MouseEvent fieldClick{oneui::Point{10.0f, 10.0f}};
    const oneui::MouseEvent sameOptionClick{oneui::Point{10.0f, 79.0f}};

    select.onMouseDown(fieldClick);
    select.onMouseUp(fieldClick);
    select.onMouseDown(sameOptionClick);
    select.onMouseUp(sameOptionClick);

    expectEqual("Select same option click preserves selectedIndex", select.selectedIndex(), 1);
    expectEqual("Select same option click does not emit onChanged", changes, 0);
    expectEqual("Select same option click closes popup", select.paintsAboveSiblings() ? 1 : 0, 0);
}

void testSelectSameHighlightedOptionCommitDoesNotEmitOnChanged() {
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.setSelectedIndex(1);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    select.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    select.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});

    expectEqual("Select same highlighted commit preserves selectedIndex", select.selectedIndex(), 1);
    expectEqual("Select same highlighted commit does not emit onChanged", changes, 0);
    expectEqual("Select same highlighted commit closes popup", select.paintsAboveSiblings() ? 1 : 0, 0);
}

void testDisabledSelectIgnoresMouseAndKeyboardEvents() {
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.setSelectedIndex(1);
    select.setDisabled(true);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    const oneui::MouseEvent fieldClick{oneui::Point{10.0f, 10.0f}};
    const oneui::MouseEvent optionClick{oneui::Point{10.0f, 79.0f}};

    expectEqual("Disabled Select does not hit-test field", select.hitTest(fieldClick.position) ? 1 : 0, 0);
    expectEqual("Disabled Select mouse-down not handled", select.onMouseDown(fieldClick) ? 1 : 0, 0);
    expectEqual("Disabled Select mouse-up not handled", select.onMouseUp(fieldClick) ? 1 : 0, 0);
    expectEqual("Disabled Select Enter not handled", select.onKeyDown(oneui::KeyEvent{oneui::Key::Enter}) ? 1 : 0, 0);
    expectEqual("Disabled Select Down not handled", select.onKeyDown(oneui::KeyEvent{oneui::Key::Down}) ? 1 : 0, 0);

    expectEqual("Disabled Select keeps selectedIndex after events", select.selectedIndex(), 1);
    expectEqual("Disabled Select events do not emit onChanged", changes, 0);
    expectEqual("Disabled Select events do not open popup", select.paintsAboveSiblings() ? 1 : 0, 0);
    expectEqual("Disabled Select does not hit-test dropdown", select.hitTest(optionClick.position) ? 1 : 0, 0);
}

void testBoundDisabledSelectIgnoresMouseAndKeyboardEvents() {
    oneui::State<bool> disabled(true);
    oneui::State<int> selected(1);
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.bindSelectedIndex(selected);
    select.bindDisabled(disabled);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    const oneui::MouseEvent fieldClick{oneui::Point{10.0f, 10.0f}};

    expectEqual("Bound disabled Select mouse-down not handled", select.onMouseDown(fieldClick) ? 1 : 0, 0);
    expectEqual("Bound disabled Select mouse-up not handled", select.onMouseUp(fieldClick) ? 1 : 0, 0);
    expectEqual("Bound disabled Select Space not handled", select.onKeyDown(oneui::KeyEvent{oneui::Key::Space}) ? 1 : 0, 0);
    expectEqual("Bound disabled Select keeps selectedIndex after events", selected.get(), 1);
    expectEqual("Bound disabled Select events do not emit onChanged", changes, 0);
    expectEqual("Bound disabled Select events do not open popup", select.paintsAboveSiblings() ? 1 : 0, 0);
}

void testSelectOptionHitRegionsSelectExpectedItems() {
    oneui::State<int> selected(0);
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.bindSelectedIndex(selected);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    const oneui::MouseEvent fieldClick{oneui::Point{10.0f, 10.0f}};
    const auto chooseOption = [&](float y) {
        const oneui::MouseEvent optionClick{oneui::Point{10.0f, y}};
        select.onMouseDown(fieldClick);
        select.onMouseUp(fieldClick);
        select.onMouseDown(optionClick);
        select.onMouseUp(optionClick);
    };

    chooseOption(109.0f);
    expectEqual("Select third option hit region selects item", selected.get(), 2);
    expectEqual("Select third option hit region emits once", changes, 1);

    chooseOption(49.0f);
    expectEqual("Select first option hit region selects item", selected.get(), 0);
    expectEqual("Select first option hit region emits once", changes, 2);

    chooseOption(79.0f);
    expectEqual("Select second option hit region selects item", selected.get(), 1);
    expectEqual("Select second option hit region emits once", changes, 3);
}

void testOpenSelectReceivesOptionClickAboveLaterSibling() {
    oneui::State<int> selected(0);
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 140.0f});

    auto select = std::make_shared<oneui::Select>();
    select->setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select->setItems({L"One", L"Two", L"Three"});
    select->bindSelectedIndex(selected);

    auto probe = std::make_shared<MouseUpProbe>();
    probe->setFrame(oneui::Rect{0.0f, 34.0f, 120.0f, 90.0f});

    int changes = 0;
    select->setOnChanged([&](int) {
        ++changes;
    });

    view.add(select);
    view.add(probe);

    const oneui::MouseEvent fieldClick{oneui::Point{10.0f, 10.0f}};
    const oneui::MouseEvent optionClick{oneui::Point{10.0f, 79.0f}};

    view.onMouseDown(fieldClick);
    view.onMouseUp(fieldClick);
    view.onMouseDown(optionClick);
    view.onMouseUp(optionClick);

    expectEqual("Open Select option click beats later sibling", selected.get(), 1);
    expectEqual("Open Select option click sibling mouse-up", probe->mouseUps, 0);
    expectEqual("Open Select option click emits once through View", changes, 1);
}

void testOpenSelectClosesOnBlankViewClick() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 260.0f, 140.0f});

    auto select = std::make_shared<oneui::Select>();
    select->setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select->setItems({L"One", L"Two", L"Three"});
    select->setSelectedIndex(1);
    int changes = 0;
    select->setOnChanged([&](int) {
        ++changes;
    });

    view.add(select);

    const oneui::MouseEvent fieldClick{oneui::Point{10.0f, 10.0f}};
    const oneui::MouseEvent blankClick{oneui::Point{220.0f, 110.0f}};

    view.onMouseDown(fieldClick);
    view.onMouseUp(fieldClick);
    expectEqual("Open Select blank click starts above siblings", select->paintsAboveSiblings() ? 1 : 0, 1);

    view.onMouseDown(blankClick);

    expectEqual("Open Select blank click closes popup", select->paintsAboveSiblings() ? 1 : 0, 0);
    expectEqual("Open Select blank click preserves selectedIndex", select->selectedIndex(), 1);
    expectEqual("Open Select blank click does not emit onChanged", changes, 0);
}

void testOpenSelectClosesWhenAnotherSelectOpens() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 300.0f, 140.0f});

    auto first = std::make_shared<oneui::Select>();
    first->setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    first->setItems({L"One", L"Two", L"Three"});
    first->setSelectedIndex(1);
    int firstChanges = 0;
    first->setOnChanged([&](int) {
        ++firstChanges;
    });

    auto second = std::make_shared<oneui::Select>();
    second->setFrame(oneui::Rect{150.0f, 0.0f, 120.0f, 30.0f});
    second->setItems({L"Alpha", L"Beta", L"Gamma"});

    view.add(first);
    view.add(second);

    const oneui::MouseEvent firstClick{oneui::Point{10.0f, 10.0f}};
    const oneui::MouseEvent secondClick{oneui::Point{160.0f, 10.0f}};

    view.onMouseDown(firstClick);
    view.onMouseUp(firstClick);
    expectEqual("First Select opens before second click", first->paintsAboveSiblings() ? 1 : 0, 1);

    view.onMouseDown(secondClick);
    view.onMouseUp(secondClick);

    expectEqual("First Select closes when second opens", first->paintsAboveSiblings() ? 1 : 0, 0);
    expectEqual("First Select outside click preserves selectedIndex", first->selectedIndex(), 1);
    expectEqual("First Select outside click does not emit onChanged", firstChanges, 0);
    expectEqual("Second Select opens after same click", second->paintsAboveSiblings() ? 1 : 0, 1);
}

void testOpenSelectOutsideControlClickPassesThrough() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 260.0f, 180.0f});

    auto select = std::make_shared<oneui::Select>();
    select->setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select->setItems({L"One", L"Two", L"Three"});
    select->setSelectedIndex(1);
    int changes = 0;
    select->setOnChanged([&](int) {
        ++changes;
    });

    auto probe = std::make_shared<MouseUpProbe>();
    probe->setFrame(oneui::Rect{160.0f, 80.0f, 80.0f, 40.0f});

    view.add(select);
    view.add(probe);

    const oneui::MouseEvent fieldClick{oneui::Point{10.0f, 10.0f}};
    const oneui::MouseEvent probeClick{oneui::Point{180.0f, 100.0f}};

    view.onMouseDown(fieldClick);
    view.onMouseUp(fieldClick);
    expectEqual("Open Select outside control starts above siblings", select->paintsAboveSiblings() ? 1 : 0, 1);

    view.onMouseDown(probeClick);
    view.onMouseUp(probeClick);

    expectEqual("Open Select outside control closes popup", select->paintsAboveSiblings() ? 1 : 0, 0);
    expectEqual("Open Select outside control preserves selectedIndex", select->selectedIndex(), 1);
    expectEqual("Open Select outside control does not emit onChanged", changes, 0);
    expectEqual("Open Select outside control receives mouse-up", probe->mouseUps, 1);
}

void testSelectKeyboardOpenDoesNotChangeSelection() {
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.setSelectedIndex(1);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    select.onKeyDown(oneui::KeyEvent{oneui::Key::Space});

    expectEqual("Select Space opens without selection change", select.selectedIndex(), 1);
    expectEqual("Select Space opens without onChanged", changes, 0);
}

void testSelectKeyboardHighlightThenCommitOnce() {
    oneui::State<int> selected(0);
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.bindSelectedIndex(selected);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    select.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    select.onKeyDown(oneui::KeyEvent{oneui::Key::Down});

    expectEqual("Select Down while open does not commit", selected.get(), 0);
    expectEqual("Select Down while open does not emit", changes, 0);

    select.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});

    expectEqual("Select Enter commits highlighted option", selected.get(), 1);
    expectEqual("Select Enter emits onChanged once", changes, 1);
}

void testSelectEscapeDismissesWithoutChangingSelection() {
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.setSelectedIndex(1);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    const oneui::Point optionPoint{10.0f, 79.0f};
    select.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    expectEqual("Select Escape starts above siblings", select.paintsAboveSiblings() ? 1 : 0, 1);
    expectEqual("Select Escape starts hit-testing dropdown", select.hitTest(optionPoint) ? 1 : 0, 1);

    select.onKeyDown(oneui::KeyEvent{oneui::Key::Down});
    select.onKeyDown(oneui::KeyEvent{oneui::Key::Escape});

    expectEqual("Select Escape preserves selectedIndex", select.selectedIndex(), 1);
    expectEqual("Select Escape does not emit onChanged", changes, 0);
    expectEqual("Select Escape stops painting above siblings", select.paintsAboveSiblings() ? 1 : 0, 0);
    expectEqual("Select Escape stops hit-testing dropdown", select.hitTest(optionPoint) ? 1 : 0, 0);
}

void testBoundSelectEscapeDismissesWithoutChangingSelection() {
    oneui::State<int> selected(1);
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.bindSelectedIndex(selected);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    const oneui::Point optionPoint{10.0f, 79.0f};
    select.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    expectEqual("Bound Select Escape starts above siblings", select.paintsAboveSiblings() ? 1 : 0, 1);
    expectEqual("Bound Select Escape starts hit-testing dropdown", select.hitTest(optionPoint) ? 1 : 0, 1);

    select.onKeyDown(oneui::KeyEvent{oneui::Key::Down});
    select.onKeyDown(oneui::KeyEvent{oneui::Key::Escape});

    expectEqual("Bound Select Escape preserves selectedIndex", selected.get(), 1);
    expectEqual("Bound Select Escape does not emit onChanged", changes, 0);
    expectEqual("Bound Select Escape stops painting above siblings", select.paintsAboveSiblings() ? 1 : 0, 0);
    expectEqual("Bound Select Escape stops hit-testing dropdown", select.hitTest(optionPoint) ? 1 : 0, 0);
}

void testSelectKeyboardOpenClosesWhenFocusLost() {
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.setSelectedIndex(1);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    const oneui::Point optionPoint{10.0f, 79.0f};
    select.onFocusChanged(true);
    select.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    expectEqual("Select focus loss starts above siblings", select.paintsAboveSiblings() ? 1 : 0, 1);
    expectEqual("Select focus loss starts hit-testing dropdown", select.hitTest(optionPoint) ? 1 : 0, 1);

    select.onKeyDown(oneui::KeyEvent{oneui::Key::Down});
    select.onFocusChanged(false);

    expectEqual("Select focus loss preserves selectedIndex", select.selectedIndex(), 1);
    expectEqual("Select focus loss does not emit onChanged", changes, 0);
    expectEqual("Select focus loss stops painting above siblings", select.paintsAboveSiblings() ? 1 : 0, 0);
    expectEqual("Select focus loss stops hit-testing dropdown", select.hitTest(optionPoint) ? 1 : 0, 0);
}

void testSelectLightDismissModelClosesWithoutCommit() {
    const auto expectDismiss = [](const std::string& name, const std::function<bool(oneui::Select&)>& dismiss) {
        oneui::Select select;
        select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
        select.setItems({L"One", L"Two", L"Three"});
        select.setSelectedIndex(1);

        int changes = 0;
        select.setOnChanged([&](int) {
            ++changes;
        });

        select.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
        select.onKeyDown(oneui::KeyEvent{oneui::Key::Down});
        expectEqual((name + " starts open").c_str(), select.paintsAboveSiblings() ? 1 : 0, 1);

        const bool handled = dismiss(select);

        expectEqual((name + " handled flag").c_str(), handled ? 1 : 0, name == "Select outside light-dismiss" ? 0 : 1);
        expectEqual((name + " preserves selection").c_str(), select.selectedIndex(), 1);
        expectEqual((name + " skips onChanged").c_str(), changes, 0);
        expectEqual((name + " closes popup").c_str(), select.paintsAboveSiblings() ? 1 : 0, 0);
        expectEqual((name + " stops option hit-test").c_str(), select.hitTest(oneui::Point{10.0f, 79.0f}) ? 1 : 0, 0);
    };

    expectDismiss("Select outside light-dismiss", [](oneui::Select& select) {
        return select.onMouseDown(oneui::MouseEvent{oneui::Point{200.0f, 100.0f}});
    });
    expectDismiss("Select Escape light-dismiss", [](oneui::Select& select) {
        return select.onKeyDown(oneui::KeyEvent{oneui::Key::Escape});
    });
    expectDismiss("Select focus-loss light-dismiss", [](oneui::Select& select) {
        return select.onFocusChanged(false);
    });
}

void expectOpenSelectCleanup(
    const std::string& name,
    const std::function<void(oneui::Select&)>& setup,
    const std::function<void(oneui::Select&)>& cleanup) {
    oneui::State<int> selected(0);
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.bindSelectedIndex(selected);
    setup(select);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    const oneui::MouseEvent fieldClick{oneui::Point{10.0f, 10.0f}};
    const oneui::MouseEvent optionClick{oneui::Point{10.0f, 79.0f}};

    select.onMouseDown(fieldClick);
    select.onMouseUp(fieldClick);
    expectEqual((name + " starts above siblings").c_str(), select.paintsAboveSiblings() ? 1 : 0, 1);
    expectEqual((name + " starts hit-testing dropdown").c_str(), select.hitTest(optionClick.position) ? 1 : 0, 1);

    cleanup(select);

    expectEqual((name + " stops painting above siblings").c_str(), select.paintsAboveSiblings() ? 1 : 0, 0);
    expectEqual((name + " stops hit-testing dropdown").c_str(), select.hitTest(optionClick.position) ? 1 : 0, 0);

    select.onMouseDown(optionClick);
    select.onMouseUp(optionClick);

    expectEqual((name + " former dropdown click does not select").c_str(), selected.get(), 0);
    expectEqual((name + " former dropdown click does not emit").c_str(), changes, 0);
}

void testSelectClosesWhenDisabled() {
    expectOpenSelectCleanup(
        "Select setDisabled(true)",
        [](oneui::Select&) {},
        [](oneui::Select& select) {
            select.setDisabled(true);
        });
}

void testSelectDisabledDuringOptionPressClearsPendingCommit() {
    oneui::State<int> selected(0);
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 30.0f});
    select.setItems({L"One", L"Two", L"Three"});
    select.bindSelectedIndex(selected);

    int changes = 0;
    select.setOnChanged([&](int) {
        ++changes;
    });

    const oneui::MouseEvent fieldClick{oneui::Point{10.0f, 10.0f}};
    const oneui::MouseEvent optionClick{oneui::Point{10.0f, 79.0f}};

    select.onMouseDown(fieldClick);
    select.onMouseUp(fieldClick);
    select.onMouseDown(optionClick);
    expectEqual("Select disabled during option press starts above siblings", select.paintsAboveSiblings() ? 1 : 0, 1);

    select.setDisabled(true);
    select.onMouseUp(optionClick);

    expectEqual("Select disabled during option press keeps selection", selected.get(), 0);
    expectEqual("Select disabled during option press skips onChanged", changes, 0);
    expectEqual("Select disabled during option press closes popup", select.paintsAboveSiblings() ? 1 : 0, 0);
    expectEqual("Select disabled during option press stops hit-testing dropdown", select.hitTest(optionClick.position) ? 1 : 0, 0);
}

void testSelectClosesWhenBoundDisabled() {
    oneui::State<bool> disabled(false);
    expectOpenSelectCleanup(
        "Select bound disabled true",
        [&](oneui::Select& select) {
            select.bindDisabled(disabled);
        },
        [&](oneui::Select&) {
            disabled.set(true);
        });
}

void testSelectClosesWhenHidden() {
    expectOpenSelectCleanup(
        "Select setVisible(false)",
        [](oneui::Select&) {},
        [](oneui::Select& select) {
            select.setVisible(false);
        });
}

void testSelectClosesWhenBoundHidden() {
    oneui::State<bool> visible(true);
    expectOpenSelectCleanup(
        "Select bound visible false",
        [&](oneui::Select& select) {
            select.bindVisible(visible);
        },
        [&](oneui::Select&) {
            visible.set(false);
        });
}

void testSelectClosesWhenFocusLost() {
    expectOpenSelectCleanup(
        "Select focus lost",
        [](oneui::Select& select) {
            select.onFocusChanged(true);
        },
        [](oneui::Select& select) {
            select.onFocusChanged(false);
        });
}

void testSelectClosesWhenItemsEmptied() {
    expectOpenSelectCleanup(
        "Select setItems empty",
        [](oneui::Select&) {},
        [](oneui::Select& select) {
            select.setItems({});
        });
}

void testPressedButtonDisabledBeforeMouseUpDoesNotClick() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 80.0f});

    auto button = std::make_shared<oneui::Button>(L"Save");
    button->setFrame(oneui::Rect{10.0f, 10.0f, 100.0f, 36.0f});

    int clicks = 0;
    button->setOnClick([&] {
        ++clicks;
    });

    view.add(button);
    const oneui::MouseEvent event{oneui::Point{20.0f, 20.0f}};

    view.onMouseDown(event);
    button->setDisabled(true);
    view.onMouseUp(event);

    expectEqual("Pressed Button disabled before mouse-up", clicks, 0);
}

void testPressedButtonHiddenBeforeMouseUpDoesNotClick() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 80.0f});

    auto button = std::make_shared<oneui::Button>(L"Save");
    button->setFrame(oneui::Rect{10.0f, 10.0f, 100.0f, 36.0f});

    int clicks = 0;
    button->setOnClick([&] {
        ++clicks;
    });

    view.add(button);
    const oneui::MouseEvent event{oneui::Point{20.0f, 20.0f}};

    view.onMouseDown(event);
    button->setVisible(false);
    view.onMouseUp(event);

    expectEqual("Pressed Button hidden before mouse-up", clicks, 0);
}

void testDisabledPressedChildDoesNotReceiveMouseUp() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 80.0f});

    auto probe = std::make_shared<MouseUpProbe>();
    probe->setFrame(oneui::Rect{10.0f, 10.0f, 100.0f, 36.0f});

    view.add(probe);
    const oneui::MouseEvent event{oneui::Point{20.0f, 20.0f}};

    view.onMouseDown(event);
    probe->setDisabled(true);
    view.onMouseUp(event);

    expectEqual("Disabled pressed child mouse-up dispatch", probe->mouseUps, 0);
}

void testHiddenPressedChildDoesNotReceiveMouseUp() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 80.0f});

    auto probe = std::make_shared<MouseUpProbe>();
    probe->setFrame(oneui::Rect{10.0f, 10.0f, 100.0f, 36.0f});

    view.add(probe);
    const oneui::MouseEvent event{oneui::Point{20.0f, 20.0f}};

    view.onMouseDown(event);
    probe->setVisible(false);
    view.onMouseUp(event);

    expectEqual("Hidden pressed child mouse-up dispatch", probe->mouseUps, 0);
}

void testViewClearChildrenClearsFocusedAndPressedChild() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 96.0f});

    auto button = std::make_shared<oneui::Button>(L"Save");
    button->setFrame(oneui::Rect{10.0f, 10.0f, 96.0f, 36.0f});
    auto probe = std::make_shared<MouseUpProbe>();
    probe->setFrame(oneui::Rect{120.0f, 10.0f, 96.0f, 36.0f});

    view.add(button);
    view.add(probe);
    view.onFocusChanged(true);
    button->setFocusVisible(true);

    const oneui::MouseEvent event{oneui::Point{130.0f, 20.0f}};
    view.onMouseDown(event);
    view.clearChildren();

    expectEqual("View clearChildren removes children", static_cast<int>(view.children().size()), 0);
    expectEqual("View clearChildren clears child focus", button->focused() ? 1 : 0, 0);
    expectEqual("View clearChildren clears child focus-visible", button->focusVisible() ? 1 : 0, 0);
    expectEqual("View clearChildren mouse-up ignored", view.onMouseUp(event) ? 1 : 0, 0);
    expectEqual("View clearChildren pressed child detached", probe->mouseUps, 0);
}

void testViewCanRequestFocusForNestedDescendant() {
    auto root = std::make_shared<oneui::View>();
    auto branch = std::make_shared<oneui::View>();
    auto field = std::make_shared<oneui::TextField>(L"Search");
    branch->add(field);
    root->add(branch);

    expectEqual("View requestFocus finds nested field", root->requestFocus(field.get(), true) ? 1 : 0, 1);
    expectEqual("View requestFocus focuses nested field", field->focused() ? 1 : 0, 1);
    expectEqual("View requestFocus keeps focus visible", field->focusVisible() ? 1 : 0, 1);
    expectEqual("View requestFocus routes text input", root->onTextInput(L'x') ? 1 : 0, 1);
    expectWideEqual("View requestFocus edits nested field", field->text(), L"x");
}

void testModalOverlayFitsSmallViewport() {
    oneui::OverlayHost host;
    host.setFrame(oneui::Rect{0, 0, 800, 700});
    auto dialog = std::make_shared<oneui::View>();
    host.addAnchoredOverlay(dialog, oneui::OverlayOptions::modal(),
                            oneui::Size{820, 760}, oneui::Insets{}, 1, 1);
    RecordingCanvas canvas;
    host.paint(canvas);
    const auto frame = dialog->frame();
    expectEqual("modal width fits viewport with edge breathing room", static_cast<int>(frame.width), 768);
    expectEqual("modal height fits viewport with edge breathing room", static_cast<int>(frame.height), 668);
    expectEqual("modal centered horizontally", static_cast<int>(frame.x), 16);
    expectEqual("modal centered vertically", static_cast<int>(frame.y), 16);
}

void testOverlayRequestsFocusInsidePopup() {
    oneui::OverlayHost root;
    auto popup = std::make_shared<oneui::Popup>();
    auto content = std::make_shared<oneui::View>();
    auto close = std::make_shared<oneui::Button>(L"Close");
    auto search = std::make_shared<oneui::TextField>(L"Search tags");
    content->add(close); content->add(search);
    popup->setContent(content); root.addOverlay(popup, 1); popup->setOpen(true);
    expectEqual("popup search can receive explicit focus", root.requestFocus(search.get(), true) ? 1 : 0, 1);
    expectEqual("popup search owns focus", search->focused() ? 1 : 0, 1);
    expectEqual("popup close no longer owns focus", close->focused() ? 1 : 0, 0);
    expectEqual("popup search receives typing", root.onTextInput(L'x') ? 1 : 0, 1);
    expectWideEqual("popup search contains typed text", search->text(), L"x");
    popup->setOpen(false);
    expectEqual("closed popup rejects focus", root.requestFocus(search.get(), true) ? 1 : 0, 0);
}

void testScrollViewPreservesFocusedControlNavigation() {
    oneui::ScrollView scroll;
    scroll.setFrame(oneui::Rect{0,0,200,80});
    auto content=std::make_shared<oneui::Stack>(oneui::StackDirection::Column);
    auto slider=std::make_shared<oneui::Slider>();
    auto button=std::make_shared<oneui::Button>(L"Other action");
    slider->setStep(0.1); slider->setValue(0.5);
    content->add(slider); content->add(button); scroll.setContent(content);
    scroll.setContentHeight(400); scroll.setScrollOffset(40);
    expectTrue("focus slider in scrolling form",scroll.requestFocus(slider.get(),true));
    const float before=scroll.scrollOffset();
    scroll.onKeyDown(oneui::KeyEvent{oneui::Key::Right});
    expectNear("arrow reaches slider inside scroll view",static_cast<float>(slider->value()),0.6f);
    scroll.onKeyDown(oneui::KeyEvent{oneui::Key::End});
    expectNear("End belongs to focused slider",static_cast<float>(slider->value()),1.0f);
    expectNear("handled control keys do not scroll container",scroll.scrollOffset(),before);
    scroll.requestFocus(button.get(),true);
    scroll.onKeyDown(oneui::KeyEvent{oneui::Key::Down});
    expectTrue("unhandled arrow still scrolls container",scroll.scrollOffset()>before);
}

void testLightDismissPopupTraversesNestedControlsAndWraps() {
    oneui::OverlayHost root;
    auto trigger = std::make_shared<oneui::Button>(L"Split");
    root.setContent(trigger);
    auto popup = std::make_shared<oneui::Popup>();
    auto scroll = std::make_shared<oneui::ScrollView>();
    auto content = std::make_shared<oneui::Stack>(oneui::StackDirection::Column);
    auto first = std::make_shared<oneui::Button>(L"Right");
    auto disabled = std::make_shared<oneui::Button>(L"Unavailable");
    auto last = std::make_shared<oneui::Button>(L"Below");
    disabled->setDisabled(true);
    int activated = 0;
    last->setOnClick([&] { ++activated; });
    content->add(first); content->add(disabled); content->add(last);
    scroll->setContent(content); popup->setContent(scroll);
    root.addOverlay(popup, 1); popup->setOpen(true);
    popup->setOnClosed([&] { root.requestFocus(trigger.get(), true); });
    expectTrue("composite popup initial focus", root.requestFocus(first.get(), true));
    auto focusLeaf = [&]() {
        auto child = root.activeFocusChild();
        while (child && child->activeFocusChild()) child = child->activeFocusChild();
        return child;
    };
    expectTrue("popup exposes the actual active focus chain", focusLeaf() == first);
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Tab});
    expectTrue("Tab traverses light-dismiss popup and skips disabled action", last->focused());
    expectTrue("popup focus chain follows Tab navigation", focusLeaf() == last);
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Tab});
    expectTrue("Tab wraps through nested ScrollView and Stack", first->focused());
    oneui::KeyEvent reverse{oneui::Key::Tab}; reverse.shift = true;
    root.onKeyDown(reverse);
    expectTrue("Shift Tab wraps to last popup action", last->focused());
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    expectEqual("Enter invokes the focused popup action", activated, 1);
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Escape});
    expectTrue("Escape closes popup", !popup->isOpen());
    expectTrue("Escape restores trigger focus", trigger->focused());
}

void testOverlayHostRoutesTooltipsThroughContentAndFloatingSurfaces() {
    oneui::OverlayHost host;
    host.setFrame({0, 0, 300, 200});
    auto content = std::make_shared<oneui::View>();
    content->setFrame({0, 0, 300, 200});
    auto button = std::make_shared<oneui::Button>(L"Search");
    button->setFrame({10, 10, 80, 32});
    button->setTooltip(L"Find in terminal");
    content->add(button);
    host.setContent(content);
    auto hint = host.tooltipAt({20, 20});
    expectTrue("OverlayHost reaches content tooltip", hint && *hint == L"Find in terminal");
    auto floating = std::make_shared<oneui::Button>(L"Float");
    floating->setFrame({0, 0, 100, 50});
    floating->setTooltip(L"Floating action");
    host.addOverlay(floating, 1);
    hint = host.tooltipAt({20, 20});
    expectTrue("Floating surface wins over covered content", hint && *hint == L"Floating action");
    floating->setDisabled(true);
    hint = host.tooltipAt({20, 20});
    expectTrue("Disabled decoration does not hide content hint", hint && *hint == L"Find in terminal");
    auto modal = std::make_shared<oneui::View>();
    modal->setFrame({150, 100, 100, 80});
    host.addOverlay(modal, oneui::OverlayOptions::modal(10));
    expectTrue("Modal blocks tooltips outside its bounds", host.tooltipAt({20, 20}) == nullptr);
}

void testViewTooltipUsesDeepestVisibleEnabledChild() {
    oneui::View root;
    root.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 120.0f});
    root.setTooltip(L"Workspace");

    auto branch = std::make_shared<oneui::View>();
    branch->setFrame(oneui::Rect{12.0f, 12.0f, 180.0f, 72.0f});
    branch->setTooltip(L"Toolbar");
    auto action = std::make_shared<oneui::Button>(L"");
    action->setFrame(oneui::Rect{20.0f, 20.0f, 36.0f, 32.0f});
    action->setTooltip(L"Refresh remote directory");
    branch->add(action);
    root.add(branch);

    const auto* deepest = root.tooltipAt(oneui::Point{28.0f, 28.0f});
    expectWideEqual("View tooltip resolves deepest child", deepest ? *deepest : L"", L"Refresh remote directory");

    action->setDisabled(true);
    const auto* fallback = root.tooltipAt(oneui::Point{28.0f, 28.0f});
    expectWideEqual("Disabled tooltip falls back to parent", fallback ? *fallback : L"", L"Toolbar");

    branch->setVisible(false);
    const auto* rootTooltip = root.tooltipAt(oneui::Point{28.0f, 28.0f});
    expectWideEqual("Hidden branch tooltip falls back to root", rootTooltip ? *rootTooltip : L"", L"Workspace");
}

void testViewMouseMoveDoesNotInvalidateSiblingsWhenHoverUnchanged() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 96.0f});

    auto first = std::make_shared<MouseMoveProbe>();
    first->setFrame(oneui::Rect{10.0f, 10.0f, 80.0f, 36.0f});
    auto second = std::make_shared<MouseMoveProbe>();
    second->setFrame(oneui::Rect{110.0f, 10.0f, 80.0f, 36.0f});

    view.add(first);
    view.add(second);

    int invalidations = 0;
    view.setInvalidator([&] {
        ++invalidations;
    });

    const oneui::MouseEvent event{oneui::Point{20.0f, 20.0f}};
    expectEqual("View first hover move is handled", view.onMouseMove(event) ? 1 : 0, 1);
    expectEqual("View first hover move invalidates hovered child", invalidations > 0 ? 1 : 0, 1);

    invalidations = 0;
    expectEqual("View repeated hover move is unchanged", view.onMouseMove(event) ? 1 : 0, 0);
    expectEqual("View repeated hover move does not invalidate siblings", invalidations, 0);
}

void testViewMouseMoveKeepsSingleHoveredChild() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 260.0f, 96.0f});

    auto first = std::make_shared<MouseMoveProbe>();
    first->setFrame(oneui::Rect{10.0f, 10.0f, 80.0f, 36.0f});
    auto second = std::make_shared<MouseMoveProbe>();
    second->setFrame(oneui::Rect{100.0f, 10.0f, 80.0f, 36.0f});
    auto third = std::make_shared<MouseMoveProbe>();
    third->setFrame(oneui::Rect{190.0f, 10.0f, 60.0f, 36.0f});

    view.add(first);
    view.add(second);
    view.add(third);

    view.onMouseMove(oneui::MouseEvent{oneui::Point{20.0f, 20.0f}});
    expectEqual("Only first child hovered initially", first->hovered ? 1 : 0, 1);
    expectEqual("Second child not hovered initially", second->hovered ? 1 : 0, 0);
    expectEqual("Third child not hovered initially", third->hovered ? 1 : 0, 0);

    view.onMouseMove(oneui::MouseEvent{oneui::Point{110.0f, 20.0f}});
    expectEqual("First child hover cleared", first->hovered ? 1 : 0, 0);
    expectEqual("Only second child hovered", second->hovered ? 1 : 0, 1);
    expectEqual("Third child still not hovered", third->hovered ? 1 : 0, 0);

    view.onMouseMove(oneui::MouseEvent{oneui::Point{200.0f, 20.0f}});
    expectEqual("Second child hover cleared", second->hovered ? 1 : 0, 0);
    expectEqual("Only third child hovered", third->hovered ? 1 : 0, 1);
}

void testViewMouseMoveSweepInvalidatesOnlyExitAndEnter() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 320.0f, 96.0f});

    for (int index = 0; index < 4; ++index) {
        auto probe = std::make_shared<MouseMoveProbe>();
        probe->setFrame(oneui::Rect{10.0f + static_cast<float>(index) * 76.0f, 10.0f, 64.0f, 36.0f});
        view.add(probe);
    }

    int invalidations = 0;
    view.setInvalidator([&] {
        ++invalidations;
    });

    view.onMouseMove(oneui::MouseEvent{oneui::Point{20.0f, 20.0f}});
    expectEqual("Sweep first enter invalidations", invalidations, 1);

    invalidations = 0;
    view.onMouseMove(oneui::MouseEvent{oneui::Point{96.0f, 20.0f}});
    expectEqual("Sweep second enter invalidates exit and enter only", invalidations, 2);

    invalidations = 0;
    view.onMouseMove(oneui::MouseEvent{oneui::Point{172.0f, 20.0f}});
    expectEqual("Sweep third enter invalidates exit and enter only", invalidations, 2);

    invalidations = 0;
    expectEqual("Sweep leaving controls reports hover exit", view.onMouseMove(oneui::MouseEvent{oneui::Point{300.0f, 80.0f}}) ? 1 : 0, 1);
    expectEqual("Sweep leaving controls invalidates previous only", invalidations, 1);

    invalidations = 0;
    expectEqual("Sweep repeated blank move is unchanged", view.onMouseMove(oneui::MouseEvent{oneui::Point{300.0f, 80.0f}}) ? 1 : 0, 0);
    expectEqual("Sweep repeated blank move does not invalidate", invalidations, 0);
}

void testViewPropagatesChildDirtyRectWithoutFullInvalidation() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 320.0f, 120.0f});

    auto probe = std::make_shared<PaintProbe>();
    probe->setFrame(oneui::Rect{24.0f, 32.0f, 88.0f, 40.0f});
    view.add(probe);

    int fullInvalidations = 0;
    std::vector<oneui::Rect> dirtyRects;
    view.setInvalidator([&] {
        ++fullInvalidations;
    });
    view.setRectInvalidator([&](oneui::Rect rect) {
        dirtyRects.push_back(rect);
    });

    probe->requestPaintInvalidation();

    expectEqual("Child dirty rect avoids full invalidation", fullInvalidations, 0);
    expectEqual("Child dirty rect propagated once", static_cast<int>(dirtyRects.size()), 1);
    if (!dirtyRects.empty()) {
        expectRect("Child dirty rect value", dirtyRects.front(), oneui::Rect{24.0f, 32.0f, 88.0f, 40.0f});
    }
}

void testViewPaintSkipsChildrenOutsideClipBounds() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 320.0f, 160.0f});

    auto first = std::make_shared<PaintProbe>();
    first->setFrame(oneui::Rect{10.0f, 10.0f, 80.0f, 40.0f});
    auto second = std::make_shared<PaintProbe>();
    second->setFrame(oneui::Rect{120.0f, 10.0f, 80.0f, 40.0f});
    auto third = std::make_shared<PaintProbe>();
    third->setFrame(oneui::Rect{230.0f, 10.0f, 80.0f, 40.0f});

    view.add(first);
    view.add(second);
    view.add(third);

    RecordingCanvas canvas;
    canvas.clipOverride = oneui::Rect{116.0f, 6.0f, 92.0f, 52.0f};
    view.paint(canvas);

    expectEqual("Clip culling skips first sibling", first->paintCalls, 0);
    expectEqual("Clip culling paints intersecting sibling", second->paintCalls, 1);
    expectEqual("Clip culling skips third sibling", third->paintCalls, 0);
}

void testViewCursorDelegatesToTopmostInteractiveChild() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 320.0f, 120.0f});

    auto textField = std::make_shared<oneui::TextField>(L"Name");
    textField->setFrame(oneui::Rect{10.0f, 10.0f, 120.0f, 36.0f});
    auto button = std::make_shared<oneui::Button>(L"Connect");
    button->setFrame(oneui::Rect{150.0f, 10.0f, 96.0f, 36.0f});

    view.add(textField);
    view.add(button);

    expectEqual("View text field cursor", static_cast<int>(view.cursor(oneui::Point{20.0f, 20.0f})), static_cast<int>(oneui::CursorKind::Text));
    expectEqual("View button cursor", static_cast<int>(view.cursor(oneui::Point{160.0f, 20.0f})), static_cast<int>(oneui::CursorKind::Pointer));
    expectEqual("View empty cursor", static_cast<int>(view.cursor(oneui::Point{280.0f, 80.0f})), static_cast<int>(oneui::CursorKind::Default));

    textField->setReadOnly(true);
    expectEqual("Read-only text field cursor", static_cast<int>(view.cursor(oneui::Point{20.0f, 20.0f})), static_cast<int>(oneui::CursorKind::Default));

    auto tabs = std::make_shared<oneui::Tabs>();
    tabs->setItems({L"Overview", L"Processes"});
    tabs->setFrame(oneui::Rect{10.0f, 52.0f, 220.0f, 30.0f});
    expectEqual("Tabs item cursor", static_cast<int>(tabs->cursor(oneui::Point{30.0f, 65.0f})), static_cast<int>(oneui::CursorKind::Pointer));

    auto dragHandle = std::make_shared<oneui::DragHandle>();
    dragHandle->setFrame(oneui::Rect{10.0f, 88.0f, 200.0f, 40.0f});
    dragHandle->setOnActivated([](const oneui::MouseEvent&) {});
    expectEqual("Clickable DragHandle cursor", static_cast<int>(dragHandle->cursor(oneui::Point{50.0f, 100.0f})), static_cast<int>(oneui::CursorKind::Pointer));

    auto checkbox = std::make_shared<oneui::Checkbox>(L"Enable");
    checkbox->setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 24.0f});
    expectEqual("Checkbox cursor", static_cast<int>(checkbox->cursor(oneui::Point{20.0f, 12.0f})), static_cast<int>(oneui::CursorKind::Pointer));

    auto select = std::make_shared<oneui::Select>();
    select->setItems({L"One", L"Two"});
    select->setFrame(oneui::Rect{0.0f, 0.0f, 140.0f, 32.0f});
    expectEqual("Select cursor", static_cast<int>(select->cursor(oneui::Point{20.0f, 16.0f})), static_cast<int>(oneui::CursorKind::Pointer));

    auto slider = std::make_shared<oneui::Slider>();
    slider->setFrame(oneui::Rect{0.0f, 0.0f, 140.0f, 24.0f});
    expectEqual("Slider cursor", static_cast<int>(slider->cursor(oneui::Point{40.0f, 12.0f})), static_cast<int>(oneui::CursorKind::Pointer));

    auto radio = std::make_shared<oneui::RadioGroup>();
    radio->setItems({L"A", L"B"});
    radio->setFrame(oneui::Rect{0.0f, 0.0f, 140.0f, 48.0f});
    expectEqual("RadioGroup cursor", static_cast<int>(radio->cursor(oneui::Point{20.0f, 12.0f})), static_cast<int>(oneui::CursorKind::Pointer));

    auto table = std::make_shared<oneui::Table>();
    table->setColumns({{L"Name", 0.0f}, {L"Size", 80.0f}, {L"Time", 100.0f}});
    table->setColumnLayout(std::vector<float>{0.0f, 80.0f});
    table->setRows({{L"very_long_production_binary_name_v2.tar.gz", L"16.1 MiB", L"04-15 17:17"}});
    table->setHeaderHeight(26.0f);
    table->setRowHeight(28.0f);
    table->setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 120.0f});
    const auto* rowHint = table->tooltipAt(oneui::Point{30.0f, 36.0f});
    expectTrue("Table row tooltip synthesizes full filename and hidden columns",
               rowHint && rowHint->find(L"very_long_production_binary_name_v2.tar.gz") != std::wstring::npos &&
               rowHint->find(L"04-15 17:17") != std::wstring::npos);
}

void testFormFieldCursorDelegatesToEditableChild() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 320.0f, 140.0f});

    auto field = std::make_shared<oneui::FormField>();
    field->setLabel(L"Device code");
    field->setFrame(oneui::Rect{10.0f, 10.0f, 180.0f, 70.0f});
    auto textField = std::make_shared<oneui::TextField>(L"Enter code");
    field->setChild(textField);
    view.add(field);

    expectEqual("FormField label cursor remains default", static_cast<int>(view.cursor(oneui::Point{18.0f, 16.0f})), static_cast<int>(oneui::CursorKind::Default));
    expectEqual("FormField editable child cursor", static_cast<int>(view.cursor(oneui::Point{18.0f, 42.0f})), static_cast<int>(oneui::CursorKind::Text));

    textField->setReadOnly(true);
    expectEqual("FormField read-only child cursor", static_cast<int>(view.cursor(oneui::Point{18.0f, 42.0f})), static_cast<int>(oneui::CursorKind::Default));
}

void testOverlayHostCursorDelegatesToContentAndOverlay() {
    oneui::OverlayHost host;
    host.setFrame(oneui::Rect{0.0f, 0.0f, 420.0f, 180.0f});

    auto content = std::make_shared<oneui::View>();
    content->setFrame(oneui::Rect{0.0f, 0.0f, 420.0f, 180.0f});
    auto textField = std::make_shared<oneui::TextField>(L"Device code");
    textField->setFrame(oneui::Rect{24.0f, 24.0f, 220.0f, 36.0f});
    auto button = std::make_shared<oneui::Button>(L"Connect");
    button->setFrame(oneui::Rect{260.0f, 24.0f, 96.0f, 36.0f});
    content->add(textField);
    content->add(button);
    host.setContent(content);

    expectEqual("OverlayHost content text field cursor", static_cast<int>(host.cursor(oneui::Point{32.0f, 36.0f})), static_cast<int>(oneui::CursorKind::Text));
    expectEqual("OverlayHost content button cursor", static_cast<int>(host.cursor(oneui::Point{280.0f, 36.0f})), static_cast<int>(oneui::CursorKind::Pointer));

    auto overlay = std::make_shared<oneui::Button>(L"Overlay");
    overlay->setFrame(oneui::Rect{20.0f, 100.0f, 120.0f, 36.0f});
    host.addOverlay(overlay, 1);
    expectEqual("OverlayHost overlay cursor", static_cast<int>(host.cursor(oneui::Point{32.0f, 112.0f})), static_cast<int>(oneui::CursorKind::Pointer));
}

void testClearInteractionStateSkipsIdleInteractiveControls() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 320.0f, 120.0f});

    auto first = std::make_shared<oneui::Button>(L"First");
    first->setFrame(oneui::Rect{10.0f, 10.0f, 96.0f, 36.0f});
    auto second = std::make_shared<oneui::Button>(L"Second");
    second->setFrame(oneui::Rect{120.0f, 10.0f, 96.0f, 36.0f});
    view.add(first);
    view.add(second);

    int invalidations = 0;
    view.setInvalidator([&] {
        ++invalidations;
    });

    first->clearInteractionState();
    expectEqual("Idle button clearInteractionState skips invalidation", invalidations, 0);

    view.onMouseMove(oneui::MouseEvent{oneui::Point{20.0f, 20.0f}});
    invalidations = 0;
    first->clearInteractionState();
    expectEqual("Hovered button clearInteractionState invalidates once", invalidations, 1);
}

void testViewPropagatesAnimationSchedulerToInteractiveChildren() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 96.0f});

    int scheduledFrames = 0;
    view.setAnimationScheduler([&] {
        ++scheduledFrames;
    });

    auto button = std::make_shared<oneui::Button>(L"Save");
    button->setFrame(oneui::Rect{10.0f, 10.0f, 96.0f, 36.0f});
    view.add(button);

    expectEqual("View animation scheduler initially idle", scheduledFrames, 0);
    expectEqual("Button hover starts animation through View", view.onMouseMove(oneui::MouseEvent{oneui::Point{20.0f, 20.0f}}) ? 1 : 0, 1);
    expectEqual("View animation scheduler reached child", scheduledFrames > 0 ? 1 : 0, 1);
}

void testCompositeControlsUpdateBaseFocusState() {
    oneui::Tile tile(L"Recent", L"123");
    tile.onFocusChanged(true);
    expectEqual("Tile focus changed sets base focus", tile.focused() ? 1 : 0, 1);
    tile.onFocusChanged(false);
    expectEqual("Tile focus changed clears base focus", tile.focused() ? 1 : 0, 0);

    oneui::Toast toast(L"Notice", L"Message");
    toast.onFocusChanged(true);
    expectEqual("Toast focus changed sets base focus", toast.focused() ? 1 : 0, 1);
    toast.onFocusChanged(false);
    expectEqual("Toast focus changed clears base focus", toast.focused() ? 1 : 0, 0);

    oneui::StatusStrip strip(L"Status", L"Ready");
    strip.onFocusChanged(true);
    expectEqual("StatusStrip focus changed sets base focus", strip.focused() ? 1 : 0, 1);
    strip.onFocusChanged(false);
    expectEqual("StatusStrip focus changed clears base focus", strip.focused() ? 1 : 0, 0);
}

void testButtonMouseFocusIsNotFocusVisible() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 80.0f});

    auto button = std::make_shared<oneui::Button>(L"Save");
    button->setFrame(oneui::Rect{10.0f, 10.0f, 100.0f, 36.0f});
    view.add(button);

    const oneui::MouseEvent event{oneui::Point{20.0f, 20.0f}};
    view.onMouseDown(event);

    expectEqual("Button mouse focus focused", button->focused() ? 1 : 0, 1);
    expectEqual("Button mouse focus is not focus-visible", button->focusVisible() ? 1 : 0, 0);
}

void testButtonKeyboardFocusVisibleAndActivates() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 260.0f, 80.0f});

    auto first = std::make_shared<oneui::Button>(L"First");
    first->setFrame(oneui::Rect{10.0f, 10.0f, 100.0f, 36.0f});
    auto second = std::make_shared<oneui::Button>(L"Second");
    second->setFrame(oneui::Rect{120.0f, 10.0f, 100.0f, 36.0f});

    int clicks = 0;
    second->setOnClick([&] {
        ++clicks;
    });

    view.add(first);
    view.add(second);
    view.onFocusChanged(true);

    expectEqual("Initial window focus is not focus-visible", first->focusVisible() ? 1 : 0, 0);

    view.onKeyDown(oneui::KeyEvent{oneui::Key::Tab});

    expectEqual("Button Tab focus focused", second->focused() ? 1 : 0, 1);
    expectEqual("Button Tab focus is focus-visible", second->focusVisible() ? 1 : 0, 1);

    view.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});

    expectEqual("Keyboard focused Button Enter click", clicks, 1);

    view.onFocusChanged(false);

    expectEqual("Button focus lost clears focused", second->focused() ? 1 : 0, 0);
    expectEqual("Button focus lost clears focus-visible", second->focusVisible() ? 1 : 0, 0);
}

void testButtonStyleOverridePaintsCustomColors() {
    oneui::Button button(L"Save");
    button.setFrame(oneui::Rect{0.0f, 0.0f, 96.0f, 36.0f});

    const oneui::Color background{12, 34, 56};
    const oneui::Color foreground{230, 240, 250};
    const oneui::Color border{98, 76, 54};
    oneui::ButtonStyleOverride style;
    oneui::ButtonStateStyleOverride normal;
    normal.background = background;
    normal.foreground = foreground;
    normal.border = border;
    normal.borderWidth = 3.0f;
    normal.shadows = std::vector<oneui::ControlShadowStyle>{
        oneui::ControlShadowStyle{oneui::Color{0, 0, 0, 72}, oneui::Point{0.0f, 4.0f}, 12.0f, 0.0f, false}};
    style.normal = normal;
    button.setStyleOverride(style);

    RecordingCanvas canvas;
    button.paint(canvas);

    expectEqual("Button style override background", countFillRectsWithColor(canvas, background), 1);
    expectEqual("Button style override border", countStrokeRectsWithColor(canvas, border), 1);
    expectEqual("Button style override shadow", static_cast<int>(canvas.boxShadows.size()), 1);
    expectEqual("Button style override text", countTextsWithColor(canvas, foreground), 1);
}

void testButtonEmptyStyleOverrideKeepsDefaultPaint() {
    oneui::Button button(L"Save");
    button.setFrame(oneui::Rect{0.0f, 0.0f, 96.0f, 36.0f});
    button.setStyleOverride(oneui::ButtonStyleOverride{});

    RecordingCanvas canvas;
    button.paint(canvas);

    expectEqual("Button empty style override keeps primary background", countFillRectsWithColor(canvas, oneui::colors::Primary), 1);
    expectEqual("Button empty style override keeps white text", countTextsWithColor(canvas, oneui::colors::White), 1);
}

void testButtonPaletteScopeDoesNotRetainPreviousAnimatedInk() {
    oneui::Button button(L"Cancel");
    button.setFrame({0, 0, 96, 36});
    oneui::ButtonStyleOverride initial;
    oneui::ButtonStateStyleOverride dark;
    dark.background = oneui::Color{40, 40, 40};
    dark.foreground = oneui::Color{240, 240, 240};
    initial.normal = dark;
    button.setStyleOverride(initial);
    button.setAnimationScheduler([] {});
    button.setOnStyleScopeChanged([&] {
        oneui::ButtonStyleOverride next;
        oneui::ButtonStateStyleOverride light;
        light.background = oneui::Color{246, 246, 245};
        light.foreground = oneui::Color{36, 36, 38};
        next.normal = light;
        button.setStyleOverride(next);
    });
    button.setStyleScope(std::make_shared<oneui::StyleSheet>());
    RecordingCanvas canvas;
    button.paint(canvas);
    expectEqual("Palette scope paints new ink immediately", countTextsWithColor(canvas, oneui::Color{36, 36, 38}), 1);
    expectEqual("Palette scope paints new surface immediately", countFillRectsWithColor(canvas, oneui::Color{246, 246, 245}), 1);
}

void testButtonStyleOverrideCanHideFocusRing() {
    oneui::Button button(L"Save");
    button.setFrame(oneui::Rect{0.0f, 0.0f, 96.0f, 36.0f});
    button.onFocusChanged(true);
    button.setFocusVisible(true);

    oneui::ButtonStyleOverride style;
    oneui::ButtonStateStyleOverride focus;
    oneui::FocusRingStyleOverride ring;
    ring.visible = false;
    focus.focusRing = ring;
    style.focusVisible = focus;
    button.setStyleOverride(style);

    RecordingCanvas canvas;
    button.paint(canvas);

    expectEqual("Button style override hides focus ring", countPrimaryOrThickStrokeRects(canvas), 1);
}

void testCheckboxMouseFocusIsNotFocusVisible() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 80.0f});

    auto checkbox = std::make_shared<oneui::Checkbox>(L"Receive updates");
    checkbox->setFrame(oneui::Rect{10.0f, 10.0f, 180.0f, 28.0f});
    view.add(checkbox);

    view.onMouseDown(oneui::MouseEvent{oneui::Point{20.0f, 20.0f}});

    expectEqual("Checkbox mouse focus focused", checkbox->focused() ? 1 : 0, 1);
    expectEqual("Checkbox mouse focus is not focus-visible", checkbox->focusVisible() ? 1 : 0, 0);
}

void testCheckboxKeyboardFocusVisible() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 260.0f, 100.0f});

    auto first = std::make_shared<oneui::Checkbox>(L"First");
    first->setFrame(oneui::Rect{10.0f, 10.0f, 180.0f, 28.0f});
    auto second = std::make_shared<oneui::Checkbox>(L"Second");
    second->setFrame(oneui::Rect{10.0f, 48.0f, 180.0f, 28.0f});

    view.add(first);
    view.add(second);
    view.onFocusChanged(true);

    view.onKeyDown(oneui::KeyEvent{oneui::Key::Tab});

    expectEqual("Checkbox Tab focus focused", second->focused() ? 1 : 0, 1);
    expectEqual("Checkbox Tab focus is focus-visible", second->focusVisible() ? 1 : 0, 1);
}

void testCheckboxStyleOverridePaintsCustomColors() {
    oneui::Checkbox checkbox(L"Agree");
    checkbox.setFrame(oneui::Rect{0.0f, 0.0f, 160.0f, 28.0f});
    checkbox.setChecked(true);

    const oneui::Color background{44, 88, 132};
    const oneui::Color border{155, 99, 11};
    const oneui::Color label{18, 52, 86};
    oneui::CheckboxStyleOverride style;
    oneui::CheckboxStateStyleOverride selected;
    selected.boxBackground = background;
    selected.boxBorder = border;
    selected.labelColor = label;
    style.selected = selected;
    checkbox.setStyleOverride(style);

    RecordingCanvas canvas;
    checkbox.paint(canvas);

    expectEqual("Checkbox selected style background", countFillRectsWithColor(canvas, background), 1);
    expectEqual("Checkbox selected style border", countStrokeRectsWithColor(canvas, border), 1);
    expectEqual("Checkbox selected style label", countTextsWithColor(canvas, label), 1);
}

void testCheckboxStyleOverrideCanHideFocusRing() {
    oneui::Checkbox checkbox(L"Agree");
    checkbox.setFrame(oneui::Rect{0.0f, 0.0f, 160.0f, 28.0f});
    checkbox.onFocusChanged(true);
    checkbox.setFocusVisible(true);

    oneui::CheckboxStyleOverride style;
    oneui::CheckboxStateStyleOverride focus;
    oneui::FocusRingStyleOverride ring;
    ring.visible = false;
    focus.focusRing = ring;
    style.focusVisible = focus;
    checkbox.setStyleOverride(style);

    RecordingCanvas canvas;
    checkbox.paint(canvas);

    expectEqual("Checkbox style override hides focus ring", countPrimaryOrThickStrokeRects(canvas), 0);
}

void testRadioGroupStyleOverridePaintsCustomColorsAndGeometry() {
    oneui::RadioGroup group;
    group.setItems({L"Compact", L"Balanced"});
    group.setSelectedIndex(1);
    group.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 56.0f});

    const oneui::Color hoverBackground{241, 245, 249};
    const oneui::Color border{91, 33, 182};
    const oneui::Color fill{16, 185, 129};
    const oneui::Color label{51, 65, 85};
    const oneui::Color selectedLabel{15, 23, 42};
    oneui::RadioGroupStyleOverride style;
    oneui::RadioGroupStateStyleOverride normal;
    normal.labelColor = label;
    normal.indicatorSize = 18.0f;
    normal.indicatorDotSize = 6.0f;
    normal.indicatorInset = 12.0f;
    normal.labelGap = 8.0f;
    style.normal = normal;
    oneui::RadioGroupStateStyleOverride hovered;
    hovered.itemBackground = hoverBackground;
    style.hovered = hovered;
    oneui::RadioGroupStateStyleOverride selected;
    selected.indicatorBorder = border;
    selected.indicatorFill = fill;
    selected.selectedLabelColor = selectedLabel;
    style.selected = selected;
    group.setStyleOverride(style);

    group.onMouseMove(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});

    RecordingCanvas canvas;
    group.paint(canvas);

    expectEqual("RadioGroup hovered item background", countFillRectsWithColor(canvas, hoverBackground), 1);
    expectEqual("RadioGroup selected indicator border", countStrokeEllipsesWithColor(canvas, border), 1);
    expectEqual("RadioGroup selected indicator fill", countFillEllipsesWithColor(canvas, fill), 1);
    expectEqual("RadioGroup normal label color", countTextsWithTextAndColor(canvas, L"Compact", label), 1);
    expectEqual("RadioGroup selected label color", countTextsWithTextAndColor(canvas, L"Balanced", selectedLabel), 1);
    if (canvas.strokeEllipses.size() >= 2 && canvas.texts.size() >= 2) {
        expectRect("RadioGroup indicator geometry follows style", canvas.strokeEllipses[1].rect, oneui::Rect{12.0f, 33.0f, 18.0f, 18.0f});
        expectRect("RadioGroup label geometry follows style", canvas.texts[1].rect, oneui::Rect{38.0f, 28.0f, 142.0f, 28.0f});
    }
}

void testRadioGroupHorizontalOrientationLaysOutColumns() {
    oneui::RadioGroup group;
    group.setItems({L"Remote desktop", L"Remote file"});
    group.setOrientation(oneui::RadioGroup::Orientation::Horizontal);
    group.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 32.0f});

    group.onMouseDown(oneui::MouseEvent{oneui::Point{150.0f, 16.0f}});
    group.onMouseUp(oneui::MouseEvent{oneui::Point{150.0f, 16.0f}});

    expectEqual("RadioGroup horizontal hit second column", group.selectedIndex(), 1);
}

void testRadioGroupEmptyStyleOverrideKeepsDefaultPaint() {
    oneui::RadioGroup group;
    group.setItems({L"Compact", L"Balanced"});
    group.setSelectedIndex(1);
    group.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 56.0f});
    group.setStyleOverride(oneui::RadioGroupStyleOverride{});

    RecordingCanvas canvas;
    group.paint(canvas);

    expectEqual("RadioGroup empty style override keeps selected border", countStrokeEllipsesWithColor(canvas, oneui::theme().primary), 1);
    expectEqual("RadioGroup empty style override keeps selected fill", countFillEllipsesWithColor(canvas, oneui::theme().primary), 1);
    expectEqual("RadioGroup empty style override keeps label color", countTextsWithColor(canvas, oneui::theme().textMuted), 2);
}

void testRadioGroupStyleOverrideCanHideFocusRingAndStylePressed() {
    oneui::RadioGroup group;
    group.setItems({L"Compact", L"Balanced"});
    group.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 56.0f});
    group.onFocusChanged(true);
    group.setFocusVisible(true);

    const oneui::Color pressedBackground{224, 231, 255};
    oneui::RadioGroupStyleOverride style;
    oneui::RadioGroupStateStyleOverride pressed;
    pressed.itemBackground = pressedBackground;
    style.pressed = pressed;
    oneui::RadioGroupStateStyleOverride focus;
    oneui::FocusRingStyleOverride ring;
    ring.visible = false;
    focus.focusRing = ring;
    style.focusVisible = focus;
    group.setStyleOverride(style);

    group.onMouseDown(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});

    RecordingCanvas canvas;
    group.paint(canvas);

    expectEqual("RadioGroup pressed style background", countFillRectsWithColor(canvas, pressedBackground), 1);
    expectEqual("RadioGroup style override hides focus ring", countPrimaryOrThickStrokeRects(canvas), 0);
}

void testRadioGroupDisabledStyleOverrideWinsAndClearRestoresDefault() {
    oneui::RadioGroup group;
    group.setItems({L"Compact", L"Balanced"});
    group.setSelectedIndex(1);
    group.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 56.0f});

    const oneui::Color hoveredBackground{219, 234, 254};
    const oneui::Color disabledBorder{12, 34, 56};
    const oneui::Color disabledLabel{100, 116, 139};
    oneui::RadioGroupStyleOverride style;
    oneui::RadioGroupStateStyleOverride hovered;
    hovered.itemBackground = hoveredBackground;
    style.hovered = hovered;
    oneui::RadioGroupStateStyleOverride disabled;
    disabled.indicatorBorder = disabledBorder;
    disabled.labelColor = disabledLabel;
    disabled.selectedLabelColor = disabledLabel;
    style.disabled = disabled;
    group.setStyleOverride(style);

    group.onMouseMove(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});
    group.setDisabled(true);

    RecordingCanvas disabledCanvas;
    group.paint(disabledCanvas);

    expectEqual("RadioGroup disabled style border wins", countStrokeEllipsesWithColor(disabledCanvas, disabledBorder), 2);
    expectEqual("RadioGroup hovered style ignored while disabled", countFillRectsWithColor(disabledCanvas, hoveredBackground), 0);
    expectEqual("RadioGroup disabled label wins", countTextsWithColor(disabledCanvas, disabledLabel), 2);

    group.setDisabled(false);
    group.clearStyleOverride();
    RecordingCanvas defaultCanvas;
    group.paint(defaultCanvas);

    expectEqual("RadioGroup clearStyleOverride restores default selected fill", countFillEllipsesWithColor(defaultCanvas, oneui::theme().primary), 1);
    expectEqual("RadioGroup clearStyleOverride removes disabled border", countStrokeEllipsesWithColor(defaultCanvas, disabledBorder), 0);
}

void testTabsStyleOverridePaintsCustomColorsAndGeometry() {
    oneui::Tabs tabs;
    tabs.setItems({L"Props", L"State", L"Events"});
    tabs.setSelectedIndex(1);
    tabs.setFrame(oneui::Rect{0.0f, 0.0f, 300.0f, 30.0f});

    const oneui::Color background{15, 23, 42};
    const oneui::Color border{71, 85, 105};
    const oneui::Color normalText{203, 213, 225};
    const oneui::Color hoverBackground{30, 41, 59};
    const oneui::Color selectedBackground{219, 234, 254};
    const oneui::Color selectedForeground{37, 99, 235};
    const oneui::Color selectedBorder{96, 165, 250};

    oneui::TabsStyleOverride style;
    oneui::TabsStateStyleOverride normal;
    normal.background = background;
    normal.border = border;
    normal.itemForeground = normalText;
    normal.itemInset = oneui::Insets{4.0f};
    normal.fontSize = 12.0f;
    normal.fontWeight = 600;
    style.normal = normal;
    oneui::TabsStateStyleOverride hovered;
    hovered.itemBackground = hoverBackground;
    style.hovered = hovered;
    oneui::TabsStateStyleOverride selected;
    selected.selectedItemBackground = selectedBackground;
    selected.selectedItemForeground = selectedForeground;
    selected.selectedItemBorder = selectedBorder;
    style.selected = selected;
    tabs.setStyleOverride(style);

    tabs.onMouseMove(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});

    RecordingCanvas canvas;
    tabs.paint(canvas);

    expectEqual("Tabs style override container background", countFillRectsWithColor(canvas, background), 1);
    expectEqual("Tabs style override container border", countStrokeRectsWithColor(canvas, border), 1);
    expectEqual("Tabs style override hovered item", countFillRectsWithColor(canvas, hoverBackground), 1);
    expectEqual("Tabs style override selected item", countFillRectsWithColor(canvas, selectedBackground), 1);
    expectEqual("Tabs style override selected border", countStrokeRectsWithColor(canvas, selectedBorder), 1);
    expectEqual("Tabs style override normal text", countTextsWithTextAndColor(canvas, L"Props", normalText), 1);
    expectEqual("Tabs style override selected text", countTextsWithTextAndColor(canvas, L"State", selectedForeground), 1);
    for (const auto& text : canvas.texts) {
        expectNear("Tabs style override font size", text.size, 12.0f);
        expectEqual("Tabs style override font weight", text.weight, 600);
        expectEqual("Equal tabs center text", text.align == oneui::TextAlign::Center ? 1 : 0, 1);
    }
    expectNear("Equal tabs text frame centered", tabs.itemTextFrame(0).x + tabs.itemTextFrame(0).width * 0.5f, 50.0f);
    if (canvas.fillRects.size() >= 3) {
        expectRect("Tabs selected item geometry follows itemInset", canvas.fillRects[2].rect, oneui::Rect{104.0f, 4.0f, 92.0f, 22.0f});
    }
}

void testCompactTabsKeepLeadingTextAlignment() {
    oneui::Tabs tabs;
    tabs.setItems({L"Session one", L"Session two"});
    tabs.setSizingMode(oneui::TabsSizingMode::Compact);
    tabs.setFrame(oneui::Rect{0.0f, 0.0f, 260.0f, 30.0f});

    RecordingCanvas canvas;
    tabs.paint(canvas);

    expectEqual("Compact tabs keep left text alignment", canvas.texts.front().align == oneui::TextAlign::Left ? 1 : 0, 1);
    expectEqual("Compact tab debug alignment is left", tabs.itemTextAlign(0) == oneui::TextAlign::Left ? 1 : 0, 1);
}

void testTabsEmptyStyleOverrideKeepsDefaultPaint() {
    oneui::Tabs tabs;
    tabs.setItems({L"Props", L"State"});
    tabs.setSelectedIndex(1);
    tabs.setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 30.0f});
    tabs.setStyleOverride(oneui::TabsStyleOverride{});

    RecordingCanvas canvas;
    tabs.paint(canvas);

    expectEqual("Tabs empty style override keeps container background", countFillRectsWithColor(canvas, oneui::Color{241, 245, 249}), 1);
    expectEqual("Tabs empty style override keeps selected background", countFillRectsWithColor(canvas, oneui::theme().surface), 1);
    expectEqual("Tabs empty style override keeps selected text", countTextsWithTextAndColor(canvas, L"State", oneui::theme().primary), 1);
}

void testTabsStyleOverrideCanHideFocusRingAndStylePressed() {
    oneui::Tabs tabs;
    tabs.setItems({L"Props", L"State"});
    tabs.setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 30.0f});
    tabs.onFocusChanged(true);
    tabs.setFocusVisible(true);

    const oneui::Color pressedBackground{49, 46, 129};
    oneui::TabsStyleOverride style;
    oneui::TabsStateStyleOverride pressed;
    pressed.itemBackground = pressedBackground;
    style.pressed = pressed;
    oneui::TabsStateStyleOverride focus;
    oneui::FocusRingStyleOverride ring;
    ring.visible = false;
    focus.focusRing = ring;
    style.focusVisible = focus;
    tabs.setStyleOverride(style);

    tabs.onMouseDown(oneui::MouseEvent{oneui::Point{150.0f, 10.0f}});

    RecordingCanvas canvas;
    tabs.paint(canvas);

    expectEqual("Tabs pressed style background", countFillRectsWithColor(canvas, pressedBackground), 1);
    expectEqual("Tabs style override hides focus ring", countPrimaryOrThickStrokeRects(canvas), 0);
}

void testTabsDisabledStyleOverrideWinsAndClearRestoresDefault() {
    oneui::Tabs tabs;
    tabs.setItems({L"Props", L"State"});
    tabs.setSelectedIndex(1);
    tabs.setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 30.0f});

    const oneui::Color hoveredBackground{224, 231, 255};
    const oneui::Color disabledBackground{15, 23, 42};
    const oneui::Color disabledText{148, 163, 184};
    oneui::TabsStyleOverride style;
    oneui::TabsStateStyleOverride hovered;
    hovered.itemBackground = hoveredBackground;
    style.hovered = hovered;
    oneui::TabsStateStyleOverride disabled;
    disabled.background = disabledBackground;
    disabled.itemBackground = disabledBackground;
    disabled.itemForeground = disabledText;
    disabled.selectedItemForeground = disabledText;
    style.disabled = disabled;
    tabs.setStyleOverride(style);

    tabs.onMouseMove(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});
    tabs.setDisabled(true);

    RecordingCanvas disabledCanvas;
    tabs.paint(disabledCanvas);

    expectEqual("Tabs disabled style background wins", countFillRectsWithColor(disabledCanvas, disabledBackground), 2);
    expectEqual("Tabs hovered style ignored while disabled", countFillRectsWithColor(disabledCanvas, hoveredBackground), 0);
    expectEqual("Tabs disabled style foreground wins", countTextsWithColor(disabledCanvas, disabledText), 2);

    tabs.setDisabled(false);
    tabs.clearStyleOverride();
    RecordingCanvas defaultCanvas;
    tabs.paint(defaultCanvas);

    expectEqual("Tabs clearStyleOverride restores selected background", countFillRectsWithColor(defaultCanvas, oneui::theme().surface), 1);
    expectEqual("Tabs clearStyleOverride removes disabled background", countFillRectsWithColor(defaultCanvas, disabledBackground), 0);
}

void testListStyleOverridePaintsCustomColorsAndGeometry() {
    oneui::List list;
    list.setItems({
        oneui::ListItem{L"Acme", L"Live"},
        oneui::ListItem{L"Billing", L"Review"},
    });
    list.setSelectedIndex(1);
    list.setFrame(oneui::Rect{0.0f, 0.0f, 160.0f, 88.0f});

    const oneui::Color background{15, 23, 42};
    const oneui::Color border{71, 85, 105};
    const oneui::Color separator{51, 65, 85};
    const oneui::Color title{203, 213, 225};
    const oneui::Color detail{148, 163, 184};
    const oneui::Color hoverBackground{30, 41, 59};
    const oneui::Color selectedBackground{219, 234, 254};
    const oneui::Color selectedTitle{37, 99, 235};
    const oneui::Color selectedDetail{22, 101, 52};

    oneui::ListStyleOverride style;
    oneui::ListStateStyleOverride normal;
    normal.background = background;
    normal.border = border;
    normal.separator = separator;
    normal.titleColor = title;
    normal.detailColor = detail;
    normal.rowInset = oneui::Insets{4.0f, 6.0f};
    normal.textInset = 14.0f;
    normal.titleOffsetY = 8.0f;
    normal.detailOffsetY = 28.0f;
    style.normal = normal;
    oneui::ListStateStyleOverride hovered;
    hovered.rowBackground = hoverBackground;
    style.hovered = hovered;
    oneui::ListStateStyleOverride selected;
    selected.selectedRowBackground = selectedBackground;
    selected.selectedTitleColor = selectedTitle;
    selected.selectedDetailColor = selectedDetail;
    style.selected = selected;
    list.setStyleOverride(style);

    list.onMouseMove(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});

    RecordingCanvas canvas;
    list.paint(canvas);

    expectEqual("List style override container background", countFillRectsWithColor(canvas, background), 1);
    expectEqual("List style override container border", countStrokeRectsWithColor(canvas, border), 1);
    expectEqual("List style override separator", countLinesWithColor(canvas, separator), 1);
    expectEqual("List style override hovered row", countFillRectsWithColor(canvas, hoverBackground), 1);
    expectEqual("List style override selected row", countFillRectsWithColor(canvas, selectedBackground), 1);
    expectEqual("List style override normal title", countTextsWithTextAndColor(canvas, L"Acme", title), 1);
    expectEqual("List style override normal detail", countTextsWithTextAndColor(canvas, L"Live", detail), 1);
    expectEqual("List style override selected title", countTextsWithTextAndColor(canvas, L"Billing", selectedTitle), 1);
    expectEqual("List style override selected detail", countTextsWithTextAndColor(canvas, L"Review", selectedDetail), 1);
    if (canvas.fillRects.size() >= 3 && canvas.texts.size() >= 4) {
        expectRect("List selected row geometry follows rowInset", canvas.fillRects[2].rect, oneui::Rect{6.0f, 48.0f, 148.0f, 36.0f});
        expectRect("List title geometry follows textInset", canvas.texts[2].rect, oneui::Rect{14.0f, 52.0f, 132.0f, 18.0f});
    }
}

void testListClipsEveryRowWhenViewportIsTooShortForDetails() {
    oneui::List list;
    list.setItems({
        oneui::ListItem{L"Alpha", L"First detail"},
        oneui::ListItem{L"Beta", L"Second detail"},
        oneui::ListItem{L"Gamma", L"Third detail"},
    });
    list.setFrame(oneui::Rect{4.0f, 8.0f, 180.0f, 72.0f});

    RecordingCanvas canvas;
    list.paint(canvas);

    expectEqual("List clips each row independently", static_cast<int>(canvas.clips.size()), 3);
    expectEqual("List balances every row clip restore", canvas.saves, canvas.restores);
    if (canvas.clips.size() == 3) {
        expectRect("List first row clip", canvas.clips[0], oneui::Rect{4.0f, 8.0f, 180.0f, 24.0f});
        expectRect("List second row clip", canvas.clips[1], oneui::Rect{4.0f, 32.0f, 180.0f, 24.0f});
        expectRect("List third row clip", canvas.clips[2], oneui::Rect{4.0f, 56.0f, 180.0f, 24.0f});
    }
}

void testListEmptyStyleOverrideKeepsDefaultPaint() {
    oneui::List list;
    list.setItems({
        oneui::ListItem{L"Acme", L"Live"},
        oneui::ListItem{L"Billing", L"Review"},
    });
    list.setSelectedIndex(1);
    list.setFrame(oneui::Rect{0.0f, 0.0f, 160.0f, 88.0f});
    list.setStyleOverride(oneui::ListStyleOverride{});

    RecordingCanvas canvas;
    list.paint(canvas);

    expectEqual("List empty style override keeps container background", countFillRectsWithColor(canvas, oneui::theme().surface), 1);
    expectEqual("List empty style override keeps selected row", countFillRectsWithColor(canvas, oneui::theme().primarySoft), 1);
    expectEqual("List empty style override keeps selected title", countTextsWithTextAndColor(canvas, L"Billing", oneui::theme().primary), 1);
}

void testListStyleOverrideCanHideFocusRingAndStylePressed() {
    oneui::List list;
    list.setItems({
        oneui::ListItem{L"Acme", L"Live"},
        oneui::ListItem{L"Billing", L"Review"},
    });
    list.setFrame(oneui::Rect{0.0f, 0.0f, 160.0f, 88.0f});
    list.onFocusChanged(true);
    list.setFocusVisible(true);

    const oneui::Color pressedBackground{49, 46, 129};
    oneui::ListStyleOverride style;
    oneui::ListStateStyleOverride pressed;
    pressed.rowBackground = pressedBackground;
    style.pressed = pressed;
    oneui::ListStateStyleOverride focus;
    oneui::FocusRingStyleOverride ring;
    ring.visible = false;
    focus.focusRing = ring;
    style.focusVisible = focus;
    list.setStyleOverride(style);

    list.onMouseDown(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});

    RecordingCanvas canvas;
    list.paint(canvas);

    expectEqual("List pressed style background", countFillRectsWithColor(canvas, pressedBackground), 1);
    expectEqual("List style override hides focus ring", countPrimaryOrThickStrokeRects(canvas), 0);
}

void testListDisabledStyleOverrideWinsAndClearRestoresDefault() {
    oneui::List list;
    list.setItems({
        oneui::ListItem{L"Acme", L"Live"},
        oneui::ListItem{L"Billing", L"Review"},
    });
    list.setSelectedIndex(1);
    list.setFrame(oneui::Rect{0.0f, 0.0f, 160.0f, 88.0f});

    const oneui::Color hoveredBackground{224, 231, 255};
    const oneui::Color disabledBackground{15, 23, 42};
    const oneui::Color disabledText{148, 163, 184};
    oneui::ListStyleOverride style;
    oneui::ListStateStyleOverride hovered;
    hovered.rowBackground = hoveredBackground;
    style.hovered = hovered;
    oneui::ListStateStyleOverride disabled;
    disabled.background = disabledBackground;
    disabled.rowBackground = disabledBackground;
    disabled.titleColor = disabledText;
    disabled.detailColor = disabledText;
    disabled.selectedTitleColor = disabledText;
    disabled.selectedDetailColor = disabledText;
    style.disabled = disabled;
    list.setStyleOverride(style);

    list.onMouseMove(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});
    list.setDisabled(true);

    RecordingCanvas disabledCanvas;
    list.paint(disabledCanvas);

    expectEqual("List disabled style background wins", countFillRectsWithColor(disabledCanvas, disabledBackground), 3);
    expectEqual("List hovered style ignored while disabled", countFillRectsWithColor(disabledCanvas, hoveredBackground), 0);
    expectEqual("List disabled style text wins", countTextsWithColor(disabledCanvas, disabledText), 4);

    list.setDisabled(false);
    list.clearStyleOverride();
    RecordingCanvas defaultCanvas;
    list.paint(defaultCanvas);

    expectEqual("List clearStyleOverride restores selected row", countFillRectsWithColor(defaultCanvas, oneui::theme().primarySoft), 1);
    expectEqual("List clearStyleOverride removes disabled background", countFillRectsWithColor(defaultCanvas, disabledBackground), 0);
}

void testVirtualListPaintsOnlyViewportRowsAndMaintainsScrollSelection() {
    std::vector<oneui::ListItem> items;
    items.reserve(5000);
    for (int index = 0; index < 5000; ++index) {
        items.push_back(oneui::ListItem{L"Row " + std::to_wstring(index), L""});
    }

    oneui::VirtualList list;
    list.setItems(std::move(items));
    expectNear(
        "VirtualList does not scroll before it has a viewport",
        list.scrollOffset(),
        0.0f);
    list.setRowHeight(40.0f);
    list.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 240.0f});
    list.setScrollOffset(100000.0f);

    RecordingCanvas canvas;
    list.paint(canvas);

    expectEqual("VirtualList clips the viewport and each painted row", static_cast<int>(canvas.clips.size()), 9);
    expectEqual("VirtualList balances viewport and row clip restores", canvas.saves, canvas.restores);
    expectEqual("VirtualList paints a bounded number of visible rows", static_cast<int>(canvas.texts.size()) <= 8 ? 1 : 0, 1);
    expectEqual("VirtualList paints the row at the scroll offset", countTextsWithText(canvas, L"Row 2500"), 1);

    const float offsetBeforeUpdate = list.scrollOffset();
    const int selectionBeforeUpdate = list.selectedIndex();
    expectEqual(
        "VirtualList updates one row in place",
        list.updateItem(2500, oneui::ListItem{L"Updated 2500", L"Ready"}) ? 1 : 0,
        1);
    expectNear("VirtualList row update preserves scroll offset", list.scrollOffset(), offsetBeforeUpdate);
    expectEqual(
        "VirtualList row update preserves selection",
        list.selectedIndex(),
        selectionBeforeUpdate);
    RecordingCanvas updatedCanvas;
    list.paint(updatedCanvas);
    expectEqual(
        "VirtualList paints the updated row",
        countTextsWithText(updatedCanvas, L"Updated 2500"),
        1);
    expectEqual(
        "VirtualList rejects an out-of-range row update",
        list.updateItem(5000, oneui::ListItem{L"Out of range", L""}) ? 1 : 0,
        0);

    list.setSelectedIndex(4999);
    expectEqual("VirtualList selected index updates", list.selectedIndex(), 4999);
    expectNear("VirtualList keeps keyboard selection visible", list.scrollOffset(), list.maxScrollOffset());

    const float offsetBeforeWheel = list.scrollOffset();
    const bool wheelHandled = list.onMouseWheel(oneui::MouseWheelEvent{
        oneui::Point{10.0f, 10.0f}, 2.0f, false, false, false, 1000.0});
    expectEqual("VirtualList handles wheel events when scrollable", wheelHandled ? 1 : 0, 1);
    expectNear("VirtualList defers motion until the display frame", list.scrollOffset(), offsetBeforeWheel);
    list.tickAnimations(1005.0);
    expectEqual(
        "VirtualList first display frame advances without jumping to target",
        list.scrollOffset() < offsetBeforeWheel && list.scrollOffset() > offsetBeforeWheel - 96.0f ? 1 : 0,
        1);
    list.onMouseWheel(oneui::MouseWheelEvent{
        oneui::Point{10.0f, 10.0f}, 6.0f, false, false, false, 1258.0});
    list.tickAnimations(1263.0);
    expectEqual(
        "VirtualList retargets the same continuous wheel gesture",
        list.scrollOffset() < offsetBeforeWheel - 96.0f ? 1 : 0,
        1);
    list.tickAnimations(2000.0);
    expectNear(
        "VirtualList settles at the combined wheel distance",
        list.scrollOffset(),
        offsetBeforeWheel - 384.0f);

    list.setSelectedIndex(-1);
    expectEqual("VirtualList supports an explicit empty selection", list.selectedIndex(), -1);
    expectEqual(
        "VirtualList empty selection is reflected in accessibility state",
        list.accessibilityInfo().state.selected ? 1 : 0,
        0);
    list.onKeyDown(oneui::KeyEvent{oneui::Key::Down});
    expectEqual("VirtualList keyboard navigation resumes from the first row", list.selectedIndex(), 0);
}

void testVirtualListClipsEveryVisibleRowWhenDetailsExceedRowHeight() {
    oneui::VirtualList list;
    list.setItems({
        oneui::ListItem{L"Alpha", L"First detail"},
        oneui::ListItem{L"Beta", L"Second detail"},
        oneui::ListItem{L"Gamma", L"Third detail"},
    });
    list.setRowHeight(24.0f);
    list.setFrame(oneui::Rect{4.0f, 8.0f, 180.0f, 72.0f});

    RecordingCanvas canvas;
    list.paint(canvas);

    expectEqual("VirtualList clips viewport plus every visible row", static_cast<int>(canvas.clips.size()), 4);
    expectEqual("VirtualList balances every nested row clip restore", canvas.saves, canvas.restores);
    if (canvas.clips.size() == 4) {
        expectRect("VirtualList viewport clip", canvas.clips[0], oneui::Rect{4.0f, 8.0f, 180.0f, 72.0f});
        expectRect("VirtualList first row clip", canvas.clips[1], oneui::Rect{4.0f, 8.0f, 180.0f, 24.0f});
        expectRect("VirtualList second row clip", canvas.clips[2], oneui::Rect{4.0f, 32.0f, 180.0f, 24.0f});
        expectRect("VirtualList third row clip", canvas.clips[3], oneui::Rect{4.0f, 56.0f, 180.0f, 24.0f});
    }
}

void testVirtualListUsesStandardMultipleSelectionSemantics() {
    std::vector<oneui::ListItem> items;
    for (int index = 0; index < 8; ++index) {
        items.push_back(oneui::ListItem{L"Row " + std::to_wstring(index), L""});
    }

    oneui::VirtualList list;
    list.setItems(std::move(items));
    list.setRowHeight(40.0f);
    list.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 320.0f});
    list.setSelectionMode(oneui::SelectionMode::Multiple);
    list.setSelectedIndex(1);

    int selectionChanges = 0;
    list.setOnSelectionChanged([&selectionChanges](const std::vector<int>&) {
        ++selectionChanges;
    });

    const oneui::MouseEvent ctrlRow3{
        oneui::Point{20.0f, 140.0f}, oneui::MouseButton::Left, false, true, false};
    list.onMouseDown(ctrlRow3);
    list.onMouseUp(ctrlRow3);
    expectEqual("VirtualList Ctrl click keeps prior selection", list.selectedIndices().size(), 2);
    expectEqual("VirtualList Ctrl click selects target", list.selectedIndices().back(), 3);

    const oneui::MouseEvent shiftRow5{
        oneui::Point{20.0f, 220.0f}, oneui::MouseButton::Left, true, false, false};
    list.onMouseDown(shiftRow5);
    list.onMouseUp(shiftRow5);
    expectEqual("VirtualList Shift click creates anchored range", list.selectedIndices().size(), 3);
    expectEqual("VirtualList Shift range starts at anchor", list.selectedIndices().front(), 3);
    expectEqual("VirtualList Shift range ends at target", list.selectedIndices().back(), 5);

    list.onKeyDown(oneui::KeyEvent{oneui::Key::A, false, true});
    expectEqual("VirtualList Ctrl+A selects every row", list.selectedIndices().size(), 8);
    expectEqual("VirtualList emits each selection collection change", selectionChanges, 3);

    list.onKeyDown(oneui::KeyEvent{oneui::Key::Down, false, true});
    expectEqual("VirtualList Ctrl+Down preserves selected rows", list.selectedIndices().size(), 8);
}

void testVirtualListHitTestingUsesWindowCoordinatesForOffsetFrames() {
    oneui::VirtualList list;
    list.setItems({
        {L"Alpha", L""},
        {L"Beta", L""},
        {L"Gamma", L""},
    });
    list.setRowHeight(48.0f);
    list.setFrame(oneui::Rect{320.0f, 350.0f, 420.0f, 144.0f});

    int selected = -1;
    list.setOnSelectionChanged([&selected](const std::vector<int>& indices) {
        selected = indices.empty() ? -1 : indices.front();
    });

    const oneui::MouseEvent thirdRow{
        oneui::Point{520.0f, 470.0f}, oneui::MouseButton::Left};
    expectEqual(
        "VirtualList offset frame accepts third-row mouse down",
        list.onMouseDown(thirdRow) ? 1 : 0,
        1);
    expectEqual(
        "VirtualList offset frame accepts third-row mouse up",
        list.onMouseUp(thirdRow) ? 1 : 0,
        1);
    expectEqual("VirtualList offset frame selects the third row", selected, 2);
    expectEqual("VirtualList offset frame exposes the third row as active", list.selectedIndex(), 2);
}

void testVirtualListExposesStandardRowCommands() {
    std::vector<oneui::ListItem> items;
    for (int index = 0; index < 6; ++index) {
        items.push_back(oneui::ListItem{L"Row " + std::to_wstring(index), L""});
    }

    oneui::VirtualList list;
    list.setItems(std::move(items));
    list.setRowHeight(40.0f);
    list.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 240.0f});
    list.setSelectionMode(oneui::SelectionMode::Multiple);
    list.setSelectedIndices({1, 2});

    int activated = -1;
    int editRequested = -1;
    std::vector<int> deleteRequested;
    int contextIndex = -1;
    oneui::Point contextPoint{};
    list.setOnActivated([&activated](int index) { activated = index; });
    list.setOnEditRequested([&editRequested](int index) { editRequested = index; });
    list.setOnDeleteRequested([&deleteRequested](const std::vector<int>& indices) {
        deleteRequested = indices;
    });
    list.setOnContextMenuRequested([&contextIndex, &contextPoint](int index, oneui::Point point) {
        contextIndex = index;
        contextPoint = point;
    });

    const oneui::MouseEvent selectedContext{
        oneui::Point{20.0f, 100.0f}, oneui::MouseButton::Right};
    list.onMouseDown(selectedContext);
    list.onMouseUp(selectedContext);
    expectEqual("VirtualList context click preserves an existing selection", list.selectedIndices().size(), 2);
    expectEqual("VirtualList reports the context row", contextIndex, 2);
    expectNear("VirtualList reports the context x coordinate", contextPoint.x, 20.0f);

    const oneui::MouseEvent unselectedContext{
        oneui::Point{30.0f, 180.0f}, oneui::MouseButton::Right};
    list.onMouseDown(unselectedContext);
    list.onMouseUp(unselectedContext);
    expectEqual("VirtualList context click selects an unselected row", list.selectedIndices().size(), 1);
    expectEqual("VirtualList context click makes its row active", list.selectedIndex(), 4);

    list.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    list.onKeyDown(oneui::KeyEvent{oneui::Key::F2});
    list.onKeyDown(oneui::KeyEvent{oneui::Key::Delete});
    expectEqual("VirtualList Enter activates the active row", activated, 4);
    expectEqual("VirtualList F2 requests editing for the active row", editRequested, 4);
    expectEqual("VirtualList Delete reports the complete current selection", deleteRequested.size(), 1);
    expectEqual("VirtualList Delete reports the active row", deleteRequested.front(), 4);

    list.setSelectedIndex(0);
    list.onKeyDown(oneui::KeyEvent{oneui::Key::PageDown});
    expectEqual("VirtualList PageDown advances by one viewport", list.selectedIndex(), 5);
    list.onKeyDown(oneui::KeyEvent{oneui::Key::PageUp});
    expectEqual("VirtualList PageUp moves back by one viewport", list.selectedIndex(), 0);
}

void testVirtualListReportsReorderRequestsWithoutMutatingSelection() {
    oneui::VirtualList list;
    list.setItems({
        {L"Alpha", L""},
        {L"Beta", L""},
        {L"Gamma", L""},
        {L"Delta", L""},
    });
    list.setRowHeight(40.0f);
    list.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 160.0f});
    list.setSelectedIndex(0);
    list.setReorderEnabled(true);

    int reorderCount = 0;
    int sourceIndex = -1;
    int targetIndex = -1;
    list.setOnReorderRequested([&](int source, int target) {
        ++reorderCount;
        sourceIndex = source;
        targetIndex = target;
    });

    const oneui::MouseEvent betaDown{
        oneui::Point{40.0f, 60.0f}, oneui::MouseButton::Left};
    list.onMouseDown(betaDown);
    list.onMouseMove(oneui::MouseEvent{oneui::Point{42.0f, 61.0f}});
    list.onMouseUp(oneui::MouseEvent{
        oneui::Point{42.0f, 61.0f}, oneui::MouseButton::Left});
    expectEqual("VirtualList movement below drag threshold does not reorder", reorderCount, 0);
    expectEqual("VirtualList normal click still selects the row", list.selectedIndex(), 1);

    list.setSelectedIndex(0);
    list.onMouseDown(betaDown);
    list.onMouseMove(oneui::MouseEvent{oneui::Point{40.0f, 142.0f}});
    list.onMouseUp(oneui::MouseEvent{
        oneui::Point{40.0f, 142.0f}, oneui::MouseButton::Left});
    expectEqual("VirtualList drag emits exactly one reorder request", reorderCount, 1);
    expectEqual("VirtualList reorder reports the source index", sourceIndex, 1);
    expectEqual("VirtualList reorder reports the final target index", targetIndex, 3);
    expectEqual("VirtualList reorder does not mutate selection", list.selectedIndex(), 0);

    list.setSelectedIndex(2);
    oneui::KeyEvent altUp{oneui::Key::Up};
    altUp.alt = true;
    list.onKeyDown(altUp);
    expectEqual("VirtualList Alt+Up emits a reorder request", reorderCount, 2);
    expectEqual("VirtualList keyboard reorder reports source", sourceIndex, 2);
    expectEqual("VirtualList keyboard reorder reports target", targetIndex, 1);
    expectEqual("VirtualList keyboard reorder preserves selection", list.selectedIndex(), 2);
}

void testVirtualListEmitsStableExternalItemDragWithoutBreakingReorder() {
    oneui::VirtualList list;
    list.setItems({
        {L"Alpha", L""},
        {L"Beta", L""},
        {L"Gamma", L""},
    });
    list.setRowHeight(40.0f);
    list.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 120.0f});
    expectEqual(
        "VirtualList rejects mismatched external drag IDs",
        list.setItemDragIds({L"alpha", L"beta"}) ? 1 : 0,
        0);
    expectEqual(
        "VirtualList rejects duplicate external drag IDs",
        list.setItemDragIds({L"alpha", L"alpha", L"gamma"}) ? 1 : 0,
        0);
    expectEqual(
        "VirtualList accepts stable external drag IDs",
        list.setItemDragIds({L"alpha", L"beta", L"gamma"}) ? 1 : 0,
        1);
    list.setItemDragEnabled(true);
    list.setReorderEnabled(true);

    int reorderCount = 0;
    list.setOnReorderRequested([&](int, int) { ++reorderCount; });
    std::vector<oneui::ItemDragEvent> events;
    list.setOnItemDrag([&](const oneui::ItemDragEvent& event) {
        events.push_back(event);
    });

    const oneui::MouseEvent betaDown{
        oneui::Point{40.0f, 60.0f}, oneui::MouseButton::Left};
    list.onMouseDown(betaDown);
    list.onMouseMove(oneui::MouseEvent{oneui::Point{230.0f, 60.0f}});
    list.onMouseMove(oneui::MouseEvent{oneui::Point{250.0f, 66.0f}});
    list.onMouseUp(oneui::MouseEvent{
        oneui::Point{250.0f, 66.0f}, oneui::MouseButton::Left});

    expectEqual("VirtualList external drag emits three phases", static_cast<int>(events.size()), 3);
    if (events.size() == 3) {
        expectEqual("VirtualList external drag starts once", events[0].phase == oneui::ItemDragPhase::Started ? 1 : 0, 1);
        expectEqual("VirtualList external drag updates once", events[1].phase == oneui::ItemDragPhase::Updated ? 1 : 0, 1);
        expectEqual("VirtualList external drag drops once", events[2].phase == oneui::ItemDragPhase::Dropped ? 1 : 0, 1);
        expectEqual("VirtualList external drag keeps a stable ID", events[2].sourceId == L"beta" ? 1 : 0, 1);
        expectNear("VirtualList external drag reports client x", events[2].position.x, 250.0f);
        expectNear("VirtualList external drag reports client y", events[2].position.y, 66.0f);
    }
    expectEqual("VirtualList external drag does not request an internal reorder", reorderCount, 0);

    list.onMouseDown(betaDown);
    list.onMouseMove(oneui::MouseEvent{oneui::Point{40.0f, 105.0f}});
    list.onMouseUp(oneui::MouseEvent{
        oneui::Point{40.0f, 105.0f}, oneui::MouseButton::Left});
    expectEqual("VirtualList internal drag still requests one reorder", reorderCount, 1);
    expectEqual(
        "VirtualList internal reorder does not leak external drag phases",
        static_cast<int>(events.size()),
        3);

    list.onMouseDown(betaDown);
    list.onMouseMove(oneui::MouseEvent{oneui::Point{230.0f, 60.0f}});
    list.setItems({{L"Replacement", L""}});
    expectEqual(
        "VirtualList model reset cancels the active external drag",
        static_cast<int>(events.size()),
        5);
    if (events.size() == 5) {
        expectEqual(
            "VirtualList model reset emits cancellation after start",
            events[4].phase == oneui::ItemDragPhase::Cancelled ? 1 : 0,
            1);
        expectEqual(
            "VirtualList model reset cancellation retains the old stable ID",
            events[4].sourceId == L"beta" ? 1 : 0,
            1);
    }
    expectEqual(
        "VirtualList item reset clears stale external drag IDs",
        list.setItemDragIds({L"replacement"}) ? 1 : 0,
        1);
}

void testVirtualListExternalDragSurvivesNestedPageRouting() {
    auto list = std::make_shared<oneui::VirtualList>();
    list->setItems({
        {L"Alpha", L""},
        {L"Beta", L""},
        {L"Gamma", L""},
    });
    list->setRowHeight(40.0f);
    list->setFrame(oneui::Rect{220.0f, 0.0f, 580.0f, 120.0f});
    expectEqual(
        "Nested VirtualList accepts stable external drag IDs",
        list->setItemDragIds({L"alpha", L"beta", L"gamma"}) ? 1 : 0,
        1);
    list->setItemDragEnabled(true);
    list->setReorderEnabled(true);

    std::vector<oneui::ItemDragEvent> events;
    list->setOnItemDrag([&](const oneui::ItemDragEvent& event) {
        events.push_back(event);
    });

    auto viewport = std::make_shared<oneui::Panel>();
    viewport->setFrame(oneui::Rect{220.0f, 0.0f, 580.0f, 120.0f});
    viewport->setContent(list);

    auto navigation = std::make_shared<oneui::Panel>();
    navigation->setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 120.0f});

    auto page = std::make_shared<oneui::View>();
    page->setFrame(oneui::Rect{0.0f, 0.0f, 800.0f, 120.0f});
    page->add(navigation);
    page->add(viewport);

    oneui::OverlayHost host;
    host.setFrame(oneui::Rect{0.0f, 0.0f, 800.0f, 120.0f});
    host.setContent(page);

    const oneui::MouseEvent rowDown{
        oneui::Point{300.0f, 60.0f}, oneui::MouseButton::Left};
    expectEqual(
        "Nested VirtualList consumes row pointer down",
        host.onMouseDown(rowDown) ? 1 : 0,
        1);
    host.onMouseMove(oneui::MouseEvent{oneui::Point{100.0f, 60.0f}});
    host.onMouseMove(oneui::MouseEvent{oneui::Point{120.0f, 70.0f}});
    host.onMouseUp(oneui::MouseEvent{
        oneui::Point{120.0f, 70.0f}, oneui::MouseButton::Left});

    expectEqual(
        "Nested page routing preserves all external drag phases",
        static_cast<int>(events.size()),
        3);
    if (events.size() == 3) {
        expectEqual(
            "Nested page routing starts the external drag",
            events[0].phase == oneui::ItemDragPhase::Started ? 1 : 0,
            1);
        expectEqual(
            "Nested page routing updates the external drag",
            events[1].phase == oneui::ItemDragPhase::Updated ? 1 : 0,
            1);
        expectEqual(
            "Nested page routing drops the external drag",
            events[2].phase == oneui::ItemDragPhase::Dropped ? 1 : 0,
            1);
        expectEqual(
            "Nested page routing retains the stable source ID",
            events[2].sourceId == L"beta" ? 1 : 0,
            1);
    }
}

void testVirtualListReorderIndicatorUsesCssFocusStyle() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool parsed = sheet.addRulesFromCss(R"css(
        virtual-list.reorderable {
            outline-color: #38bdf8;
            outline-width: 3px;
            text-inset: 11px;
        }
    )css", &error);
    expectEqual("VirtualList reorder CSS parses", parsed ? 1 : 0, 1);

    oneui::VirtualList list;
    list.setItems({{L"Alpha", L""}, {L"Beta", L""}, {L"Gamma", L""}});
    list.setRowHeight(40.0f);
    list.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 120.0f});
    list.setStyleOverride(oneui::listStyleOverrideFromStyleSheet(
        sheet,
        oneui::StyleNode{"virtual-list", {"reorderable"}, oneui::StyleStateNone}));
    list.setReorderEnabled(true);
    list.onMouseDown(oneui::MouseEvent{
        oneui::Point{40.0f, 20.0f}, oneui::MouseButton::Left});
    list.onMouseMove(oneui::MouseEvent{oneui::Point{40.0f, 100.0f}});

    RecordingCanvas canvas;
    list.paint(canvas);
    const auto indicator = std::find_if(canvas.lines.begin(), canvas.lines.end(), [](const DrawLineCall& line) {
        return sameColor(line.color, oneui::Color{56, 189, 248});
    });
    expectEqual("VirtualList paints a CSS-colored reorder indicator", indicator != canvas.lines.end() ? 1 : 0, 1);
    if (indicator != canvas.lines.end()) {
        expectNear("VirtualList paints the CSS reorder indicator width", indicator->width, 3.0f);
        expectNear("VirtualList applies CSS inset to the reorder indicator", indicator->from.x, 11.0f);
    }
}

void testReorderableGridOwnsLayoutGestureAndCssIndicator() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool parsed = sheet.addRulesFromCss(R"css(
        reorderable-grid.hosts {
            padding: 2px 4px 6px 4px;
            gap: 12px;
            height: 80px;
            grid-min-column-width: 96px;
            outline-color: #22d3ee;
            outline-width: 3px;
        }
    )css", &error);
    expectEqual("ReorderableGrid CSS parses", parsed ? 1 : 0, 1);

    oneui::ReorderableGrid grid;
    grid.setColumnCount(2);
    grid.setStyleBox(sheet.resolve(
        oneui::StyleNode{"reorderable-grid", {"hosts"}, oneui::StyleStateNone}));
    grid.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 180.0f});
    grid.setReorderEnabled(true);

    int activationCount = 0;
    std::vector<std::shared_ptr<oneui::InteractiveSurface>> surfaces;
    for (const wchar_t* id : {L"alpha", L"beta", L"gamma", L"delta"}) {
        auto surface = std::make_shared<oneui::InteractiveSurface>();
        surface->setOnPointerActivated([&](const oneui::MouseEvent&) {
            ++activationCount;
        });
        grid.addItem(oneui::ReorderableGridItem{id, surface});
        surfaces.push_back(std::move(surface));
    }
    grid.addItem(oneui::ReorderableGridItem{
        L"alpha", std::make_shared<oneui::InteractiveSurface>()});
    grid.addItem(oneui::ReorderableGridItem{
        L"", std::make_shared<oneui::InteractiveSurface>()});
    expectEqual("ReorderableGrid rejects ambiguous item IDs", grid.itemCount(), 4);

    RecordingCanvas initialCanvas;
    grid.paint(initialCanvas);
    expectNear("ReorderableGrid lays out first column from CSS padding", surfaces[0]->frame().x, 4.0f);
    expectNear("ReorderableGrid lays out equal card widths", surfaces[0]->frame().width, 100.0f);
    expectNear("ReorderableGrid computes reusable content height", grid.contentHeight(), 180.0f);

    grid.setFrame(oneui::Rect{0.0f, 0.0f, 150.0f, 380.0f});
    RecordingCanvas narrowCanvas;
    grid.paint(narrowCanvas);
    expectNear("ReorderableGrid drops a column below its CSS minimum", surfaces[0]->frame().width, 142.0f);
    expectNear("ReorderableGrid recomputes responsive content height", grid.contentHeight(), 364.0f);
    grid.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 180.0f});
    RecordingCanvas restoredCanvas;
    grid.paint(restoredCanvas);

    int reorderCount = 0;
    std::wstring sourceId;
    int targetIndex = -1;
    grid.setOnReorderRequested([&](const std::wstring& source, int target) {
        ++reorderCount;
        sourceId = source;
        targetIndex = target;
    });
    int externalDragEventCount = 0;
    grid.setItemDragEnabled(true);
    grid.setOnItemDrag([&](const oneui::ItemDragEvent&) {
        ++externalDragEventCount;
    });

    const oneui::MouseEvent betaDown{
        oneui::Point{160.0f, 40.0f}, oneui::MouseButton::Left};
    grid.onMouseDown(betaDown);
    grid.onMouseMove(oneui::MouseEvent{oneui::Point{162.0f, 41.0f}});
    grid.onMouseUp(oneui::MouseEvent{
        oneui::Point{162.0f, 41.0f}, oneui::MouseButton::Left});
    expectEqual("ReorderableGrid movement below threshold remains a click", reorderCount, 0);
    expectEqual("ReorderableGrid preserves child activation below threshold", activationCount, 1);

    grid.onMouseDown(oneui::MouseEvent{
        oneui::Point{40.0f, 40.0f}, oneui::MouseButton::Left});
    grid.onMouseMove(oneui::MouseEvent{oneui::Point{10.0f, 175.0f}});
    grid.onMouseUp(oneui::MouseEvent{
        oneui::Point{10.0f, 175.0f}, oneui::MouseButton::Left});
    expectEqual(
        "ReorderableGrid uses the absolute content bottom with asymmetric padding",
        targetIndex,
        3);
    reorderCount = 0;

    grid.onMouseDown(betaDown);
    grid.onMouseMove(oneui::MouseEvent{oneui::Point{205.0f, 140.0f}});
    RecordingCanvas dragCanvas;
    grid.paint(dragCanvas);
    grid.onMouseUp(oneui::MouseEvent{
        oneui::Point{205.0f, 140.0f}, oneui::MouseButton::Left});
    expectEqual("ReorderableGrid drag emits exactly one request", reorderCount, 1);
    expectEqual("ReorderableGrid reports a stable source ID", sourceId == L"beta" ? 1 : 0, 1);
    expectEqual("ReorderableGrid reports the final target index", targetIndex, 3);
    expectEqual("ReorderableGrid drag suppresses child activation", activationCount, 1);
    expectEqual("ReorderableGrid internal reorder does not leak external drag phases", externalDragEventCount, 0);
    const auto indicator = std::find_if(
        dragCanvas.lines.begin(), dragCanvas.lines.end(), [](const DrawLineCall& line) {
            return sameColor(line.color, oneui::Color{34, 211, 238});
        });
    expectEqual(
        "ReorderableGrid paints a CSS-colored insertion indicator",
        indicator != dragCanvas.lines.end() ? 1 : 0,
        1);
    if (indicator != dragCanvas.lines.end()) {
        expectNear("ReorderableGrid applies CSS indicator width", indicator->width, 3.0f);
    }
    expectEqual(
        "ReorderableGrid applies an accepted request in place",
        grid.moveItem(L"beta", targetIndex) ? 1 : 0,
        1);
    RecordingCanvas reorderedCanvas;
    grid.paint(reorderedCanvas);
    expectNear(
        "ReorderableGrid relayouts the accepted item at its target row",
        surfaces[1]->frame().y,
        94.0f);
    grid.setStyleBox(oneui::StyleBox{});
    expectNear(
        "ReorderableGrid clears CSS geometry without mutating API defaults",
        grid.contentHeight(),
        320.0f);
}

void testReorderableGridEmitsExternalItemDragWithoutInternalReorder() {
    oneui::ReorderableGrid grid;
    grid.setColumnCount(1);
    grid.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 100.0f});
    grid.setReorderEnabled(false);
    grid.setItemDragEnabled(true);
    grid.addItem(oneui::ReorderableGridItem{
        L"host-42", std::make_shared<oneui::InteractiveSurface>()});
    RecordingCanvas canvas;
    grid.paint(canvas);

    std::vector<oneui::ItemDragEvent> events;
    grid.setOnItemDrag([&](const oneui::ItemDragEvent& event) {
        events.push_back(event);
    });
    grid.onMouseDown(oneui::MouseEvent{
        oneui::Point{40.0f, 30.0f}, oneui::MouseButton::Left});
    grid.onMouseMove(oneui::MouseEvent{oneui::Point{50.0f, 42.0f}});
    grid.onMouseMove(oneui::MouseEvent{oneui::Point{220.0f, 60.0f}});
    grid.onMouseMove(oneui::MouseEvent{oneui::Point{230.0f, 64.0f}});
    grid.onMouseUp(oneui::MouseEvent{
        oneui::Point{230.0f, 64.0f}, oneui::MouseButton::Left});

    expectEqual("ReorderableGrid external drag emits three phases", static_cast<int>(events.size()), 3);
    if (events.size() == 3) {
        expectEqual("ReorderableGrid external drag starts once", events[0].phase == oneui::ItemDragPhase::Started ? 1 : 0, 1);
        expectEqual("ReorderableGrid external drag updates once", events[1].phase == oneui::ItemDragPhase::Updated ? 1 : 0, 1);
        expectEqual("ReorderableGrid external drag drops once", events[2].phase == oneui::ItemDragPhase::Dropped ? 1 : 0, 1);
        expectEqual("ReorderableGrid external drag keeps a stable ID", events[2].sourceId == L"host-42" ? 1 : 0, 1);
        expectNear("ReorderableGrid external drag reports client x", events[2].position.x, 230.0f);
        expectNear("ReorderableGrid external drag reports client y", events[2].position.y, 64.0f);
    }

}

void testPointerActivationUsesSystemClickCountAndSeparateContextAction() {
    oneui::InteractiveSurface surface;
    surface.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 80.0f});

    int pointerMoveCount = 0;
    std::vector<bool> hoverChanges;
    oneui::Point pointerPoint{};
    surface.setOnPointerMoved([&](const oneui::MouseEvent& event) {
        ++pointerMoveCount;
        pointerPoint = event.position;
    });
    surface.setOnHoverChanged([&](bool hovered) {
        hoverChanges.push_back(hovered);
    });
    surface.onMouseMove(oneui::MouseEvent{oneui::Point{72.0f, 24.0f}});
    surface.onMouseMove(oneui::MouseEvent{oneui::Point{300.0f, 120.0f}});
    expectEqual("InteractiveSurface reports one in-bounds pointer move", pointerMoveCount, 1);
    expectNear("InteractiveSurface pointer move retains x", pointerPoint.x, 72.0f);
    expectEqual("InteractiveSurface reports hover entry and exit", static_cast<int>(hoverChanges.size()), 2);
    if (hoverChanges.size() == 2) {
        expectEqual("InteractiveSurface reports hover entry", hoverChanges[0] ? 1 : 0, 1);
        expectEqual("InteractiveSurface reports hover exit", hoverChanges[1] ? 1 : 0, 0);
    }

    int activationCount = 0;
    int activationClicks = 0;
    bool activationControl = false;
    int semanticActivationCount = 0;
    int contextCount = 0;
    oneui::Point contextPoint{};
    surface.setOnPointerActivated(
        [&](const oneui::MouseEvent& event) {
            ++activationCount;
            activationClicks = event.clickCount;
            activationControl = event.control;
        });
    surface.setOnContextMenuRequested(
        [&](const oneui::MouseEvent& event) {
            ++contextCount;
            contextPoint = event.position;
        });
    surface.setOnClick([&] { ++semanticActivationCount; });

    const oneui::MouseEvent doubleClick{
        oneui::Point{40.0f, 30.0f}, oneui::MouseButton::Left, false, true, false, 2};
    surface.onMouseDown(doubleClick);
    surface.onMouseUp(doubleClick);
    expectEqual("InteractiveSurface emits one pointer activation", activationCount, 1);
    expectEqual("InteractiveSurface preserves the system click count", activationClicks, 2);
    expectEqual("InteractiveSurface preserves pointer modifiers", activationControl ? 1 : 0, 1);
    expectEqual("InteractiveSurface pointer callback owns pointer activation", semanticActivationCount, 0);

    surface.onKeyDown(oneui::KeyEvent{oneui::Key::Enter, false, true});
    expectEqual("InteractiveSurface keyboard activation uses the semantic action", semanticActivationCount, 1);
    expectEqual("InteractiveSurface keyboard activation does not fake pointer input", activationCount, 1);
    expectEqual(
        "InteractiveSurface ignores unrelated keys",
        surface.onKeyDown(oneui::KeyEvent{oneui::Key::Escape}) ? 1 : 0,
        0);

    const oneui::MouseEvent context{
        oneui::Point{52.0f, 36.0f}, oneui::MouseButton::Right};
    surface.onMouseDown(context);
    surface.onMouseUp(context);
    expectEqual("InteractiveSurface keeps context separate from activation", activationCount, 1);
    expectEqual("InteractiveSurface emits one context request", contextCount, 1);
    expectNear("InteractiveSurface context retains x", contextPoint.x, 52.0f);

    auto compositeContent = std::make_shared<oneui::View>();
    compositeContent->setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 80.0f});
    auto childButton = std::make_shared<oneui::Button>(L"Child action");
    childButton->setFrame(oneui::Rect{8.0f, 8.0f, 88.0f, 32.0f});
    int childActivationCount = 0;
    childButton->setOnClick([&] { ++childActivationCount; });
    compositeContent->add(childButton);
    surface.setContent(compositeContent);

    const oneui::MouseEvent compositeBlank{
        oneui::Point{180.0f, 60.0f}, oneui::MouseButton::Left};
    surface.onMouseDown(compositeBlank);
    surface.onMouseUp(compositeBlank);
    expectEqual(
        "InteractiveSurface activates unhandled space around focusable descendants",
        activationCount,
        2);

    const oneui::MouseEvent childClick{
        oneui::Point{20.0f, 20.0f}, oneui::MouseButton::Left};
    surface.onMouseDown(childClick);
    surface.onMouseUp(childClick);
    expectEqual("InteractiveSurface preserves child actions", childActivationCount, 1);
    expectEqual("InteractiveSurface does not duplicate child actions", activationCount, 2);

    oneui::VirtualList list;
    list.setItems({{L"Alpha", L""}, {L"Beta", L""}});
    list.setRowHeight(40.0f);
    list.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 80.0f});
    int activated = -1;
    list.setOnActivated([&activated](int index) { activated = index; });
    const oneui::MouseEvent rowDoubleClick{
        oneui::Point{20.0f, 60.0f}, oneui::MouseButton::Left, false, false, false, 2};
    list.onMouseDown(rowDoubleClick);
    list.onMouseUp(rowDoubleClick);
    expectEqual("VirtualList double click activates the row", activated, 1);
}

void testInteractiveSurfaceDragLifecycle() {
    oneui::View root;
    root.setFrame({0,0,600,400});
    auto handle = std::make_shared<oneui::InteractiveSurface>();
    handle->setFrame({20,20,120,36});
    root.add(handle);
    int clicks=0;
    std::vector<oneui::PointerDragEvent> events;
    handle->setOnClick([&]{++clicks;});
    handle->setOnDrag([&](const oneui::PointerDragEvent& event){events.push_back(event);},7);
    auto down=oneui::MouseEvent{{30,30},oneui::MouseButton::Left};
    root.onMouseDown(down);
    root.onMouseMove(oneui::MouseEvent{{34,32}});
    root.onMouseUp(down);
    expectEqual("subthreshold gesture clicks",clicks,1);
    expectEqual("subthreshold gesture no drag",static_cast<int>(events.size()),0);
    root.onMouseDown(down);
    root.onMouseMove(oneui::MouseEvent{{40,30}});
    root.onMouseMove(oneui::MouseEvent{{300,200}});
    root.onMouseUp(oneui::MouseEvent{{300,200},oneui::MouseButton::Left});
    expectEqual("drag lifecycle has start update drop",static_cast<int>(events.size()),3);
    expectEqual("drag origin stays at press",static_cast<int>(events[1].origin.x),30);
    expectEqual("drag continues outside handle",static_cast<int>(events[1].pointer.position.x),300);
    expectEqual("drag ends as drop",static_cast<int>(events.back().phase),2);
    expectEqual("drag suppresses click",clicks,1);
    root.onMouseDown(down);
    root.onMouseMove(oneui::MouseEvent{{45,30}});
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Escape});
    expectEqual("escape cancels drag",static_cast<int>(events.back().phase),3);
    root.onMouseUp(down);
    expectEqual("escape suppresses release click",clicks,1);
    root.onMouseDown(down);
    root.onMouseMove(oneui::MouseEvent{{45,30}});
    handle->setDisabled(true);
    expectEqual("disable cancels active drag",static_cast<int>(events.back().phase),3);
}

void testWorkbenchSmallDotIconsHaveVisibleInk() {
    for (float side : {12.0f,16.0f,19.0f}) {
        for (auto symbol : {oneui::IconSymbol::OutlineWorkbenchMore,oneui::IconSymbol::OutlineWorkbenchGrip}) {
            RecordingCanvas canvas;
            oneui::paintIcon(canvas,symbol,{10,20,side,side},oneui::Color{220,230,240},oneui::Color{0,0,0,0},1.6f);
            expectEqual("small workbench dots are real filled shapes",static_cast<int>(canvas.fillEllipses.size()),
                symbol==oneui::IconSymbol::OutlineWorkbenchMore ? 3 : 6);
            float centerX=0,centerY=0;
            for (const auto& dot : canvas.fillEllipses) {
                expectTrue("small dot diameter survives rasterization",dot.rect.width>=1.4f && dot.rect.height>=1.4f);
                centerX+=dot.rect.x+dot.rect.width/2; centerY+=dot.rect.y+dot.rect.height/2;
            }
            if (!canvas.fillEllipses.empty()) {
                expectNear("dot icon horizontally centered",centerX/canvas.fillEllipses.size(),10+side/2);
                expectNear("dot icon vertically centered",centerY/canvas.fillEllipses.size(),20+side/2);
            }
        }
    }
}

void testNestedPaneHeaderKeepsCaptureWithDragPreview() {
    oneui::OverlayHost root;
    root.setFrame({0,0,800,500});
    auto scroll = std::make_shared<oneui::ScrollView>();
    auto split = std::make_shared<oneui::SplitView>(oneui::SplitOrientation::Horizontal);
    auto pane = std::make_shared<oneui::View>();
    auto header = std::make_shared<oneui::InteractiveSurface>();
    auto heading = std::make_shared<oneui::View>();
    auto grip = std::make_shared<oneui::InteractiveSurface>();
    auto button = std::make_shared<oneui::Button>(L"Split");
    auto preview = std::make_shared<oneui::Panel>();
    auto sibling = std::make_shared<oneui::Panel>();
    pane->add(header);
    heading->add(grip);
    heading->add(button);
    header->setContent(heading);
    header->setTabStop(false);
    split->setFirst(pane);
    split->setSecond(sibling);
    split->setGap(5);
    split->setResizable(true);
    scroll->setContent(split);
    root.setContent(scroll);
    preview->setDisabled(true);
    preview->setVisible(false);
    root.addOverlay(preview,330);
    RecordingCanvas canvas;
    root.paint(canvas);
    header->setFrame({0,0,397,29});
    grip->setFrame({6,1,36,26});
    button->setFrame({350,1,24,24});
    std::vector<oneui::PointerDragEvent> events;
    auto onDrag = [&](const oneui::PointerDragEvent& event) {
        events.push_back(event);
        preview->setVisible(event.phase != oneui::PointerDragPhase::Dropped && event.phase != oneui::PointerDragPhase::Cancelled);
        preview->setFrame({event.pointer.position.x+10,event.pointer.position.y+10,160,60});
    };
    header->setOnDrag(onDrag,4);
    grip->setOnDrag(onDrag,4);
    int clicks=0;
    button->setOnClick([&]{++clicks;});
    root.paint(canvas);
    for(float x : {20.0f,100.0f}) {
        events.clear();
        root.onMouseMove({{x,12}});
        root.onMouseDown({{x,12},oneui::MouseButton::Left});
        root.onMouseMove({{x+12,12}});
        root.paint(canvas);
        root.onMouseMove({{400,250}});
        root.paint(canvas);
        root.onMouseMove({{650,250}});
        root.paint(canvas);
        root.onMouseUp({{650,250},oneui::MouseButton::Left});
        expectEqual("nested grip and header drag through viewport and split",static_cast<int>(events.size()),4);
        expectEqual("nested pane release remains captured",static_cast<int>(events.back().phase),2);
    }
    events.clear();
    root.onMouseDown({{362,12},oneui::MouseButton::Left});
    root.onMouseUp({{362,12},oneui::MouseButton::Left});
    expectEqual("pane header button clicks without starting drag",clicks,1);
    expectEqual("pane header button is not a drag handle",static_cast<int>(events.size()),0);
}

void testFloatingHeaderWithOverlayChromeDragsFromBlankSpace() {
    oneui::OverlayHost root;
    root.setFrame({0,0,600,400});
    auto header = std::make_shared<oneui::InteractiveSurface>();
    auto chrome = std::make_shared<oneui::OverlayHost>();
    auto row = std::make_shared<oneui::View>();
    auto button = std::make_shared<oneui::Button>(L"Close");
    button->setFrame({180,20,40,36});
    int clicks = 0;
    button->setOnClick([&] { ++clicks; });
    row->add(button);
    chrome->setContent(row);
    header->setContent(chrome);
    std::vector<oneui::PointerDragPhase> phases;
    header->setOnDrag([&](const oneui::PointerDragEvent& e) { phases.push_back(e.phase); },7);
    header->setFrame({20,20,220,40});
    root.addOverlay(header,20);
    RecordingCanvas canvas;
    root.paint(canvas);
    root.onMouseDown({{50,40},oneui::MouseButton::Left});
    root.onMouseMove({{70,40}});
    root.onMouseMove({{400,250}});
    root.onMouseUp({{400,250},oneui::MouseButton::Left});
    expectEqual("floating composite header receives drag lifecycle",static_cast<int>(phases.size()),3);
    expectEqual("floating header release outside commits",static_cast<int>(phases.back()),2);
    phases.clear();
    const auto buttonFrame = button->frame();
    const oneui::Point buttonCenter{buttonFrame.x+buttonFrame.width/2,buttonFrame.y+buttonFrame.height/2};
    root.onMouseDown({buttonCenter,oneui::MouseButton::Left});
    root.onMouseUp({buttonCenter,oneui::MouseButton::Left});
    expectEqual("nested header button remains clickable",clicks,1);
    expectEqual("nested header button does not drag",static_cast<int>(phases.size()),0);
    root.onMouseDown({{50,40},oneui::MouseButton::Left});
    root.onMouseMove({{75,40}});
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Escape});
    expectEqual("floating header escape cancels",static_cast<int>(phases.back()),3);
    root.onMouseUp({{75,40},oneui::MouseButton::Left});
    expectEqual("cancel does not activate nested button",clicks,1);
}

void testMenuOverflowWheelAndKeyboardRevealLastItem() {
    oneui::Menu menu;
    for(int i=0;i<20;++i) menu.addItem(L"Command "+std::to_wstring(i));
    menu.setFrame({10,10,230,180});
    int selected=-1;
    menu.setOnItemActivated([&](int index){selected=index;});
    expectTrue("long menu accepts wheel",menu.onMouseWheel({{30,40},-100.0f}));
    menu.onMouseDown({{40,170},oneui::MouseButton::Left});
    menu.onMouseUp({{40,170},oneui::MouseButton::Left});
    expectEqual("wheel reveals last action for pointer",selected,19);
    menu.onKeyDown({oneui::Key::Home});
    menu.onKeyDown({oneui::Key::Enter});
    expectEqual("Home reveals first action",selected,0);
    menu.onKeyDown({oneui::Key::End});
    menu.onKeyDown({oneui::Key::Enter});
    expectEqual("End reveals last action",selected,19);
    expectTrue("clipped row cannot receive outside click",!menu.onMouseDown({{40,210},oneui::MouseButton::Left}));
    menu.clearItems(); menu.addItem(L"Only item");
    expectTrue("short menu does not consume scroll",!menu.onMouseWheel({{30,40},-1.0f}));
}

void testCompletionListSingleClickIsOptIn() {
    oneui::VirtualList list;
    list.setFrame({0,0,300,120});
    list.setItems({{L"ls -la",L"List files"},{L"ls -lh",L"Readable sizes"}});
    int activations=0;
    list.setOnActivated([&](int){++activations;});
    list.onMouseDown({{30,20},oneui::MouseButton::Left});
    list.onMouseUp({{30,20},oneui::MouseButton::Left});
    expectEqual("normal list click only selects",activations,0);
    list.setActivateOnSingleClick(true);
    list.onMouseDown({{30,20},oneui::MouseButton::Left});
    list.onMouseUp({{30,20},oneui::MouseButton::Left});
    expectEqual("completion click activates selected row too",activations,1);
}

void testTerminalCursorNotificationTracksRemoteEcho() {
    oneui::TerminalView view;
    view.setGrid(8, 20, std::vector<oneui::TerminalCell>(160));
    int moves = 0;
    view.setOnCursorChanged([&] { ++moves; });
    view.setCursor({2, 4, true});
    expectEqual("remote echo moves caret anchor", moves, 1);
    view.setCursor({2, 4, true});
    expectEqual("unchanged frame does not reschedule anchor", moves, 1);
    view.setCursor({3, 0, true});
    expectEqual("line wrap updates caret anchor", moves, 2);
    view.setOnCursorChanged(nullptr);
    view.setCursor({3, 1, true});
    expectEqual("removed caret listener is not called", moves, 2);
}

void testInteractiveSurfaceKeepsSemanticAndNestedKeyboardTargetsDistinct() {
    oneui::View root;
    root.setFrame(oneui::Rect{0.0f, 0.0f, 260.0f, 100.0f});

    auto surface = std::make_shared<oneui::InteractiveSurface>();
    surface->setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 80.0f});
    auto content = std::make_shared<oneui::View>();
    content->setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 80.0f});
    auto childButton = std::make_shared<oneui::Button>(L"Child action");
    childButton->setFrame(oneui::Rect{8.0f, 8.0f, 88.0f, 32.0f});

    int surfaceActivations = 0;
    int childActivations = 0;
    surface->setOnClick([&] { ++surfaceActivations; });
    childButton->setOnClick([&] { ++childActivations; });
    content->add(childButton);
    surface->setContent(content);
    root.add(surface);

    const oneui::MouseEvent blankClick{
        oneui::Point{180.0f, 60.0f}, oneui::MouseButton::Left};
    root.onMouseDown(blankClick);
    root.onMouseUp(blankClick);
    expectEqual("InteractiveSurface blank click focuses surface", surface->focused() ? 1 : 0, 1);
    expectEqual("InteractiveSurface blank click does not focus nested action", childButton->focused() ? 1 : 0, 0);

    root.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    expectEqual("InteractiveSurface Enter activates semantic action", surfaceActivations, 2);
    expectEqual("InteractiveSurface Enter does not activate nested action", childActivations, 0);

    const oneui::MouseEvent childClick{
        oneui::Point{20.0f, 20.0f}, oneui::MouseButton::Left};
    root.onMouseDown(childClick);
    root.onMouseUp(childClick);
    expectEqual("InteractiveSurface child click focuses nested action", childButton->focused() ? 1 : 0, 1);
    expectEqual("InteractiveSurface child pointer action fires once", childActivations, 1);

    root.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    expectEqual("InteractiveSurface delegates Enter to focused nested action", childActivations, 2);
    expectEqual("InteractiveSurface nested Enter does not duplicate semantic action", surfaceActivations, 2);
}

void testVirtualListCssControlsCompactTypographyAndScrollbar() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool parsed = sheet.addRulesFromCss(R"css(
        virtual-list.compact-data-list {
            content-background: transparent;
            font-size: 12px;
            font-weight: 600;
            detail-font-size: 11px;
            detail-font-weight: 400;
            text-inset: 9px;
            title-offset-y: 4px;
            detail-offset-y: 22px;
            scrollbar-color: #6d7188aa;
            scrollbar-width: 3px;
        }
        virtual-list.compact-data-list:hover {
            content-background: #253142;
        }
        virtual-list.compact-data-list:active {
            content-background: #34445a;
        }
    )css", &error);
    expectEqual("VirtualList compact CSS parses", parsed ? 1 : 0, 1);

    const auto style = oneui::listStyleOverrideFromStyleSheet(
        sheet,
        oneui::StyleNode{"virtual-list", {"compact-data-list"}, oneui::StyleStateNone});
    expectEqual("VirtualList CSS has a normal state", style.normal.has_value() ? 1 : 0, 1);
    if (!style.normal) {
        return;
    }
    expectNear("VirtualList CSS title font size", style.normal->titleFontSize.value_or(0.0f), 12.0f);
    expectNear("VirtualList CSS detail font size", style.normal->detailFontSize.value_or(0.0f), 11.0f);
    expectEqual("VirtualList CSS title font weight", style.normal->titleFontWeight.value_or(0), 600);
    expectNear("VirtualList CSS text inset", style.normal->textInset.value_or(0.0f), 9.0f);
    expectNear("VirtualList CSS title offset", style.normal->titleOffsetY.value_or(0.0f), 4.0f);
    expectNear("VirtualList CSS detail offset", style.normal->detailOffsetY.value_or(0.0f), 22.0f);
    expectNear("VirtualList CSS scrollbar width", style.normal->scrollbarWidth.value_or(0.0f), 3.0f);
    expectEqual("VirtualList CSS scrollbar alpha", style.normal->scrollbarColor->a, 170);

    oneui::VirtualList list;
    list.setItems({
        {L"Alpha", L"First"},
        {L"Beta", L"Second"},
        {L"Gamma", L"Third"},
        {L"Delta", L"Fourth"},
    });
    list.setRowHeight(44.0f);
    list.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 88.0f});
    list.setStyleOverride(style);
    list.setSelectedIndex(-1);
    RecordingCanvas canvas;
    list.paint(canvas);
    expectEqual(
        "VirtualList normal rows do not inherit hover state",
        countFillRectsWithColor(canvas, oneui::Color{37, 49, 66, 255}),
        0);
    expectEqual(
        "VirtualList normal rows do not inherit pressed state",
        countFillRectsWithColor(canvas, oneui::Color{52, 68, 90, 255}),
        0);
    const oneui::Color scrollbar{109, 113, 136, 170};
    const auto thumb = std::find_if(canvas.fillRects.begin(), canvas.fillRects.end(), [&](const FillRectCall& call) {
        return sameColor(call.color, scrollbar);
    });
    expectEqual("VirtualList paints configured scrollbar", thumb != canvas.fillRects.end() ? 1 : 0, 1);
    if (thumb != canvas.fillRects.end()) {
        expectNear("VirtualList paints configured scrollbar width", thumb->rect.width, 3.0f);
    }

    list.onMouseMove(oneui::MouseEvent{oneui::Point{20.0f, 60.0f}});
    RecordingCanvas hoverCanvas;
    list.paint(hoverCanvas);
    expectEqual(
        "VirtualList hover styles only the active row",
        countFillRectsWithColor(hoverCanvas, oneui::Color{37, 49, 66, 255}),
        1);
}

void testTreeViewStyleAdapterSharesListContract() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool parsed = sheet.addRulesFromCss(R"css(
        tree-view.data-list {
            background: #101820;
            color: #d5e3ff;
            border-color: #384963;
            border-width: 2px;
            border-radius: 7px;
            content-background: transparent;
            font-size: 13px;
            font-weight: 600;
            detail-font-size: 10px;
            detail-font-weight: 500;
        }
        tree-view.data-list:selected {
            content-background: #263f7a;
            color: #92b7ff;
        }
    )css", &error);
    expectEqual("TreeView CSS style parses", parsed ? 1 : 0, 1);

    oneui::TreeView tree;
    tree.setItems({
        oneui::TreeItem{L"root", L"", L"Root", L"", true},
        oneui::TreeItem{L"child", L"root", L"Child", L"Detail", true},
    });
    tree.setSelectedId(L"child");
    tree.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 88.0f});
    tree.setStyleOverride(oneui::treeViewStyleOverrideFromStyleSheet(
        sheet,
        oneui::StyleNode{"tree-view", {"data-list"}, oneui::StyleStateNone}));

    RecordingCanvas canvas;
    tree.paint(canvas);

    expectEqual("TreeView style adapter applies dark container", countFillRectsWithColor(canvas, oneui::Color{16, 24, 32}), 1);
    expectEqual("TreeView style adapter applies selected row", countFillRectsWithColor(canvas, oneui::Color{38, 63, 122}), 1);
    expectEqual("TreeView style adapter applies selected title", countTextsWithTextAndColor(canvas, L"Child", oneui::Color{146, 183, 255}), 1);
    const auto title = std::find_if(canvas.texts.begin(), canvas.texts.end(), [](const DrawTextCall& text) {
        return text.text == L"Child";
    });
    const auto detail = std::find_if(canvas.texts.begin(), canvas.texts.end(), [](const DrawTextCall& text) {
        return text.text == L"Detail";
    });
    expectEqual("TreeView paints the CSS title font", title != canvas.texts.end() ? 1 : 0, 1);
    expectEqual("TreeView paints the CSS detail font", detail != canvas.texts.end() ? 1 : 0, 1);
    if (title != canvas.texts.end()) {
        expectNear("TreeView applies CSS title font size", title->size, 13.0f);
        expectEqual("TreeView applies CSS title font weight", title->weight, 600);
    }
    if (detail != canvas.texts.end()) {
        expectNear("TreeView applies CSS detail font size", detail->size, 10.0f);
        expectEqual("TreeView applies CSS detail font weight", detail->weight, 500);
    }
}

void testTreeViewReportsStableReorderIdsAndPreservesToggleBehavior() {
    oneui::TreeView tree;
    tree.setItems({
        oneui::TreeItem{L"root", L"", L"Root", L"", true},
        oneui::TreeItem{L"alpha", L"root", L"Alpha", L"1", true},
        oneui::TreeItem{L"beta", L"root", L"Beta", L"2", true},
    });
    tree.setSelectedId(L"alpha");
    tree.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 96.0f});
    tree.setReorderEnabled(true);

    int reorderCount = 0;
    std::wstring sourceId;
    std::wstring targetId;
    tree.setOnReorderRequested([&](const std::wstring& source, const std::wstring& target) {
        ++reorderCount;
        sourceId = source;
        targetId = target;
    });

    tree.onMouseDown(oneui::MouseEvent{
        oneui::Point{60.0f, 48.0f}, oneui::MouseButton::Left});
    tree.onMouseMove(oneui::MouseEvent{oneui::Point{60.0f, 88.0f}});
    tree.onMouseUp(oneui::MouseEvent{
        oneui::Point{60.0f, 88.0f}, oneui::MouseButton::Left});
    expectEqual("TreeView drag emits one reorder request", reorderCount, 1);
    expectEqual("TreeView reorder source uses a stable ID", sourceId == L"alpha" ? 1 : 0, 1);
    expectEqual("TreeView reorder target uses a stable ID", targetId == L"beta" ? 1 : 0, 1);
    expectEqual("TreeView reorder preserves selection", tree.selectedId() == L"alpha" ? 1 : 0, 1);

    tree.onMouseDown(oneui::MouseEvent{
        oneui::Point{12.0f, 16.0f}, oneui::MouseButton::Left});
    tree.onMouseMove(oneui::MouseEvent{oneui::Point{12.0f, 80.0f}});
    tree.onMouseUp(oneui::MouseEvent{
        oneui::Point{12.0f, 16.0f}, oneui::MouseButton::Left});
    expectEqual("TreeView expansion toggle never starts a reorder", reorderCount, 1);
    expectEqual("TreeView expansion toggle keeps its original behavior", tree.isExpanded(L"root") ? 1 : 0, 0);

    tree.setExpanded(L"root", true);
    tree.setSelectedId(L"beta");
    oneui::KeyEvent altUp{oneui::Key::Up};
    altUp.alt = true;
    tree.onKeyDown(altUp);
    expectEqual("TreeView Alt+Up emits a reorder request", reorderCount, 2);
    expectEqual("TreeView keyboard reorder source uses selected ID", sourceId == L"beta" ? 1 : 0, 1);
    expectEqual("TreeView keyboard reorder target uses adjacent ID", targetId == L"alpha" ? 1 : 0, 1);
}

void testTreeViewOwnsTransientExternalDropTargetState() {
    oneui::TreeView tree;
    tree.setItems({
        oneui::TreeItem{L"all", L"", L"All hosts", L"", true},
        oneui::TreeItem{L"group:platform", L"", L"Platform", L"", true},
        oneui::TreeItem{L"group:database", L"", L"Database", L"", true},
    });
    tree.setFrame(oneui::Rect{20.0f, 40.0f, 220.0f, 96.0f});

    tree.updateExternalDropTarget(oneui::Point{80.0f, 88.0f});
    expectEqual(
        "TreeView external drop target uses the visible row stable ID",
        tree.externalDropTargetId() == L"group:platform" ? 1 : 0,
        1);

    tree.updateExternalDropTarget(oneui::Point{260.0f, 88.0f});
    expectEqual(
        "TreeView clears the external target outside its frame",
        tree.externalDropTargetId().empty() ? 1 : 0,
        1);

    tree.updateExternalDropTarget(oneui::Point{80.0f, 120.0f});
    tree.clearExternalDropTarget();
    expectEqual(
        "TreeView exposes explicit external target cleanup",
        tree.externalDropTargetId().empty() ? 1 : 0,
        1);
}

void testTableVirtualizesRowsAndMaintainsScrollSelection() {
    oneui::Table table;
    table.setColumns({
        oneui::TableColumn{L"Name", 120.0f},
        oneui::TableColumn{L"Address", 0.0f},
    });
    std::vector<std::vector<std::wstring>> rows;
    for (int index = 0; index < 1000; ++index) {
        rows.push_back({L"Host " + std::to_wstring(index), L"10.0.0." + std::to_wstring(index)});
    }
    table.setRows(std::move(rows));
    table.setRowHeight(28.0f);
    table.setFrame(oneui::Rect{0.0f, 0.0f, 320.0f, 144.0f});

    RecordingCanvas initial;
    table.paint(initial);
    expectEqual(
        "Table paints a bounded visible row set",
        static_cast<int>(initial.texts.size()) <= 14 ? 1 : 0,
        1);
    expectEqual(
        "Table does not paint a far offscreen row",
        countTextsWithTextAndColor(initial, L"Host 999", oneui::theme().text),
        0);

    table.setSelectedIndex(999);
    expectEqual("Table keeps the final row selected", table.selectedIndex(), 999);
    expectEqual(
        "Table reveals a selected offscreen row",
        table.scrollOffset() > 0.0f ? 1 : 0,
        1);
    expectNear("Table selected row scroll clamps to maximum", table.scrollOffset(), table.maxScrollOffset());

    RecordingCanvas scrolled;
    table.paint(scrolled);
    expectEqual(
        "Table paints the revealed final row",
        countTextsWithTextAndColor(scrolled, L"Host 999", oneui::theme().text),
        1);
}

void testTableUsesStandardSelectionAndRowCommands() {
    oneui::Table table;
    table.setColumns({oneui::TableColumn{L"Name", 0.0f}});
    table.setRows({{L"Alpha"}, {L"Beta"}, {L"Gamma"}, {L"Delta"}});
    table.setRowHeight(32.0f);
    table.setFrame(oneui::Rect{20.0f, 40.0f, 240.0f, 160.0f});
    table.setSelectionMode(oneui::SelectionMode::Multiple);
    table.setSelectedIndex(0);

    int activated = -1;
    int editRequested = -1;
    int contextIndex = -1;
    std::vector<int> deleteRequested;
    table.setOnActivated([&](int index) { activated = index; });
    table.setOnEditRequested([&](int index) { editRequested = index; });
    table.setOnDeleteRequested([&](const std::vector<int>& indices) {
        deleteRequested = indices;
    });
    table.setOnContextMenuRequested([&](int index, oneui::Point) { contextIndex = index; });

    const oneui::MouseEvent ctrlGamma{
        oneui::Point{80.0f, 40.0f + 32.0f + 2.0f * 32.0f + 12.0f},
        oneui::MouseButton::Left,
        false,
        true,
        false};
    table.onMouseDown(ctrlGamma);
    table.onMouseUp(ctrlGamma);
    expectEqual("Table Ctrl click keeps two selected rows", table.selectedIndices().size(), 2);

    const oneui::MouseEvent contextBeta{
        oneui::Point{80.0f, 40.0f + 32.0f + 1.0f * 32.0f + 12.0f},
        oneui::MouseButton::Right};
    table.onMouseDown(contextBeta);
    table.onMouseUp(contextBeta);
    expectEqual("Table context click selects its row", table.selectedIndex(), 1);
    expectEqual("Table reports the context row", contextIndex, 1);

    table.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
    table.onKeyDown(oneui::KeyEvent{oneui::Key::F2});
    table.onKeyDown(oneui::KeyEvent{oneui::Key::Delete});
    expectEqual("Table Enter activates the active row", activated, 1);
    expectEqual("Table F2 requests editing", editRequested, 1);
    expectEqual("Table Delete reports one selected row", deleteRequested.size(), 1);
    expectEqual("Table Delete reports the active row", deleteRequested.front(), 1);
}

void testTableSupportsInternalReorderAndStableExternalItemDrag() {
    oneui::Table table;
    table.setColumns({oneui::TableColumn{L"Name", 0.0f}});
    table.setRows({{L"Alpha"}, {L"Beta"}, {L"Gamma"}, {L"Delta"}});
    table.setRowHeight(32.0f);
    table.setFrame(oneui::Rect{20.0f, 40.0f, 240.0f, 160.0f});
    table.setReorderEnabled(true);
    table.setItemDragEnabled(true);
    expectEqual(
        "Table rejects mismatched external drag IDs",
        table.setItemDragIds({L"alpha", L"beta"}) ? 1 : 0,
        0);
    expectEqual(
        "Table accepts stable external drag IDs",
        table.setItemDragIds({L"alpha", L"beta", L"gamma", L"delta"}) ? 1 : 0,
        1);

    int reorderCount = 0;
    int sourceIndex = -1;
    int targetIndex = -1;
    table.setOnReorderRequested([&](int source, int target) {
        ++reorderCount;
        sourceIndex = source;
        targetIndex = target;
    });
    std::vector<oneui::ItemDragEvent> dragEvents;
    table.setOnItemDrag([&](const oneui::ItemDragEvent& event) {
        dragEvents.push_back(event);
    });

    const oneui::MouseEvent betaDown{
        oneui::Point{80.0f, 40.0f + 32.0f + 32.0f + 16.0f},
        oneui::MouseButton::Left};
    table.onMouseDown(betaDown);
    table.onMouseMove(oneui::MouseEvent{oneui::Point{80.0f, 184.0f}});
    table.onMouseUp(oneui::MouseEvent{
        oneui::Point{80.0f, 184.0f}, oneui::MouseButton::Left});
    expectEqual("Table internal drag emits one reorder request", reorderCount, 1);
    expectEqual("Table internal reorder reports source", sourceIndex, 1);
    expectEqual("Table internal reorder reports target", targetIndex, 3);
    expectEqual("Table internal reorder does not emit external drag", dragEvents.size(), 0);

    table.onMouseDown(betaDown);
    table.onMouseMove(oneui::MouseEvent{oneui::Point{280.0f, 120.0f}});
    table.onMouseMove(oneui::MouseEvent{oneui::Point{300.0f, 126.0f}});
    table.onMouseUp(oneui::MouseEvent{
        oneui::Point{300.0f, 126.0f}, oneui::MouseButton::Left});
    expectEqual("Table external drag emits three phases", dragEvents.size(), 3);
    if (dragEvents.size() == 3) {
        expectEqual(
            "Table external drag starts once",
            dragEvents[0].phase == oneui::ItemDragPhase::Started ? 1 : 0,
            1);
        expectEqual(
            "Table external drag updates once",
            dragEvents[1].phase == oneui::ItemDragPhase::Updated ? 1 : 0,
            1);
        expectEqual(
            "Table external drag drops once",
            dragEvents[2].phase == oneui::ItemDragPhase::Dropped ? 1 : 0,
            1);
        expectEqual(
            "Table external drag keeps the stable source ID",
            dragEvents[2].sourceId == L"beta" ? 1 : 0,
            1);
    }
    expectEqual("Table external drag does not reorder", reorderCount, 1);
}

void testTableCssAdapterMapsNativeTableStates() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool parsed = sheet.addRulesFromCss(R"css(
        table.host-table {
            background: #111827;
            color: #dbe4f0;
            border-color: #334155;
            border-width: 1px;
            border-radius: 5px;
            padding: 0 12px;
            content-background: #172033;
            placeholder-color: #94a3b8;
            scrollbar-color: #64748b;
            scrollbar-width: 5px;
        }
        table.host-table:hover { background: #182238; }
        table.host-table:active { background: #202c46; }
        table.host-table:selected { background: #29375f; }
    )css", &error);
    expectEqual("Table CSS parses", parsed ? 1 : 0, 1);

    const auto style = oneui::tableStyleOverrideFromStyleSheet(
        sheet,
        oneui::StyleNode{"table", {"host-table"}, oneui::StyleStateNone});
    const auto equalsColor = [](const std::optional<oneui::Color>& actual, oneui::Color expected) {
        return actual && actual->r == expected.r && actual->g == expected.g &&
            actual->b == expected.b && actual->a == expected.a;
    };
    expectEqual("Table CSS maps background", equalsColor(style.background, oneui::Color{17, 24, 39}) ? 1 : 0, 1);
    expectEqual("Table CSS maps header background", equalsColor(style.headerBackground, oneui::Color{23, 32, 51}) ? 1 : 0, 1);
    expectEqual("Table CSS maps header foreground", equalsColor(style.headerForeground, oneui::Color{148, 163, 184}) ? 1 : 0, 1);
    expectEqual("Table CSS maps cell foreground", equalsColor(style.cellForeground, oneui::Color{219, 228, 240}) ? 1 : 0, 1);
    expectEqual("Table CSS maps hover state", equalsColor(style.rowHovered, oneui::Color{24, 34, 56}) ? 1 : 0, 1);
    expectEqual("Table CSS maps pressed state", equalsColor(style.rowPressed, oneui::Color{32, 44, 70}) ? 1 : 0, 1);
    expectEqual("Table CSS maps selected state", equalsColor(style.rowSelected, oneui::Color{41, 55, 95}) ? 1 : 0, 1);
    expectNear("Table CSS maps scrollbar width", style.scrollbarWidth.value_or(0.0f), 5.0f);
}

void testTableStyleOverridePaintsCustomColorsAndGeometry() {
    oneui::Table table;
    table.setColumns({
        oneui::TableColumn{L"Name", 70.0f},
        oneui::TableColumn{L"Status", 0.0f},
    });
    table.setRows({
        {L"Acme", L"Live"},
        {L"Billing", L"Review"},
    });
    table.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 110.0f});

    const oneui::Color background{15, 23, 42};
    const oneui::Color border{71, 85, 105};
    const oneui::Color headerBackground{30, 41, 59};
    const oneui::Color headerForeground{203, 213, 225};
    const oneui::Color cellForeground{241, 245, 249};
    const oneui::Color gridLine{51, 65, 85};

    oneui::TableStyleOverride style;
    style.background = background;
    style.border = border;
    style.headerBackground = headerBackground;
    style.headerForeground = headerForeground;
    style.cellForeground = cellForeground;
    style.gridLine = gridLine;
    style.borderWidth = 2.0f;
    style.radius = 9.0f;
    style.headerHeight = 34.0f;
    style.cellPadding = oneui::Insets{0.0f, 14.0f};
    table.setStyleOverride(style);

    RecordingCanvas canvas;
    table.paint(canvas);

    expectEqual("Table style override background", countFillRectsWithColor(canvas, background), 1);
    expectEqual("Table style override border", countStrokeRectsWithColor(canvas, border), 1);
    expectEqual("Table style override header background", countFillRectsWithColor(canvas, headerBackground), 1);
    expectEqual("Table style override grid lines", countLinesWithColor(canvas, gridLine), 3);
    expectEqual("Table style override header text", countTextsWithTextAndColor(canvas, L"Name", headerForeground), 1);
    expectEqual("Table style override cell text", countTextsWithTextAndColor(canvas, L"Acme", cellForeground), 1);
    if (!canvas.fillRects.empty() && !canvas.strokeRects.empty()) {
        expectNear("Table style override radius reaches fillRect", canvas.fillRects[0].radius, 9.0f);
        expectNear("Table style override radius reaches strokeRect", canvas.strokeRects[0].radius, 9.0f);
        expectNear("Table style override borderWidth reaches strokeRect", canvas.strokeRects[0].width, 2.0f);
    }
    if (canvas.fillRects.size() >= 2) {
        expectRect("Table header height follows style", canvas.fillRects[1].rect, oneui::Rect{0.0f, 0.0f, 180.0f, 34.0f});
        const auto cell = std::find_if(canvas.texts.begin(), canvas.texts.end(), [](const DrawTextCall& text) {
            return text.text == L"Acme";
        });
        expectEqual("Table cell text exists for padding assertion", cell != canvas.texts.end() ? 1 : 0, 1);
        if (cell != canvas.texts.end()) {
            expectRect("Table cell padding follows style", cell->rect, oneui::Rect{14.0f, 34.0f, 42.0f, 38.0f});
        }
    }
}

void testTableHeaderInsetAndIconGapRemainIndependent() {
    oneui::Table table;
    table.setColumns({{L"Name", 0}});
    table.setFrame({0,0,300,100});
    table.setRowHeight(30);
    table.setSelectionColumnVisible(true);
    table.setSelectionColumnWidth(64);
    oneui::TableCell cell; cell.text=L"archive";
    cell.leadingIcon=oneui::IconSymbol::OutlineWorkbenchFolder;
    table.setRichRows({{cell}});
    oneui::TableStyleOverride style;
    style.cellPadding=oneui::Insets{0,12,0,16};
    style.headerTextInset=2; style.cellIconGap=18;
    table.setStyleOverride(style);
    RecordingCanvas canvas; table.paint(canvas);
    for (const auto& text : canvas.texts) {
        if (text.text==L"Name") expectNear("File header has its own inset",text.rect.x,66);
        if (text.text==L"archive") expectNear("File icon leaves a readable name gap",text.rect.x,116);
    }
    int activated=-1; table.setOnActivated([&](int row){activated=row;});
    table.setSelectedIndex(0); table.onKeyDown({oneui::Key::Enter});
    expectEqual("File styling preserves keyboard activation",activated,0);
    style.headerTextInset.reset(); style.cellIconGap=8;
    table.setStyleOverride(style); RecordingCanvas compact; table.paint(compact);
    for (const auto& text : compact.texts) {
        if (text.text==L"Name") expectNear("Default header follows cell inset",text.rect.x,80);
        if (text.text==L"archive") expectNear("Compact files use compact icon spacing",text.rect.x,106);
    }
}

void testTableRichCellsAndColumnDividerVisibility() {
    oneui::Table table;
    table.setColumns({
        oneui::TableColumn{L"Device", 160.0f},
        oneui::TableColumn{L"Status", 0.0f},
    });
    oneui::TableCell device;
    device.text = L"Gaming PC";
    device.leadingIcon = oneui::IconSymbol::Gamepad;
    device.foreground = oneui::Color{18, 20, 23};
    device.fontSize = 15.0f;
    device.fontWeight = 600;
    device.iconSize = 28.0f;
    oneui::TableCell status;
    status.text = L"Direct";
    status.indicator = oneui::Color{25, 185, 76};
    status.foreground = oneui::Color{25, 185, 76};
    table.setRichRows({{device, status}, {device, status}});
    table.setColumnDividersVisible(false);
    table.setFrame(oneui::Rect{0.0f, 0.0f, 260.0f, 120.0f});

    RecordingCanvas canvas;
    table.paint(canvas);

    expectEqual("Table stores rich rows", static_cast<int>(table.richRows().size()), 2);
    expectEqual("Table exposes hidden column dividers", table.columnDividersVisible() ? 1 : 0, 0);
    const auto deviceText = std::find_if(canvas.texts.begin(), canvas.texts.end(), [](const DrawTextCall& call) {
        return call.text == L"Gaming PC";
    });
    expectEqual("Table rich cell text paints", deviceText != canvas.texts.end() ? 1 : 0, 1);
    if (deviceText != canvas.texts.end()) {
        expectNear("Table rich cell font size", deviceText->size, 15.0f);
        expectEqual("Table rich cell font weight", deviceText->weight, 600);
    }
    expectEqual(
        "Table without column dividers only paints horizontal grid lines",
        countLinesWithColor(canvas, oneui::theme().border),
        2);
    expectEqual("Table rich status paints indicator", countFillEllipsesWithColor(canvas, oneui::Color{25, 185, 76}), 2);
}

void testWidgetSizeObserverUsesCommittedGeometryAndStableChildren() {
    auto first = std::make_shared<LayoutProbe>(oneui::Size{0, 46});
    auto second = std::make_shared<LayoutProbe>(oneui::Size{0, 46});
    oneui::Stack stack;
    stack.add(first); stack.add(second); stack.setGap(8);
    int calls = 0;
    stack.setOnSizeChanged([&](oneui::Size size) {
        ++calls;
        expectNear("Size observer sees committed width",stack.frame().width,size.width);
        stack.setDirection(size.width < 340 ? oneui::StackDirection::Column : oneui::StackDirection::Row);
    });
    stack.setFrame({0,0,240,100}); RecordingCanvas narrow; stack.paint(narrow);
    expectNear("Narrow second item is on next row",second->frame().y,54);
    stack.setFrame({0,0,700,100}); RecordingCanvas wide; stack.paint(wide);
    expectNear("Widening immediately restores columns",second->frame().y,0);
    expectNear("Wide second item has equal column",second->frame().x,354);
    expectTrue("Responsive layout preserves first object",stack.children().front().get() == first.get());
    stack.setFrame({10,20,700,100});
    expectEqual("Position-only moves do not notify size",calls,2);
    stack.setOnSizeChanged([&](oneui::Size) { ++calls; stack.setOnSizeChanged({}); });
    stack.setFrame({10,20,701,100}); stack.setFrame({10,20,702,100});
    expectEqual("Observer may clear itself safely",calls,3);
}

void testTableSortableHeadersHavePointerAndKeyboardActions() {
    oneui::Table table; table.setColumns({{L"Name",140},{L"Size",100}});
    table.setRows({{L"one",L"2"},{L"two",L"10"}}); table.setFrame({0,0,240,160}); table.setHeaderHeight(32);
    table.setHeaderSort(0,false);
    int calls=0,row=9,column=9;
    table.setOnCellAction([&](int r,int c){++calls;row=r;column=c;});
    table.onMouseDown({{50,16},oneui::MouseButton::Left}); table.onMouseUp({{50,16},oneui::MouseButton::Left});
    expectEqual("Sortable header pointer action",calls,1); expectEqual("Header action does not name a file row",row,-1); expectEqual("Name header index",column,0);
    table.onKeyDown({oneui::Key::Right}); table.onKeyDown({oneui::Key::Enter});
    expectEqual("Header supports keyboard sorting",column,1); expectEqual("Header keyboard calls once",calls,2);
    table.onKeyDown({oneui::Key::Down}); table.onKeyDown({oneui::Key::Up}); table.onKeyDown({oneui::Key::Enter});
    expectEqual("First row up returns to current sort header",column,0);
    table.onMouseDown({{50,16},oneui::MouseButton::Left}); table.onMouseUp({{190,16},oneui::MouseButton::Left});
    expectEqual("Mismatched header release does not sort",calls,3);
    table.setDisabled(true); table.onKeyDown({oneui::Key::Enter});
    expectEqual("Disabled headers cannot sort",calls,3);
}

void testTablePercentRenderingIsExplicitAndIndependentOfLanguage() {
    const oneui::Color progressColor{19, 97, 173};
    for (const auto& header : {L"使用率", L"Usage", L"Storage utilization"}) {
        oneui::Table table;
        table.setColumns({{header, 220}});
        table.setFrame({0, 0, 220, 80});
        oneui::TableCell cell;
        cell.text = L"50%";
        cell.indicator = progressColor;
        table.setRichRows({{cell}});
        RecordingCanvas plain;
        table.paint(plain);
        expectEqual("A heading never selects percentage rendering", countFillRectsWithColor(plain, progressColor), 0);

        table.setColumnKind(0, oneui::TableCellKind::Percent);
        RecordingCanvas percent;
        table.paint(percent);
        expectEqual("Percent rendering is available for every language", countFillRectsWithColor(percent, progressColor), 1);
        const auto fill = std::find_if(percent.fillRects.begin(), percent.fillRects.end(), [&](const auto& item) {
            return sameColor(item.color, progressColor);
        });
        if (fill != percent.fillRects.end() && fill != percent.fillRects.begin()) {
            const auto& track = *(fill - 1);
            expectNear("Percentage controls fill geometry", fill->rect.width, track.rect.width * 0.5f);
            expectTrue("Progress remains inside its column", track.rect.x + track.rect.width <= 220);
        }
        for (const auto& invalid : {L"unknown%", L"NaN%", L"inf%", L"50oops%", L"%", L"不可用",
                                   L"25,5%", L"++5%", L"0x1p4%", L"1e999%"}) {
            cell.text = invalid;
            table.setRichRows({{cell}});
            RecordingCanvas invalidCanvas;
            table.paint(invalidCanvas);
            expectEqual("Unavailable percentages remain text", countFillRectsWithColor(invalidCanvas, progressColor), 0);
        }
        for (const auto& value : {L"-20%", L"120%", L" +25.5% ", L"5e1%"}) {
            cell.text = value;
            table.setRichRows({{cell}});
            RecordingCanvas bounded;
            table.paint(bounded);
            expectEqual("Finite percentages are clamped", countFillRectsWithColor(bounded, progressColor), 1);
        }
        table.setColumnKind(0, oneui::TableCellKind::Text);
        RecordingCanvas restored;
        table.paint(restored);
        expectEqual("Text rendering can be restored", countFillRectsWithColor(restored, progressColor), 0);
    }
}

void testTableScrollbarDragDoesNotSelectOrActivateRows() {
    oneui::Table table;
    table.setColumns({{L"File", 0}}); table.setRowHeight(30); table.setHeaderHeight(30);
    std::vector<std::vector<std::wstring>> rows(100, {L"file"});
    table.setRows(rows); table.setFrame({0,0,240,150});
    const int originalSelection = table.selectedIndex();
    int actions=0; table.setOnActivated([&](int){++actions;});
    table.onMouseDown({{235, 40},oneui::MouseButton::Left});
    table.onMouseMove({{235, 400},oneui::MouseButton::Left});
    table.onMouseUp({{235,400},oneui::MouseButton::Left});
    expectNear("Table scrollbar drags to end beyond bounds",table.scrollOffset(),table.maxScrollOffset());
    expectEqual("Table scrollbar preserves selection",table.selectedIndex(),originalSelection);
    expectEqual("Table scrollbar never activates a row",actions,0);
    table.onMouseDown({{235,140},oneui::MouseButton::Left});
    table.onMouseUp({{235,-100},oneui::MouseButton::Left});
    expectNear("Table scrollbar drags back to beginning",table.scrollOffset(),0);
}

void testTableRichDetailsAndCellActions() {
    oneui::Table table;
    table.setColumns({{L"Process", 0.0f}, {L"CPU", 50.0f}, {L"", 28.0f}});
    table.setColumnPresentation(1, oneui::TextAlign::Right, false);
    table.setColumnPresentation(2, oneui::TextAlign::Center, true);
    table.setHeaderHeight(26.0f);
    oneui::TableStyleOverride presentation; presentation.cellPadding = oneui::Insets{0,4,0,4};
    table.setStyleOverride(presentation);
    table.setRowHeight(46.0f);
    table.setColumnDividersVisible(false);
    table.setFrame({0, 0, 240, 120});
    oneui::TableCell name; name.text = L"api"; name.detail = L"3124 deploy"; name.badge = L"S"; name.badgeForeground = oneui::Color{17, 143, 79}; name.badgeBackground = oneui::Color{0,0,0,0};
    oneui::TableCell cpu; cpu.text = L"12.8%"; cpu.alignment = oneui::TextAlign::Right;
    oneui::TableCell action; action.leadingIcon = oneui::IconSymbol::OutlineMore; action.iconSize = 14;
    table.setRichRows({{name, cpu, action}, {name, cpu, action}});
    RecordingCanvas canvas; table.paint(canvas);
    const auto detail = std::find_if(canvas.texts.begin(),canvas.texts.end(),[](const auto& c){return c.text == L"3124 deploy";});
    expectTrue("Table paints second line", detail != canvas.texts.end());
    expectEqual("Table status badge has independent semantic color", countTextsWithTextAndColor(canvas,L"S",oneui::Color{17,143,79}), 2);
    if (detail != canvas.texts.end()) expectNear("Table detail uses second baseline", detail->rect.y, 50.0f);
    const auto cpuText = std::find_if(canvas.texts.begin(),canvas.texts.end(),[](const auto& c){return c.text == L"12.8%";});
    expectTrue("Table preserves numeric alignment", cpuText != canvas.texts.end() && cpuText->align == oneui::TextAlign::Right);
    expectEqual("Table balances per-cell clipping", canvas.saves, canvas.restores);
    int calls = 0, row = -1, column = -1;
    table.setOnCellAction([&](int r,int c){++calls;row=r;column=c;});
    const oneui::MouseEvent click{{226,49},oneui::MouseButton::Left};
    table.onMouseDown(click); table.onMouseUp(click);
    expectEqual("Table action pointer count",calls,1); expectEqual("Table action row",row,0); expectEqual("Table action column",column,2);
    table.onMouseDown(click); table.onMouseUp({{180,49},oneui::MouseButton::Left});
    expectEqual("Table release in different column does not act",calls,1);
    table.setSelectedIndex(1); table.onKeyDown({oneui::Key::Space});
    expectEqual("Table keyboard action count",calls,2); expectEqual("Table keyboard selected row",row,1);
    table.setDisabled(true); table.onKeyDown({oneui::Key::Space});
    expectEqual("Table disabled action does not run",calls,2);
}

void testBusyProgressClipsItsTrack() {
    for (const auto frame : {oneui::Rect{37, 41, 200, 10}, oneui::Rect{37, 41, 10, 200}}) {
        oneui::ProgressBar progress;
        progress.setFrame(frame);
        progress.setIndeterminate(true);
        RecordingCanvas canvas;
        progress.paint(canvas);
        expectEqual("Animated leading edge is clipped", static_cast<int>(canvas.clips.size()), 1);
        if (!canvas.clips.empty()) expectRect("Busy clip respects track orientation", canvas.clips[0], frame);
        expectEqual("Busy paint balances canvas state", canvas.saves, canvas.restores);
    }
}

void testProgressBarSegmentBoundsAndValidation() {
    oneui::ProgressBar bar;
    bar.setFrame({0,0,200,4});
    const oneui::Color blue{30,130,230}, green{20,180,120};
    expectTrue("Progress segments accepted",bar.setSegments({{0.4,blue,L"Used"},{0.3,green,L"Cache"}}));
    expectNear("Progress aggregate value",static_cast<float>(bar.value()),0.7f);
    RecordingCanvas canvas; bar.paint(canvas);
    expectEqual("Progress segment clips",static_cast<int>(canvas.clips.size()),2);
    if (canvas.clips.size()==2) {
        expectRect("Progress first fraction",canvas.clips[0],{0,0,80,4});
        expectRect("Progress second fraction",canvas.clips[1],{80,0,60,4});
    }
    expectTrue("Progress rejects negative fraction",!bar.setSegments({{-0.1,blue,L"Invalid"}}));
    expectTrue("Progress rejects nonfinite fraction",!bar.setSegments({{std::numeric_limits<double>::infinity(),blue,L"Invalid"}}));
    expectNear("Progress invalid keeps previous value",static_cast<float>(bar.value()),0.7f);
    bar.setSegments({{0.8,blue,L"A"},{0.8,green,L"B"}});
    RecordingCanvas overflow; bar.paint(overflow);
    expectNear("Progress total saturates",static_cast<float>(bar.value()),1.0f);
    if (overflow.clips.size()==2) expectRect("Progress overflow ends at edge",overflow.clips[1],{160,0,40,4});
    expectTrue("Progress accessible total matches clipping", bar.accessibilityInfo().value.find(L"20.0%") != std::wstring::npos);
    bar.setFrame({0,0,4,200}); bar.setSegments({{0.4,blue,L"Used"},{0.3,green,L"Cache"}});
    RecordingCanvas vertical; bar.paint(vertical);
    if (vertical.clips.size()==2) {
        expectRect("Progress vertical first fraction",vertical.clips[0],{0,120,4,80});
        expectRect("Progress vertical second fraction",vertical.clips[1],{0,60,4,60});
    }
    bar.setValue(0.5); RecordingCanvas plain; bar.paint(plain);
    expectEqual("Progress scalar clears segment clips",static_cast<int>(plain.clips.size()),0);
    bar.setSegments({}); expectNear("Progress empty resets value",static_cast<float>(bar.value()),0.0f);
}

void testTableEmptyStyleOverrideKeepsDefaultPaint() {
    oneui::Table table;
    table.setColumns({oneui::TableColumn{L"Name", 0.0f}});
    table.setRows({{L"Acme"}});
    table.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 70.0f});
    table.setStyleOverride(oneui::TableStyleOverride{});

    RecordingCanvas canvas;
    table.paint(canvas);

    expectEqual("Table empty style override keeps background", countFillRectsWithColor(canvas, oneui::theme().surface), 1);
    expectEqual("Table empty style override keeps header background", countFillRectsWithColor(canvas, oneui::theme().surfaceMuted), 1);
    expectEqual("Table empty style override keeps cell text", countTextsWithTextAndColor(canvas, L"Acme", oneui::theme().text), 1);
}

void testTableDisabledStyleAndClearRestoresDefault() {
    oneui::Table table;
    table.setColumns({oneui::TableColumn{L"Name", 0.0f}});
    table.setRows({{L"Acme"}});
    table.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 70.0f});

    const oneui::Color disabledBackground{15, 23, 42};
    const oneui::Color disabledText{148, 163, 184};
    oneui::TableStyleOverride style;
    style.background = disabledBackground;
    style.headerBackground = disabledBackground;
    style.headerForeground = disabledText;
    style.cellForeground = disabledText;
    table.setStyleOverride(style);
    table.setDisabled(true);

    RecordingCanvas disabledCanvas;
    table.paint(disabledCanvas);

    expectEqual("Table style override applies while disabled", countFillRectsWithColor(disabledCanvas, disabledBackground), 2);
    expectEqual("Table disabled style text", countTextsWithColor(disabledCanvas, disabledText), 2);

    table.setDisabled(false);
    table.clearStyleOverride();
    RecordingCanvas defaultCanvas;
    table.paint(defaultCanvas);

    expectEqual("Table clearStyleOverride restores default background", countFillRectsWithColor(defaultCanvas, oneui::theme().surface), 1);
    expectEqual("Table clearStyleOverride removes disabled background", countFillRectsWithColor(defaultCanvas, disabledBackground), 0);
}

void testBadgeStyleOverridePaintsCustomColorsAndGeometry() {
    oneui::Badge badge(L"MVP", oneui::BadgeVariant::Accent);
    badge.setFrame(oneui::Rect{0.0f, 0.0f, 72.0f, 24.0f});

    const oneui::Color background{15, 23, 42};
    const oneui::Color foreground{241, 245, 249};
    const oneui::Color border{71, 85, 105};

    oneui::BadgeStyleOverride style;
    style.background = background;
    style.foreground = foreground;
    style.border = border;
    style.borderWidth = 2.0f;
    style.radius = 8.0f;
    style.padding = oneui::Insets{0.0f, 12.0f};
    style.fontSize = 13.0f;
    badge.setStyleOverride(style);

    RecordingCanvas canvas;
    badge.paint(canvas);

    expectEqual("Badge style override background", countFillRectsWithColor(canvas, background), 1);
    expectEqual("Badge style override border", countStrokeRectsWithColor(canvas, border), 1);
    expectEqual("Badge style override foreground", countTextsWithTextAndColor(canvas, L"MVP", foreground), 1);
    if (!canvas.fillRects.empty() && !canvas.strokeRects.empty() && !canvas.texts.empty()) {
        expectNear("Badge style override fill radius", canvas.fillRects[0].radius, 8.0f);
        expectNear("Badge style override stroke radius", canvas.strokeRects[0].radius, 8.0f);
        expectNear("Badge style override border width", canvas.strokeRects[0].width, 2.0f);
        expectRect("Badge style override padding", canvas.texts[0].rect, oneui::Rect{12.0f, 0.0f, 48.0f, 24.0f});
    }
}

void testBadgeEmptyStyleOverrideKeepsVariantPaintAndClearRestoresDefault() {
    oneui::Badge badge(L"Ok", oneui::BadgeVariant::Success);
    badge.setFrame(oneui::Rect{0.0f, 0.0f, 72.0f, 24.0f});
    badge.setStyleOverride(oneui::BadgeStyleOverride{});

    RecordingCanvas emptyCanvas;
    badge.paint(emptyCanvas);

    expectEqual("Badge empty style override keeps success background", countFillRectsWithColor(emptyCanvas, oneui::theme().successSoft), 1);
    expectEqual("Badge empty style override keeps success text", countTextsWithTextAndColor(emptyCanvas, L"Ok", oneui::theme().success), 1);

    const oneui::Color customBackground{15, 23, 42};
    oneui::BadgeStyleOverride style;
    style.background = customBackground;
    badge.setStyleOverride(style);
    badge.clearStyleOverride();

    RecordingCanvas defaultCanvas;
    badge.paint(defaultCanvas);

    expectEqual("Badge clearStyleOverride restores variant background", countFillRectsWithColor(defaultCanvas, oneui::theme().successSoft), 1);
    expectEqual("Badge clearStyleOverride removes custom background", countFillRectsWithColor(defaultCanvas, customBackground), 0);
}

void testProgressBarStyleOverridePaintsCustomColorsAndGeometry() {
    oneui::ProgressBar progress;
    progress.setValue(0.25);
    progress.setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 12.0f});

    const oneui::Color track{15, 23, 42};
    const oneui::Color fill{37, 99, 235};

    oneui::ProgressBarStyleOverride style;
    style.trackBackground = track;
    style.fill = fill;
    style.radius = 3.0f;
    progress.setStyleOverride(style);

    RecordingCanvas canvas;
    progress.paint(canvas);

    expectEqual("ProgressBar style override track", countFillRectsWithColor(canvas, track), 1);
    expectEqual("ProgressBar style override fill", countFillRectsWithColor(canvas, fill), 1);
    if (canvas.fillRects.size() >= 2) {
        expectNear("ProgressBar style override track radius", canvas.fillRects[0].radius, 3.0f);
        expectRect("ProgressBar style override fill width", canvas.fillRects[1].rect, oneui::Rect{0.0f, 0.0f, 50.0f, 12.0f});
    }
}

void testProgressBarSupportsSmoothAndIndeterminateModes() {
    oneui::ProgressBar progress;
    progress.setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 10.0f});
    progress.setSmooth(true, 180.0);
    progress.setAnimationsEnabled(false);
    progress.setValue(0.5);

    RecordingCanvas determinateCanvas;
    progress.paint(determinateCanvas);
    expectEqual("ProgressBar static smooth mode paints fill", static_cast<int>(determinateCanvas.fillRects.size()), 2);
    if (determinateCanvas.fillRects.size() >= 2) {
        expectRect(
            "ProgressBar static smooth mode preserves semantic value",
            determinateCanvas.fillRects[1].rect,
            oneui::Rect{0.0f, 0.0f, 100.0f, 10.0f});
    }

    progress.setIndeterminate(true);
    expectEqual("ProgressBar exposes indeterminate state", progress.indeterminate() ? 1 : 0, 1);
    RecordingCanvas indeterminateCanvas;
    progress.paint(indeterminateCanvas);
    expectEqual("ProgressBar indeterminate paints one restrained segment", static_cast<int>(indeterminateCanvas.fillRects.size()), 2);
    if (indeterminateCanvas.fillRects.size() >= 2) {
        expectNear("ProgressBar indeterminate segment width", indeterminateCanvas.fillRects[1].rect.width, 56.0f);
    }

    progress.setIndeterminate(false);
    expectEqual("ProgressBar returns to determinate state", progress.indeterminate() ? 1 : 0, 0);
}

void testProgressBarStartsAnimationWhenMounted() {
    oneui::ProgressBar progress;
    progress.setIndeterminate(true);
    int scheduled = 0;
    progress.setAnimationScheduler([&] { ++scheduled; });
    expectEqual("Busy progress starts when mounted", scheduled, 1);
    progress.setAnimationScheduler({});
    progress.setAnimationsEnabled(false);
    progress.setAnimationScheduler([&] { ++scheduled; });
    expectEqual("Mounting with reduced motion schedules no frame", scheduled, 1);
    progress.setAnimationsEnabled(true);
    expectEqual("Enabling motion resumes mounted progress", scheduled, 2);
}

void testProgressBarBusyPaintStaysInsideTrack() {
    for (const auto frame : {oneui::Rect{37, 41, 200, 10}, oneui::Rect{37, 41, 10, 200}}) {
        for (const bool disableFirst : {false, true}) {
            oneui::ProgressBar progress;
            progress.setFrame(frame);
            if (disableFirst) progress.setAnimationsEnabled(false);
            progress.setIndeterminate(true);
            if (!disableFirst) progress.setAnimationsEnabled(false);
            RecordingCanvas canvas;
            progress.paint(canvas);
            expectEqual("Busy progress clips exactly once", canvas.clips.size(), 1);
            expectEqual("Busy progress saves canvas", canvas.saves, 1);
            expectEqual("Busy progress restores canvas", canvas.restores, 1);
            if (!canvas.clips.empty()) expectRect("Busy clip is the track", canvas.clips[0], frame);
            expectEqual("Reduced motion paints a visible segment", canvas.fillRects.size(), 2);
            if (canvas.fillRects.size() >= 2) {
                const auto fill = canvas.fillRects[1].rect;
                expectEqual("Static busy segment stays fully visible",
                    fill.width > 0 && fill.height > 0 && fill.x >= frame.x && fill.y >= frame.y &&
                    fill.x + fill.width <= frame.x + frame.width && fill.y + fill.height <= frame.y + frame.height ? 1 : 0, 1);
            }
            expectEqual("Reduced motion does not keep the scheduler awake", progress.tickAnimations(1000) ? 1 : 0, 0);
        }
        oneui::ProgressBar animated;
        animated.setFrame(frame);
        animated.setIndeterminate(true);
        RecordingCanvas canvas;
        animated.paint(canvas); // First segment begins outside the track.
        expectEqual("Animated leading edge is clipped", canvas.clips.size(), 1);
        if (!canvas.clips.empty()) expectRect("Animation clip respects offset/orientation", canvas.clips[0], frame);
        expectEqual("Animated paint balances canvas state", canvas.saves, canvas.restores);
    }
}

void testSparklineClampsSamplesAndPaintsAStableSeries() {
    oneui::Sparkline sparkline;
    sparkline.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 48.0f});
    sparkline.setValues({-2.0, 0.25, 0.75, 4.0});

    oneui::StyleBox style;
    style.background.color = oneui::Color{17, 24, 39};
    style.foreground = oneui::Color{96, 165, 250};
    style.borderColor = oneui::Color{55, 65, 81};
    style.borderWidth = 2.0f;
    style.radius = 6.0f;
    sparkline.setStyleBox(style);

    RecordingCanvas canvas;
    sparkline.paint(canvas);

    expectEqual("Sparkline preserves sample count", static_cast<int>(sparkline.values().size()), 4);
    expectEqual("Sparkline clamps lower sample", static_cast<int>(sparkline.values().front()), 0);
    expectEqual("Sparkline clamps upper sample", static_cast<int>(sparkline.values().back()), 1);
    expectEqual("Sparkline paints grid and series segments", static_cast<int>(canvas.lines.size()), 4);
    expectEqual("Sparkline paints endpoint", static_cast<int>(canvas.fillEllipses.size()), 1);
}

void testDpiScaleContractCoversCommonWindowsSettings() {
    expectNear("DPI 100 percent scale", oneui::scaleFromDpiValue(96), 1.0f);
    expectNear("DPI 125 percent scale", oneui::scaleFromDpiValue(120), 1.25f);
    expectNear("DPI 150 percent scale", oneui::scaleFromDpiValue(144), 1.5f);
    expectNear("DPI zero falls back to one", oneui::scaleFromDpiValue(0), 1.0f);
}

void testVirtualListPaintsRichOperationalRows() {
    oneui::VirtualList list;
    list.setFrame(oneui::Rect{0.0f, 0.0f, 320.0f, 72.0f});
    oneui::VirtualListItem item;
    item.title = L"ERP management";
    item.detail = L"erp-demo.example.test";
    item.badge = L"HTTP";
    item.trailing = L"Running";
    item.indicatorVisible = true;
    item.indicatorColor = oneui::Color{34, 197, 94};
    item.trailingColor = oneui::Color{22, 163, 74};
    list.setRichItems({item});
    list.setRowHeight(72.0f);
    list.setRichMetrics(oneui::VirtualListRichMetrics{
        18.0f,
        8.0f,
        18.0f,
        4.0f,
        12.0f,
        6.0f,
        54.0f,
        6.0f});

    RecordingCanvas canvas;
    list.paint(canvas);

    expectEqual("VirtualList rich row paints status dot", static_cast<int>(canvas.fillEllipses.size()), 1);
    expectEqual("VirtualList rich row paints title badge detail and trailing", static_cast<int>(canvas.texts.size()), 4);
    expectNear("VirtualList rich row configurable status dot", canvas.fillEllipses.front().rect.width, 8.0f);
    expectNear("VirtualList rich row keeps trailing width metric", list.richMetrics().trailingWidth, 54.0f);

    const float previousOffset = list.scrollOffset();
    const int previousSelection = list.selectedIndex();
    item.trailing = L"Stopped";
    expectEqual("VirtualList rich row update succeeds", list.updateRichItem(0, item) ? 1 : 0, 1);
    expectNear("VirtualList rich row update preserves scroll", list.scrollOffset(), previousOffset);
    expectEqual("VirtualList rich row update preserves selection", list.selectedIndex(), previousSelection);

    list.setFrame(oneui::Rect{0.0f, 0.0f, 116.0f, 72.0f});
    RecordingCanvas narrowCanvas;
    list.paint(narrowCanvas);
    const auto trailingCall = std::find_if(
        narrowCanvas.texts.begin(),
        narrowCanvas.texts.end(),
        [](const DrawTextCall& call) { return call.align == oneui::TextAlign::Right; });
    const auto badgeCall = std::find_if(
        narrowCanvas.texts.begin(),
        narrowCanvas.texts.end(),
        [](const DrawTextCall& call) { return call.align == oneui::TextAlign::Center; });
    expectEqual("VirtualList narrow row still paints trailing", trailingCall != narrowCanvas.texts.end() ? 1 : 0, 1);
    expectEqual("VirtualList narrow row still paints badge", badgeCall != narrowCanvas.texts.end() ? 1 : 0, 1);
    if (trailingCall != narrowCanvas.texts.end() && badgeCall != narrowCanvas.texts.end()) {
        expectEqual(
            "VirtualList narrow row keeps badge before trailing",
            badgeCall->rect.x + badgeCall->rect.width <= trailingCall->rect.x + 0.001f ? 1 : 0,
            1);
    }
}

void testProgressBarDisabledStyleAndClearRestoresDefault() {
    oneui::ProgressBar progress;
    progress.setValue(0.5);
    progress.setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 10.0f});

    const oneui::Color customFill{20, 184, 166};
    const oneui::Color disabledFill{148, 163, 184};
    oneui::ProgressBarStyleOverride style;
    style.fill = customFill;
    style.disabledFill = disabledFill;
    progress.setStyleOverride(style);
    progress.setDisabled(true);

    RecordingCanvas disabledCanvas;
    progress.paint(disabledCanvas);

    expectEqual("ProgressBar disabled style uses disabled fill", countFillRectsWithColor(disabledCanvas, disabledFill), 1);
    expectEqual("ProgressBar disabled style ignores normal fill", countFillRectsWithColor(disabledCanvas, customFill), 0);

    progress.setDisabled(false);
    progress.clearStyleOverride();
    RecordingCanvas defaultCanvas;
    progress.paint(defaultCanvas);

    expectEqual("ProgressBar clearStyleOverride restores default fill", countFillRectsWithColor(defaultCanvas, oneui::theme().primary), 1);
    expectEqual("ProgressBar clearStyleOverride removes custom fill", countFillRectsWithColor(defaultCanvas, customFill), 0);
}

void testSeparatorStyleOverridePaintsCustomColorAndThickness() {
    oneui::Separator separator;
    separator.setFrame(oneui::Rect{0.0f, 0.0f, 160.0f, 8.0f});

    const oneui::Color color{71, 85, 105};
    oneui::SeparatorStyleOverride style;
    style.color = color;
    style.thickness = 2.0f;
    separator.setStyleOverride(style);

    RecordingCanvas canvas;
    separator.paint(canvas);

    expectEqual("Separator style override line color", countLinesWithColor(canvas, color), 1);
    if (!canvas.lines.empty()) {
        expectNear("Separator style override line thickness", canvas.lines[0].width, 2.0f);
        expectNear("Separator horizontal y remains centered", canvas.lines[0].from.y, 4.0f);
    }
}

void testSeparatorEmptyStyleOverrideAndClearRestoresDefault() {
    oneui::Separator separator(oneui::SeparatorOrientation::Vertical);
    separator.setFrame(oneui::Rect{0.0f, 0.0f, 8.0f, 160.0f});
    separator.setStyleOverride(oneui::SeparatorStyleOverride{});

    RecordingCanvas emptyCanvas;
    separator.paint(emptyCanvas);

    expectEqual("Separator empty style override keeps default border", countLinesWithColor(emptyCanvas, oneui::theme().border), 1);

    const oneui::Color customColor{15, 23, 42};
    oneui::SeparatorStyleOverride style;
    style.color = customColor;
    separator.setStyleOverride(style);
    separator.clearStyleOverride();

    RecordingCanvas defaultCanvas;
    separator.paint(defaultCanvas);

    expectEqual("Separator clearStyleOverride restores default border", countLinesWithColor(defaultCanvas, oneui::theme().border), 1);
    expectEqual("Separator clearStyleOverride removes custom color", countLinesWithColor(defaultCanvas, customColor), 0);
}

void testSliderMouseFocusIsNotFocusVisible() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 260.0f, 80.0f});

    auto slider = std::make_shared<oneui::Slider>();
    slider->setFrame(oneui::Rect{10.0f, 10.0f, 220.0f, 32.0f});
    view.add(slider);

    view.onMouseDown(oneui::MouseEvent{oneui::Point{120.0f, 26.0f}});

    expectEqual("Slider mouse focus focused", slider->focused() ? 1 : 0, 1);
    expectEqual("Slider mouse focus is not focus-visible", slider->focusVisible() ? 1 : 0, 0);
}

void testSliderKeyboardFocusVisible() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 280.0f, 120.0f});

    auto first = std::make_shared<oneui::Slider>();
    first->setFrame(oneui::Rect{10.0f, 10.0f, 220.0f, 32.0f});
    auto second = std::make_shared<oneui::Slider>();
    second->setFrame(oneui::Rect{10.0f, 52.0f, 220.0f, 32.0f});

    view.add(first);
    view.add(second);
    view.onFocusChanged(true);

    view.onKeyDown(oneui::KeyEvent{oneui::Key::Tab});

    expectEqual("Slider Tab focus focused", second->focused() ? 1 : 0, 1);
    expectEqual("Slider Tab focus is focus-visible", second->focusVisible() ? 1 : 0, 1);
}

void testSliderStyleOverridePaintsCustomColorsAndGeometry() {
    oneui::Slider slider;
    slider.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 32.0f});
    slider.setValue(0.5);

    const oneui::Color track{11, 22, 33};
    const oneui::Color fill{44, 55, 66};
    const oneui::Color thumb{77, 88, 99};
    const oneui::Color thumbBorder{111, 122, 133};
    oneui::SliderStyleOverride style;
    oneui::SliderStateStyleOverride normal;
    normal.trackBackground = track;
    normal.trackFill = fill;
    normal.thumbBackground = thumb;
    normal.thumbBorder = thumbBorder;
    normal.trackHeight = 6.0f;
    normal.thumbSize = 20.0f;
    normal.thumbBorderWidth = 2.0f;
    style.normal = normal;
    slider.setStyleOverride(style);

    RecordingCanvas canvas;
    slider.paint(canvas);

    expectEqual("Slider style override track", countFillRectsWithColor(canvas, track), 1);
    expectEqual("Slider style override fill", countFillRectsWithColor(canvas, fill), 1);
    expectEqual("Slider style override thumb", countFillRectsWithColor(canvas, thumb), 1);
    expectEqual("Slider style override thumb border", countStrokeRectsWithColor(canvas, thumbBorder), 1);
    if (canvas.fillRects.size() >= 3) {
        expectRect("Slider style override track geometry", canvas.fillRects[0].rect, oneui::Rect{10.0f, 13.0f, 100.0f, 6.0f});
        expectRect("Slider style override fill geometry", canvas.fillRects[1].rect, oneui::Rect{10.0f, 13.0f, 50.0f, 6.0f});
        expectRect("Slider style override thumb geometry", canvas.fillRects[2].rect, oneui::Rect{50.0f, 6.0f, 20.0f, 20.0f});
    }
}

void testSliderEmptyStyleOverrideKeepsDefaultPaint() {
    oneui::Slider slider;
    slider.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 32.0f});
    slider.setValue(0.5);
    slider.setStyleOverride(oneui::SliderStyleOverride{});

    RecordingCanvas canvas;
    slider.paint(canvas);

    expectEqual("Slider empty style override keeps default track", countFillRectsWithColor(canvas, oneui::Color{226, 232, 240}), 1);
    expectEqual("Slider empty style override keeps default fill", countFillRectsWithColor(canvas, oneui::theme().primary), 2);
}

void testSliderStyleOverrideCanHideFocusRingAndStylePressed() {
    oneui::Slider slider;
    slider.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 32.0f});
    slider.onFocusChanged(true);
    slider.setFocusVisible(true);

    const oneui::Color pressedThumb{7, 8, 9};
    oneui::SliderStyleOverride style;
    oneui::SliderStateStyleOverride pressed;
    pressed.thumbBackground = pressedThumb;
    style.pressed = pressed;

    oneui::SliderStateStyleOverride focus;
    oneui::FocusRingStyleOverride ring;
    ring.visible = false;
    focus.focusRing = ring;
    style.focusVisible = focus;
    slider.setStyleOverride(style);

    slider.onMouseDown(oneui::MouseEvent{oneui::Point{60.0f, 16.0f}});
    RecordingCanvas canvas;
    slider.paint(canvas);

    expectEqual("Slider style override pressed thumb", countFillRectsWithColor(canvas, pressedThumb), 1);
    expectEqual("Slider style override hides focus ring", countPrimaryOrThickStrokeRects(canvas), 0);
}

void testSliderDisabledStyleOverrideWinsAndClearRestoresDefault() {
    oneui::Slider slider;
    slider.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 32.0f});
    slider.setValue(0.5);

    const oneui::Color hoveredThumb{10, 20, 30};
    const oneui::Color disabledThumb{40, 50, 60};
    oneui::SliderStyleOverride style;
    oneui::SliderStateStyleOverride hovered;
    hovered.thumbBackground = hoveredThumb;
    style.hovered = hovered;
    oneui::SliderStateStyleOverride disabled;
    disabled.thumbBackground = disabledThumb;
    disabled.trackFill = oneui::Color{70, 80, 90};
    style.disabled = disabled;
    slider.setStyleOverride(style);

    slider.onMouseMove(oneui::MouseEvent{oneui::Point{60.0f, 16.0f}});
    slider.setDisabled(true);

    RecordingCanvas disabledCanvas;
    slider.paint(disabledCanvas);

    expectEqual("Slider disabled style override wins over hover", countFillRectsWithColor(disabledCanvas, disabledThumb), 1);
    expectEqual("Slider hovered style override ignored while disabled", countFillRectsWithColor(disabledCanvas, hoveredThumb), 0);

    slider.setDisabled(false);
    slider.clearStyleOverride();
    RecordingCanvas defaultCanvas;
    slider.paint(defaultCanvas);

    expectEqual("Slider clearStyleOverride restores default fill and thumb", countFillRectsWithColor(defaultCanvas, oneui::theme().primary), 2);
}

void testNestedButtonKeyboardFocusVisible() {
    oneui::View outer;
    outer.setFrame(oneui::Rect{0.0f, 0.0f, 300.0f, 120.0f});

    auto inner = std::make_shared<oneui::View>();
    inner->setFrame(oneui::Rect{10.0f, 10.0f, 220.0f, 80.0f});

    auto button = std::make_shared<oneui::Button>(L"Nested");
    button->setFrame(oneui::Rect{20.0f, 20.0f, 100.0f, 36.0f});

    inner->add(button);
    outer.add(inner);
    outer.onFocusChanged(true);

    expectEqual("Nested Button initial focus is not focus-visible", button->focusVisible() ? 1 : 0, 0);

    outer.onKeyDown(oneui::KeyEvent{oneui::Key::Tab});

    expectEqual("Nested Button Tab focus focused", button->focused() ? 1 : 0, 1);
    expectEqual("Nested Button Tab focus is focus-visible", button->focusVisible() ? 1 : 0, 1);
}

void testFieldMouseFocusIsNotFocusVisible() {
    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 260.0f, 120.0f});

    auto textField = std::make_shared<oneui::TextField>(L"Name");
    textField->setFrame(oneui::Rect{10.0f, 10.0f, 120.0f, 30.0f});

    auto select = std::make_shared<oneui::Select>();
    select->setFrame(oneui::Rect{10.0f, 50.0f, 120.0f, 30.0f});
    select->setItems({L"One", L"Two"});

    view.add(textField);
    view.add(select);

    view.onMouseDown(oneui::MouseEvent{oneui::Point{20.0f, 20.0f}});
    expectEqual("TextField mouse focus focused", textField->focused() ? 1 : 0, 1);
    expectEqual("TextField mouse focus is not focus-visible", textField->focusVisible() ? 1 : 0, 0);
    RecordingCanvas textFieldCanvas;
    textField->paint(textFieldCanvas);
    expectEqual("TextField mouse focus does not paint keyboard focus ring", countPrimaryOrThickStrokeRects(textFieldCanvas), 0);

    view.onMouseDown(oneui::MouseEvent{oneui::Point{20.0f, 60.0f}});
    expectEqual("Select mouse focus focused", select->focused() ? 1 : 0, 1);
    expectEqual("Select mouse focus is not focus-visible", select->focusVisible() ? 1 : 0, 0);
    RecordingCanvas selectCanvas;
    select->paint(selectCanvas);
    expectEqual("Select mouse focus does not paint keyboard focus ring", countPrimaryOrThickStrokeRects(selectCanvas), 0);
}

void testFieldKeyboardFocusVisible() {
    oneui::OverlayHost host;
    host.setFrame(oneui::Rect{0.0f, 0.0f, 260.0f, 120.0f});

    auto view = std::make_shared<oneui::View>();
    view->setFrame(oneui::Rect{0.0f, 0.0f, 260.0f, 120.0f});

    auto textField = std::make_shared<oneui::TextField>(L"Name");
    textField->setFrame(oneui::Rect{10.0f, 10.0f, 120.0f, 30.0f});

    auto select = std::make_shared<oneui::Select>();
    select->setFrame(oneui::Rect{10.0f, 50.0f, 120.0f, 30.0f});
    select->setItems({L"One", L"Two"});

    view->add(textField);
    view->add(select);
    host.setContent(view);
    host.onFocusChanged(true);
    host.setFocusVisible(true);

    host.onKeyDown(oneui::KeyEvent{oneui::Key::Tab});
    expectEqual("Select keyboard focus focused", select->focused() ? 1 : 0, 1);
    expectEqual("Select keyboard focus is focus-visible", select->focusVisible() ? 1 : 0, 1);

    host.onKeyDown(oneui::KeyEvent{oneui::Key::Tab});
    expectEqual("TextField keyboard focus focused", textField->focused() ? 1 : 0, 1);
    expectEqual("TextField keyboard focus is focus-visible", textField->focusVisible() ? 1 : 0, 1);
}

void openSelectForPaint(oneui::Select& select) {
    select.onMouseDown(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});
    select.onMouseUp(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});
}

void testSelectStyleOverridePaintsCustomColorsAndPopupGeometry() {
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 140.0f, 32.0f});
    select.setItems({L"Windows", L"Linux", L"macOS"});
    select.setSelectedIndex(1);

    const oneui::Color background{12, 34, 56};
    const oneui::Color foreground{230, 240, 250};
    const oneui::Color border{90, 110, 130};
    const oneui::Color arrow{200, 210, 220};
    const oneui::Color popupBackground{245, 247, 250};
    const oneui::Color popupBorder{55, 65, 81};
    const oneui::Color popupShadow{1, 2, 3, 44};
    const oneui::Color hoverBackground{224, 231, 255};
    const oneui::Color selectedBackground{220, 252, 231};
    const oneui::Color selectedForeground{22, 101, 52};

    oneui::SelectStyleOverride style;
    oneui::SelectStateStyleOverride normal;
    normal.fontSize = 11.0f;
    normal.background = background;
    normal.foreground = foreground;
    normal.border = border;
    normal.arrowColor = arrow;
    normal.popupBackground = popupBackground;
    normal.popupBorder = popupBorder;
    normal.popupShadow = popupShadow;
    normal.padding = oneui::Insets{0.0f, 14.0f};
    normal.popupOffset = 8.0f;
    normal.optionInset = oneui::Insets{3.0f, 5.0f};
    style.normal = normal;
    oneui::SelectStateStyleOverride hovered;
    hovered.optionBackground = hoverBackground;
    style.hovered = hovered;
    oneui::SelectStateStyleOverride selected;
    selected.selectedOptionBackground = selectedBackground;
    selected.selectedOptionForeground = selectedForeground;
    style.selected = selected;
    select.setStyleOverride(style);

    openSelectForPaint(select);
    select.onMouseMove(oneui::MouseEvent{oneui::Point{10.0f, 44.0f}});

    RecordingCanvas canvas;
    select.paint(canvas);

    for (const auto& text : canvas.texts) expectNear("Select field and options respect font size", text.size, 11.0f);
    expectEqual("Select style override field background", countFillRectsWithColor(canvas, background), 1);
    expectEqual("Select style override field border", countStrokeRectsWithColor(canvas, border), 1);
    expectEqual("Select style override field text", countTextsWithTextAndColor(canvas, L"Linux", foreground), 1);
    expectEqual("Select style override arrow", countLinesWithColor(canvas, arrow), 2);
    expectEqual("Select style override popup background", countFillRectsWithColor(canvas, popupBackground), 1);
    expectEqual("Select style override popup border", countStrokeRectsWithColor(canvas, popupBorder), 1);
    expectEqual("Select style override popup shadow", countFillRectsWithColor(canvas, popupShadow), 1);
    expectEqual("Select style override hovered option", countFillRectsWithColor(canvas, hoverBackground), 1);
    expectEqual("Select style override selected option", countFillRectsWithColor(canvas, selectedBackground), 1);
    expectEqual("Select style override selected option text", countTextsWithTextAndColor(canvas, L"Linux", selectedForeground), 1);
    if (canvas.fillRects.size() >= 3) {
        expectRect("Select popup offset follows style", canvas.fillRects[2].rect, oneui::Rect{0.0f, 40.0f, 140.0f, 96.0f});
    }
}

void testSelectPopupGeometryUsesPopupPlacementAdapter() {
    oneui::Select select;
    const oneui::Rect anchor{20.0f, 30.0f, 80.0f, 24.0f};
    select.setFrame(anchor);
    select.setItems({L"Windows", L"Linux"});

    const oneui::Color popupBackground{17, 24, 39};
    oneui::SelectStyleOverride style;
    oneui::SelectStateStyleOverride normal;
    normal.popupBackground = popupBackground;
    normal.popupOffset = 6.0f;
    style.normal = normal;
    select.setStyleOverride(style);

    select.onKeyDown(oneui::KeyEvent{oneui::Key::Space});

    RecordingCanvas canvas;
    canvas.viewportOverride = oneui::Rect{-1000.0f, -1000.0f, 2000.0f, 2000.0f};
    select.paint(canvas);

    const auto expected = oneui::PopupPlacement::resolve(oneui::PopupPlacementRequest{
        anchor,
        oneui::Size{80.0f, 56.0f},
        oneui::Rect{-1000.0f, -1000.0f, 2000.0f, 2000.0f},
        oneui::PopupPreferredPlacement::BottomStart,
        6.0f
    });

    bool found = false;
    for (const auto& fill : canvas.fillRects) {
        if (sameColor(fill.color, popupBackground)) {
            expectRect("Select popup geometry delegates to PopupPlacement", fill.rect, expected.rect);
            found = true;
        }
    }
    expectEqual("Select popup geometry paints popup background", found ? 1 : 0, 1);
}

void testSelectPopupFlipsInsideBottomViewportAndAcceptsPointerSelection() {
    oneui::Select select;
    select.setFrame(oneui::Rect{20.0f, 180.0f, 120.0f, 30.0f});
    select.setItems({L"0.5x", L"1x", L"1.5x", L"2x", L"4x"});
    select.setSelectedIndex(1);

    RecordingCanvas canvas;
    canvas.viewportOverride = oneui::Rect{0.0f, 0.0f, 300.0f, 220.0f};
    select.paint(canvas);
    const oneui::Point anchorPoint{30.0f, 190.0f};
    select.onMouseDown(oneui::MouseEvent{anchorPoint});
    select.onMouseUp(oneui::MouseEvent{anchorPoint});
    select.paint(canvas);

    const oneui::Rect expectedPopup{20.0f, 26.0f, 120.0f, 150.0f};
    bool found = false;
    for (const auto& fill : canvas.fillRects) {
        if (sameColor(fill.color, oneui::theme().surface) &&
            fill.rect.x == expectedPopup.x && fill.rect.y == expectedPopup.y &&
            fill.rect.width == expectedPopup.width && fill.rect.height == expectedPopup.height) {
            found = true;
        }
    }
    expectEqual("Select bottom-edge popup flips above anchor", found ? 1 : 0, 1);

    int changedIndex = -1;
    int changedCount = 0;
    select.setOnChanged([&](int index) {
        changedIndex = index;
        ++changedCount;
    });
    const oneui::Point thirdOption{40.0f, 101.0f};
    expectEqual("Select flipped popup pointer down handled", select.onMouseDown(oneui::MouseEvent{thirdOption}) ? 1 : 0, 1);
    expectEqual("Select flipped popup pointer up handled", select.onMouseUp(oneui::MouseEvent{thirdOption}) ? 1 : 0, 1);
    expectEqual("Select flipped popup changes selected index", select.selectedIndex(), 2);
    expectEqual("Select flipped popup reports selected index", changedIndex, 2);
    expectEqual("Select flipped popup reports one change", changedCount, 1);
}

void testSelectEmptyStyleOverrideKeepsDefaultPaint() {
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 140.0f, 32.0f});
    select.setItems({L"Windows", L"Linux"});
    select.setSelectedIndex(1);
    select.setStyleOverride(oneui::SelectStyleOverride{});

    RecordingCanvas canvas;
    select.paint(canvas);

    expectEqual("Select empty style override keeps field background", countFillRectsWithColor(canvas, oneui::theme().surface), 1);
    expectEqual("Select empty style override keeps field border", countStrokeRectsWithColor(canvas, oneui::theme().border), 1);
    expectEqual("Select empty style override keeps field text", countTextsWithTextAndColor(canvas, L"Linux", oneui::theme().text), 1);
}

void testSelectDefaultStatesUseSemanticThemeTokens() {
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 140.0f, 32.0f});
    select.setItems({L"Windows", L"Linux", L"macOS"});
    select.setSelectedIndex(1);

    select.onMouseMove(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});
    RecordingCanvas hoveredCanvas;
    select.paint(hoveredCanvas);
    expectEqual("Select hovered field uses semantic hover background", countFillRectsWithColor(hoveredCanvas, oneui::theme().hoverBackground), 1);

    select.onMouseDown(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});
    RecordingCanvas pressedCanvas;
    select.paint(pressedCanvas);
    expectEqual("Select pressed field uses semantic pressed background", countFillRectsWithColor(pressedCanvas, oneui::theme().pressedBackground), 1);

    select.onMouseUp(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});
    select.onMouseMove(oneui::MouseEvent{oneui::Point{10.0f, 44.0f}});
    RecordingCanvas popupCanvas;
    select.paint(popupCanvas);
    expectEqual("Select selected option uses semantic selected background", countFillRectsWithColor(popupCanvas, oneui::theme().selectedBackground), 1);
    expectEqual("Select hovered option uses semantic hover background", countFillRectsWithColor(popupCanvas, oneui::theme().hoverBackground), 1);
}

void testSelectStyleOverrideCanHideFocusRingAndStylePressed() {
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 140.0f, 32.0f});
    select.setItems({L"Windows", L"Linux"});
    select.onFocusChanged(true);
    select.setFocusVisible(true);

    const oneui::Color pressedBackground{30, 41, 59};
    oneui::SelectStyleOverride style;
    oneui::SelectStateStyleOverride pressed;
    pressed.background = pressedBackground;
    style.pressed = pressed;
    oneui::SelectStateStyleOverride focus;
    oneui::FocusRingStyleOverride ring;
    ring.visible = false;
    focus.focusRing = ring;
    style.focusVisible = focus;
    select.setStyleOverride(style);

    select.onMouseDown(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});

    RecordingCanvas canvas;
    select.paint(canvas);

    expectEqual("Select pressed style background", countFillRectsWithColor(canvas, pressedBackground), 1);
    expectEqual("Select style override hides focus ring", countPrimaryOrThickStrokeRects(canvas), 0);
}

void testSelectDisabledStyleOverrideWinsAndClearRestoresDefault() {
    oneui::Select select;
    select.setFrame(oneui::Rect{0.0f, 0.0f, 140.0f, 32.0f});
    select.setItems({L"Windows", L"Linux"});

    const oneui::Color hoveredBackground{224, 231, 255};
    const oneui::Color disabledBackground{15, 23, 42};
    const oneui::Color disabledForeground{148, 163, 184};
    oneui::SelectStyleOverride style;
    oneui::SelectStateStyleOverride hovered;
    hovered.background = hoveredBackground;
    style.hovered = hovered;
    oneui::SelectStateStyleOverride disabled;
    disabled.background = disabledBackground;
    disabled.foreground = disabledForeground;
    disabled.arrowColor = disabledForeground;
    style.disabled = disabled;
    select.setStyleOverride(style);

    select.onMouseMove(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});
    select.setDisabled(true);

    RecordingCanvas disabledCanvas;
    select.paint(disabledCanvas);

    expectEqual("Select disabled style background wins", countFillRectsWithColor(disabledCanvas, disabledBackground), 1);
    expectEqual("Select hovered field style ignored while disabled", countFillRectsWithColor(disabledCanvas, hoveredBackground), 0);
    expectEqual("Select disabled style foreground wins", countTextsWithColor(disabledCanvas, disabledForeground), 1);

    select.setDisabled(false);
    select.clearStyleOverride();
    RecordingCanvas defaultCanvas;
    select.paint(defaultCanvas);

    expectEqual("Select clearStyleOverride restores default field background", countFillRectsWithColor(defaultCanvas, oneui::theme().surface), 1);
    expectEqual("Select clearStyleOverride removes disabled background", countFillRectsWithColor(defaultCanvas, disabledBackground), 0);
}

void testTextFieldCaretEditingKeys() {
    oneui::TextField field(L"Name");
    field.setText(L"abcd");

    int changes = 0;
    field.setOnChanged([&](const std::wstring&) {
        ++changes;
    });

    field.setCaretIndex(2);
    expectEqual("TextField setCaretIndex clamps inside text", static_cast<int>(field.caretIndex()), 2);

    field.onTextInput(L'X');
    expectWideEqual("TextField inserts text at caret", field.text(), L"abXcd");
    expectEqual("TextField insertion advances caret", static_cast<int>(field.caretIndex()), 3);
    expectEqual("TextField insertion emits once", changes, 1);

    field.onKeyDown(oneui::KeyEvent{oneui::Key::Home});
    expectEqual("TextField Home moves caret to start", static_cast<int>(field.caretIndex()), 0);
    expectEqual("TextField Home does not emit change", changes, 1);

    field.onKeyDown(oneui::KeyEvent{oneui::Key::Delete});
    expectWideEqual("TextField Delete removes at caret", field.text(), L"bXcd");
    expectEqual("TextField Delete keeps caret at removal index", static_cast<int>(field.caretIndex()), 0);
    expectEqual("TextField Delete emits once", changes, 2);

    field.onKeyDown(oneui::KeyEvent{oneui::Key::End});
    expectEqual("TextField End moves caret to end", static_cast<int>(field.caretIndex()), 4);
    expectEqual("TextField End does not emit change", changes, 2);

    field.onKeyDown(oneui::KeyEvent{oneui::Key::Backspace});
    expectWideEqual("TextField Backspace removes before caret", field.text(), L"bXc");
    expectEqual("TextField Backspace moves caret left", static_cast<int>(field.caretIndex()), 3);
    expectEqual("TextField Backspace emits once", changes, 3);

    field.onKeyDown(oneui::KeyEvent{oneui::Key::Delete});
    expectWideEqual("TextField Delete at end is noop", field.text(), L"bXc");
    expectEqual("TextField Delete at end keeps change count", changes, 3);
}

void testTextFieldSingleLineEnterSubmitsWithoutEditing() {
    oneui::TextField field(L"Remote path");
    field.setText(L"/srv/releases");
    int submissions = 0;
    std::wstring submitted;
    field.setOnSubmitted([&](const std::wstring& value) {
        ++submissions;
        submitted = value;
    });

    expectEqual(
        "TextField single-line Enter is handled by submit callback",
        field.onKeyDown(oneui::KeyEvent{oneui::Key::Enter}) ? 1 : 0,
        1);
    expectEqual("TextField single-line Enter submits once", submissions, 1);
    expectWideEqual("TextField single-line Enter submits current value", submitted, L"/srv/releases");
    expectWideEqual("TextField single-line Enter does not mutate text", field.text(), L"/srv/releases");
}

void testTextFieldSelectionEditingKeys() {
    oneui::TextField field(L"Name");
    field.setText(L"abcde");

    int changes = 0;
    field.setOnChanged([&](const std::wstring&) {
        ++changes;
    });

    field.setCaretIndex(1);
    field.onKeyDown(oneui::KeyEvent{oneui::Key::Right, true});
    field.onKeyDown(oneui::KeyEvent{oneui::Key::Right, true});

    expectEqual("TextField Shift+Right creates selection", field.hasSelection() ? 1 : 0, 1);
    expectEqual("TextField selection start", static_cast<int>(field.selectionStart()), 1);
    expectEqual("TextField selection end", static_cast<int>(field.selectionEnd()), 3);
    expectWideEqual("TextField selectedText", field.selectedText(), L"bc");

    field.onTextInput(L'X');

    expectWideEqual("TextField typing replaces selection", field.text(), L"aXde");
    expectEqual("TextField typing replacement caret", static_cast<int>(field.caretIndex()), 2);
    expectEqual("TextField typing replacement clears selection", field.hasSelection() ? 1 : 0, 0);
    expectEqual("TextField typing replacement emits once", changes, 1);

    field.setSelectionRange(1, 3);
    field.onKeyDown(oneui::KeyEvent{oneui::Key::Delete});

    expectWideEqual("TextField Delete removes selection", field.text(), L"ae");
    expectEqual("TextField Delete selection caret", static_cast<int>(field.caretIndex()), 1);
    expectEqual("TextField Delete selection emits once", changes, 2);

    field.selectAll();
    field.onKeyDown(oneui::KeyEvent{oneui::Key::Backspace});

    expectWideEqual("TextField Backspace removes selectAll", field.text(), L"");
    expectEqual("TextField Backspace selectAll caret", static_cast<int>(field.caretIndex()), 0);
    expectEqual("TextField Backspace selectAll clears selection", field.hasSelection() ? 1 : 0, 0);
    expectEqual("TextField Backspace selectAll emits once", changes, 3);
}

void testTextFieldMouseDragSelection() {
    oneui::TextField field(L"Name");
    field.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 36.0f});
    field.setText(L"abcdef");

    // Font fallback differs between CoreText, Fontconfig and DirectWrite.
    // Drag between actual caret positions, not pixels tuned to one OS font.
    field.setCaretIndex(1);
    const oneui::Point start{field.textInputCaretRect().x, 18.0f};
    field.setCaretIndex(4);
    const oneui::Point end{field.textInputCaretRect().x, 18.0f};
    field.setCaretIndex(0);

    expectEqual("TextField mouse down starts caret placement", field.onMouseDown(oneui::MouseEvent{start}) ? 1 : 0, 1);
    expectEqual("TextField mouse down places caret", static_cast<int>(field.caretIndex()), 1);
    expectEqual("TextField mouse down clears selection", field.hasSelection() ? 1 : 0, 0);

    expectEqual("TextField mouse drag selection handled", field.onMouseMove(oneui::MouseEvent{end}) ? 1 : 0, 1);
    expectEqual("TextField mouse drag creates selection", field.hasSelection() ? 1 : 0, 1);
    expectEqual("TextField mouse drag selection start", static_cast<int>(field.selectionStart()), 1);
    expectEqual("TextField mouse drag selection end", static_cast<int>(field.selectionEnd()), 4);
    expectWideEqual("TextField mouse drag selected text", field.selectedText(), L"bcd");

    expectEqual("TextField mouse up ends selection capture", field.onMouseUp(oneui::MouseEvent{end}) ? 1 : 0, 1);
    field.onMouseMove(oneui::MouseEvent{oneui::Point{54.0f, 18.0f}});
    expectEqual("TextField mouse move after release preserves selection start", static_cast<int>(field.selectionStart()), 1);
    expectEqual("TextField mouse move after release preserves selection end", static_cast<int>(field.selectionEnd()), 4);
}

void testClipboardFailuresRemainInspectableAndPreserveInput() {
    struct FailingClipboard final : oneui::Clipboard {
        void setText(std::wstring) override { throw std::runtime_error("clipboard is busy"); }
        std::wstring text() const override { throw std::bad_alloc(); }
    } clipboard;
    oneui::TextField field(L"Input");
    field.setText(L"retain all text");
    field.setSelectionRange(0, 6);
    oneui::clearError();
    expectEqual("failed cut reports failure", field.cutSelectionToClipboard(clipboard), 0);
    expectWideEqual("failed cut keeps input", field.text(), L"retain all text");
    expectWideEqual("failed cut keeps selection", field.selectedText(), L"retain");
    expectEqual("copy failure classified", static_cast<int>(oneui::lastErrorCode()), static_cast<int>(oneui::ErrorCode::OperationFailed));
    expectEqual("copy failure has operation", std::string(oneui::lastError()).find("copySelectionToClipboard") != std::string::npos, 1);
    oneui::clearError();
    expectEqual("failed paste reports failure", field.pasteFromClipboard(clipboard), 0);
    expectWideEqual("failed paste keeps input", field.text(), L"retain all text");
    expectWideEqual("failed paste keeps selection", field.selectedText(), L"retain");
    expectEqual("allocation failure classified", static_cast<int>(oneui::lastErrorCode()), static_cast<int>(oneui::ErrorCode::OutOfMemory));
    oneui::LogView log;
    log.appendLine(L"diagnostic line", oneui::Color{26,29,34,255});
    log.onKeyDown(oneui::test::editKey(oneui::Key::A));
    oneui::clearError();
    expectEqual("log copy reports failure", log.copySelectionToClipboard(clipboard), 0);
    expectEqual("log copy failure classified", static_cast<int>(oneui::lastErrorCode()), static_cast<int>(oneui::ErrorCode::OperationFailed));
    expectEqual("log selection preserved", log.hasSelection(), 1);
    oneui::clearError();
    expectEqual("clipboard error explicitly cleared", static_cast<int>(oneui::lastErrorCode()), static_cast<int>(oneui::ErrorCode::None));
}

void testTextFieldClipboardOperations() {
    oneui::TextField field(L"Name");
    field.setText(L"abcdef");
    field.setSelectionRange(1, 4);

    oneui::MemoryClipboard clipboard;
    int changes = 0;
    field.setOnChanged([&](const std::wstring&) {
        ++changes;
    });

    expectEqual("TextField copy selection handled", field.copySelectionToClipboard(clipboard) ? 1 : 0, 1);
    expectWideEqual("TextField copy writes selected text", clipboard.text(), L"bcd");
    expectWideEqual("TextField copy preserves text", field.text(), L"abcdef");
    expectEqual("TextField copy does not emit change", changes, 0);

    expectEqual("TextField cut selection handled", field.cutSelectionToClipboard(clipboard) ? 1 : 0, 1);
    expectWideEqual("TextField cut writes selected text", clipboard.text(), L"bcd");
    expectWideEqual("TextField cut removes selected text", field.text(), L"aef");
    expectEqual("TextField cut caret at removal start", static_cast<int>(field.caretIndex()), 1);
    expectEqual("TextField cut clears selection", field.hasSelection() ? 1 : 0, 0);
    expectEqual("TextField cut emits once", changes, 1);

    oneui::MemoryClipboard pasteClipboard;
    pasteClipboard.setText(L"XYZ");
    field.setCaretIndex(2);

    expectEqual("TextField paste handled", field.pasteFromClipboard(pasteClipboard) ? 1 : 0, 1);
    expectWideEqual("TextField paste inserts at caret", field.text(), L"aeXYZf");
    expectEqual("TextField paste advances caret", static_cast<int>(field.caretIndex()), 5);
    expectEqual("TextField paste emits once", changes, 2);

    field.setSelectionRange(2, 5);
    pasteClipboard.setText(L"Q");

    expectEqual("TextField paste replaces selection", field.pasteFromClipboard(pasteClipboard) ? 1 : 0, 1);
    expectWideEqual("TextField paste replacement text", field.text(), L"aeQf");
    expectEqual("TextField paste replacement caret", static_cast<int>(field.caretIndex()), 3);
    expectEqual("TextField paste replacement emits once", changes, 3);
}

void testTextFieldLongTextInputAndPastePreserveCompleteValue() {
    const std::wstring payload =
        L"rename 5a9c8e06-0977-4426-8e3f-b8518f6c6500 QA Snippet Group Renamed 中文值";
    oneui::TextField typedField(L"Command");
    int typedChanges = 0;
    typedField.setOnChanged([&](const std::wstring&) {
        ++typedChanges;
    });

    expectEqual(
        "TextField long committed text handled",
        typedField.onTextInputText(payload) ? 1 : 0,
        1);
    expectWideEqual("TextField long committed text preserved", typedField.text(), payload);
    expectEqual(
        "TextField long committed text emits every input unit",
        typedChanges,
        static_cast<int>(payload.size()));
    expectEqual(
        "TextField long committed text caret reaches end",
        static_cast<int>(typedField.caretIndex()),
        static_cast<int>(payload.size()));

    oneui::TextField pastedField(L"Command");
    pastedField.setText(L"replace me");
    pastedField.selectAll();
    oneui::MemoryClipboard clipboard;
    clipboard.setText(payload);
    int pasteChanges = 0;
    pastedField.setOnChanged([&](const std::wstring&) {
        ++pasteChanges;
    });

    expectEqual(
        "TextField long clipboard paste handled",
        pastedField.pasteFromClipboard(clipboard) ? 1 : 0,
        1);
    expectWideEqual("TextField long clipboard paste preserved", pastedField.text(), payload);
    expectEqual("TextField long clipboard paste emits once", pasteChanges, 1);
}

void testTextFieldClipboardKeyboardShortcuts() {
    oneui::TextField field(L"Name");
    field.setText(L"abcdef");
    auto clipboard = std::make_shared<oneui::MemoryClipboard>();
    field.setClipboard(clipboard);

    int changes = 0;
    field.setOnChanged([&](const std::wstring&) {
        ++changes;
    });

    field.setSelectionRange(1, 4);
    expectEqual("TextField Primary+C handled", field.onKeyDown(oneui::test::editKey(oneui::Key::C)) ? 1 : 0, 1);
    expectWideEqual("TextField Ctrl+C copies selection", clipboard->text(), L"bcd");
    expectWideEqual("TextField Ctrl+C preserves text", field.text(), L"abcdef");
    expectEqual("TextField Ctrl+C no change", changes, 0);

    expectEqual("TextField Primary+X handled", field.onKeyDown(oneui::test::editKey(oneui::Key::X)) ? 1 : 0, 1);
    expectWideEqual("TextField Ctrl+X cuts selection", clipboard->text(), L"bcd");
    expectWideEqual("TextField Ctrl+X updates text", field.text(), L"aef");
    expectEqual("TextField Ctrl+X emits once", changes, 1);

    field.setCaretIndex(2);
    clipboard->setText(L"Q");
    expectEqual("TextField Primary+V handled", field.onKeyDown(oneui::test::editKey(oneui::Key::V)) ? 1 : 0, 1);
    expectWideEqual("TextField Ctrl+V pastes text", field.text(), L"aeQf");
    expectEqual("TextField Ctrl+V emits once", changes, 2);

    expectEqual("TextField Primary+A handled", field.onKeyDown(oneui::test::editKey(oneui::Key::A)) ? 1 : 0, 1);
    expectEqual("TextField Ctrl+A selects all", field.hasSelection() ? 1 : 0, 1);
    expectWideEqual("TextField Ctrl+A selected text", field.selectedText(), L"aeQf");
}

void testTextFieldUndoRedoEditingPaths() {
    oneui::TextField field(L"Name");
    field.setText(L"abcde");

    oneui::MemoryClipboard clipboard;
    int changes = 0;
    field.setOnChanged([&](const std::wstring&) {
        ++changes;
    });

    field.setCaretIndex(2);
    field.onKeyDown(oneui::KeyEvent{oneui::Key::Backspace});
    expectWideEqual("TextField undo setup Backspace text", field.text(), L"acde");
    expectEqual("TextField undo setup Backspace caret", static_cast<int>(field.caretIndex()), 1);
    expectEqual("TextField undo setup Backspace emits once", changes, 1);

    field.onKeyDown(oneui::KeyEvent{oneui::Key::Delete});
    expectWideEqual("TextField undo setup Delete text", field.text(), L"ade");
    expectEqual("TextField undo setup Delete caret", static_cast<int>(field.caretIndex()), 1);
    expectEqual("TextField undo setup Delete emits once", changes, 2);

    clipboard.setText(L"XYZ");
    field.setSelectionRange(1, 2);
    field.pasteFromClipboard(clipboard);
    expectWideEqual("TextField undo setup paste text", field.text(), L"aXYZe");
    expectEqual("TextField undo setup paste caret", static_cast<int>(field.caretIndex()), 4);
    expectEqual("TextField undo setup paste emits once", changes, 3);

    field.setSelectionRange(1, 4);
    field.cutSelectionToClipboard(clipboard);
    expectWideEqual("TextField undo setup cut text", field.text(), L"ae");
    expectEqual("TextField undo setup cut caret", static_cast<int>(field.caretIndex()), 1);
    expectEqual("TextField undo setup cut emits once", changes, 4);

    expectEqual("TextField undo cut handled", field.undo() ? 1 : 0, 1);
    expectWideEqual("TextField undo restores cut text", field.text(), L"aXYZe");
    expectEqual("TextField undo restores cut selection", field.hasSelection() ? 1 : 0, 1);
    expectEqual("TextField undo restores cut selection start", static_cast<int>(field.selectionStart()), 1);
    expectEqual("TextField undo restores cut selection end", static_cast<int>(field.selectionEnd()), 4);
    expectEqual("TextField undo cut emits once", changes, 5);

    expectEqual("TextField undo paste handled", field.undo() ? 1 : 0, 1);
    expectWideEqual("TextField undo restores paste text", field.text(), L"ade");
    expectEqual("TextField undo restores paste selection", field.hasSelection() ? 1 : 0, 1);
    expectEqual("TextField undo restores paste selection start", static_cast<int>(field.selectionStart()), 1);
    expectEqual("TextField undo restores paste selection end", static_cast<int>(field.selectionEnd()), 2);
    expectEqual("TextField undo paste emits once", changes, 6);

    expectEqual("TextField undo Delete handled", field.undo() ? 1 : 0, 1);
    expectWideEqual("TextField undo restores Delete text", field.text(), L"acde");
    expectEqual("TextField undo restores Delete caret", static_cast<int>(field.caretIndex()), 1);
    expectEqual("TextField undo Delete emits once", changes, 7);

    expectEqual("TextField undo Backspace handled", field.undo() ? 1 : 0, 1);
    expectWideEqual("TextField undo restores Backspace text", field.text(), L"abcde");
    expectEqual("TextField undo restores Backspace caret", static_cast<int>(field.caretIndex()), 2);
    expectEqual("TextField undo Backspace emits once", changes, 8);

    expectEqual("TextField undo empty history is noop", field.undo() ? 1 : 0, 0);
    expectEqual("TextField undo empty history emits no change", changes, 8);

    expectEqual("TextField redo Backspace handled", field.redo() ? 1 : 0, 1);
    expectWideEqual("TextField redo reapplies Backspace text", field.text(), L"acde");
    expectEqual("TextField redo Backspace caret", static_cast<int>(field.caretIndex()), 1);
    expectEqual("TextField redo Backspace emits once", changes, 9);

    expectEqual("TextField redo Delete handled", field.redo() ? 1 : 0, 1);
    expectWideEqual("TextField redo reapplies Delete text", field.text(), L"ade");
    expectEqual("TextField redo Delete caret", static_cast<int>(field.caretIndex()), 1);
    expectEqual("TextField redo Delete emits once", changes, 10);

    expectEqual("TextField redo paste handled", field.redo() ? 1 : 0, 1);
    expectWideEqual("TextField redo reapplies paste text", field.text(), L"aXYZe");
    expectEqual("TextField redo paste caret", static_cast<int>(field.caretIndex()), 4);
    expectEqual("TextField redo paste emits once", changes, 11);

    expectEqual("TextField redo cut handled", field.redo() ? 1 : 0, 1);
    expectWideEqual("TextField redo reapplies cut text", field.text(), L"ae");
    expectEqual("TextField redo cut caret", static_cast<int>(field.caretIndex()), 1);
    expectEqual("TextField redo cut emits once", changes, 12);
}

void testTextFieldUndoRedoTextInputAndBinding() {
    oneui::State<std::wstring> state(L"hi");
    oneui::TextField field(L"Name");
    field.bindText(state);

    int changes = 0;
    field.setOnChanged([&](const std::wstring&) {
        ++changes;
    });

    field.setCaretIndex(2);
    field.onTextInput(L'!');
    expectWideEqual("TextField undo text input updates field", field.text(), L"hi!");
    expectWideEqual("TextField undo text input updates binding", state.get(), L"hi!");
    expectEqual("TextField undo text input emits once", changes, 1);

    expectEqual("TextField undo text input handled", field.undo() ? 1 : 0, 1);
    expectWideEqual("TextField undo text input restores field", field.text(), L"hi");
    expectWideEqual("TextField undo text input restores binding", state.get(), L"hi");
    expectEqual("TextField undo text input restores caret", static_cast<int>(field.caretIndex()), 2);
    expectEqual("TextField undo text input emits once", changes, 2);

    expectEqual("TextField redo text input handled", field.redo() ? 1 : 0, 1);
    expectWideEqual("TextField redo text input restores field", field.text(), L"hi!");
    expectWideEqual("TextField redo text input restores binding", state.get(), L"hi!");
    expectEqual("TextField redo text input restores caret", static_cast<int>(field.caretIndex()), 3);
    expectEqual("TextField redo text input emits once", changes, 3);

    state.set(L"external");
    expectWideEqual("TextField external binding update applies", field.text(), L"external");
    expectEqual("TextField external binding update clears undo", field.undo() ? 1 : 0, 0);
    expectEqual("TextField external binding update does not call onChanged", changes, 3);
}

void testTextAreaSupportsMultilineEditingAndLineNavigation() {
    oneui::TextArea area(L"Write notes");
    expectEqual("TextArea enables multiline mode", area.multiline() ? 1 : 0, 1);
    expectNear("TextArea default preferred height", area.preferredSize().height, 160.0f);

    area.setText(L"alpha\nbeta\ngamma");
    area.setFrame(oneui::Rect{0.0f, 0.0f, 320.0f, 160.0f});
    RecordingCanvas canvas;
    area.paint(canvas);
    expectEqual("TextArea paints one shared text block", static_cast<int>(canvas.textBlocks.size()), 1);
    expectWideEqual("TextArea keeps logical text in shared layout", canvas.textBlocks.at(0).text, area.text());
    oneui::text::LayoutOptions options;
    options.size = oneui::theme().fontMd; options.lineHeight = area.lineHeight();
    const auto layout = oneui::text::Layout::make(area.text(), options);
    expectEqual("TextArea layout has three lines", static_cast<int>(layout->lines().size()), 3);
    expectNear("TextArea line spacing", layout->lines().at(1).top - layout->lines().at(0).top, area.lineHeight());
    int changes = 0;
    area.setOnChanged([&](const std::wstring&) {
        ++changes;
    });
    area.setCaretIndex(8);

    expectEqual("TextArea Up moves to matching column", area.onKeyDown(oneui::KeyEvent{oneui::Key::Up}) ? 1 : 0, 1);
    const auto target = layout->moveVertical({8}, -1, layout->caret({8}).x);
    expectEqual("TextArea Up preserves target x", static_cast<int>(area.caretIndex()), static_cast<int>(target.offset));
    expectEqual("TextArea Down moves to matching column", area.onKeyDown(oneui::KeyEvent{oneui::Key::Down}) ? 1 : 0, 1);
    expectEqual("TextArea Down caret", static_cast<int>(area.caretIndex()), 8);
    expectEqual("TextArea End moves to current line end", area.onKeyDown(oneui::KeyEvent{oneui::Key::End}) ? 1 : 0, 1);
    expectEqual("TextArea End caret", static_cast<int>(area.caretIndex()), 10);
    expectEqual("TextArea Home moves to current line start", area.onKeyDown(oneui::KeyEvent{oneui::Key::Home}) ? 1 : 0, 1);
    expectEqual("TextArea Home caret", static_cast<int>(area.caretIndex()), 6);

    expectEqual("TextArea Enter inserts newline", area.onKeyDown(oneui::KeyEvent{oneui::Key::Enter}) ? 1 : 0, 1);
    expectWideEqual("TextArea Enter result", area.text(), L"alpha\n\nbeta\ngamma");
    expectEqual("TextArea Enter emits once", changes, 1);
    expectEqual("TextArea text input handled", area.onTextInput(L'X') ? 1 : 0, 1);
    expectWideEqual("TextArea inserts after newline", area.text(), L"alpha\n\nXbeta\ngamma");
    expectEqual("TextArea text input emits", changes, 2);
}

void testTextAreaControlEnterSubmitsWithoutEditing() {
    oneui::TextArea area(L"Ask a question");
    area.setFrame(oneui::Rect{0.0f, 0.0f, 320.0f, 120.0f});
    area.onFocusChanged(true);
    area.setText(L"explain this output");
    int submissions = 0;
    std::wstring submitted;
    area.setOnSubmitted([&](const std::wstring& value) {
        ++submissions;
        submitted = value;
    });

    oneui::KeyEvent submit{oneui::Key::Enter};
    submit.control = true;
    expectEqual(
        "TextArea Control+Enter is handled by submit callback",
        area.onKeyDown(submit) ? 1 : 0,
        1);
    expectEqual("TextArea Control+Enter submits once", submissions, 1);
    expectWideEqual(
        "TextArea Control+Enter submits current value",
        submitted,
        L"explain this output");
    expectWideEqual(
        "TextArea Control+Enter does not mutate text",
        area.text(),
        L"explain this output");

    oneui::KeyEvent plain{oneui::Key::Enter};
    expectEqual(
        "TextArea plain Enter keeps multiline editing",
        area.onKeyDown(plain) ? 1 : 0,
        1);
    expectEqual("TextArea plain Enter does not submit", submissions, 1);
    expectWideEqual(
        "TextArea plain Enter inserts a newline",
        area.text(),
        L"explain this output\n");
}

void testTextAreaOptionalEnterSubmitPreservesShiftEnterEditing() {
    oneui::TextArea area(L"Ask a question");
    area.setFrame(oneui::Rect{0.0f, 0.0f, 320.0f, 120.0f});
    area.onFocusChanged(true);
    area.setText(L"first line");
    area.setSubmitOnEnter(true);
    int submissions = 0;
    std::wstring submitted;
    area.setOnSubmitted([&](const std::wstring& value) {
        ++submissions;
        submitted = value;
    });

    oneui::KeyEvent plain{oneui::Key::Enter};
    expectEqual("TextArea optional Enter submit is handled", area.onKeyDown(plain) ? 1 : 0, 1);
    expectEqual("TextArea optional Enter submits once", submissions, 1);
    expectWideEqual("TextArea optional Enter submits current value", submitted, L"first line");
    expectWideEqual("TextArea optional Enter does not edit", area.text(), L"first line");

    oneui::KeyEvent shifted{oneui::Key::Enter};
    shifted.shift = true;
    expectEqual("TextArea Shift+Enter keeps editing", area.onKeyDown(shifted) ? 1 : 0, 1);
    expectEqual("TextArea Shift+Enter does not submit", submissions, 1);
    expectWideEqual("TextArea Shift+Enter inserts newline", area.text(), L"first line\n");
}

void testTextAreaReadOnlyDocumentScrollsWithWheelAndKeyboard() {
    oneui::TextArea area;
    area.setFrame(oneui::Rect{0.0f, 0.0f, 320.0f, 96.0f});
    area.setReadOnly(true);
    area.setText(L"Line 1\nLine 2\nLine 3\nLine 4\nLine 5\nLine 6\nLine 7\nLine 8\nLine 9\nLine 10");

    expectTrue("text area long document has vertical overflow", area.maxVerticalScrollOffset() > 0.0f);
    expectTrue(
        "text area wheel scroll is accepted",
        area.onMouseWheel(oneui::MouseWheelEvent{{20.0f, 20.0f}, -1.0f}));
    expectTrue("text area wheel advances offset", area.verticalScrollOffset() > 0.0f);

    area.onKeyDown(oneui::KeyEvent{oneui::Key::End});
    expectNear(
        "text area End reaches document bottom",
        area.verticalScrollOffset(),
        area.maxVerticalScrollOffset());
    area.onKeyDown(oneui::KeyEvent{oneui::Key::Home});
    expectNear("text area Home returns to top", area.verticalScrollOffset(), 0.0f);

    expectTrue(
        "text area scrollbar thumb accepts mouse down",
        area.onMouseDown(oneui::MouseEvent{oneui::Point{304.0f, 18.0f}}));
    expectTrue(
        "text area scrollbar thumb drag is handled",
        area.onMouseMove(oneui::MouseEvent{oneui::Point{304.0f, 78.0f}}));
    expectTrue("text area scrollbar drag advances offset", area.verticalScrollOffset() > 0.0f);
    expectTrue(
        "text area scrollbar thumb accepts mouse up",
        area.onMouseUp(oneui::MouseEvent{oneui::Point{304.0f, 78.0f}}));
}

void testImageViewOwnsValidatedRgbaPixels() {
    oneui::ImageView image;
    const std::vector<std::uint8_t> rgba{
        255, 0, 0, 255, 0, 255, 0, 255,
        0, 0, 255, 255, 255, 255, 255, 255};
    expectTrue("image view rejects short RGBA buffer", !image.setRgbaPixels(rgba.data(), 4, 2, 2, 8));
    expectTrue("image view copies valid RGBA buffer", image.setRgbaPixels(rgba.data(), rgba.size(), 2, 2, 8));
    expectTrue("image view reports owned image", image.hasImage() && image.imageWidth() == 2 && image.imageHeight() == 2);
    image.clearImage();
    expectTrue("image view clears owned pixels", !image.hasImage());
}

void testImageViewSupportsActualSizeAndContentAlignment() {
    oneui::ImageView image;
    image.setContentMode(oneui::ImageContentMode::ActualSize);
    image.setContentAlignment(
        oneui::ImageContentAlignment::End,
        oneui::ImageContentAlignment::Start);

    expectTrue("image view keeps actual-size mode", image.contentMode() == oneui::ImageContentMode::ActualSize);
    expectTrue(
        "image view keeps horizontal content alignment",
        image.horizontalContentAlignment() == oneui::ImageContentAlignment::End);
    expectTrue(
        "image view keeps vertical content alignment",
        image.verticalContentAlignment() == oneui::ImageContentAlignment::Start);
}

void testTextAreaLongDocumentMeasurementIsLinearAndCached() {
    oneui::TextArea area(L"Long note");
    std::wstring document;
    for (int line = 0; line < 128; ++line) {
        document.append(96, L'a');
        document += L" 中文🙂e\u0301\n";
    }
    area.setText(document);
    area.setFrame(oneui::Rect{0.0f, 0.0f, 720.0f, 420.0f});

    RecordingCanvas canvas;
    area.paint(canvas);
    expectEqual(
        "TextArea long document measurement stays linear",
        canvas.measuredCodeUnits <= document.size() + 256 ? 1 : 0,
        1);

    const std::size_t measuredAfterFirstPaint = canvas.measuredCodeUnits;
    area.paint(canvas);
    expectEqual(
        "TextArea long document reuses exact prefix metrics",
        canvas.measuredCodeUnits == measuredAfterFirstPaint ? 1 : 0,
        1);
}

void testTextFieldDisabledDoesNotEditOrCut() {
    oneui::TextField field(L"Name");
    field.setText(L"abcdef");
    field.setSelectionRange(1, 4);
    field.setDisabled(true);

    oneui::MemoryClipboard clipboard;
    clipboard.setText(L"keep");
    int changes = 0;
    field.setOnChanged([&](const std::wstring&) {
        ++changes;
    });

    expectEqual("TextField disabled text input ignored", field.onTextInput(L'Z') ? 1 : 0, 0);
    expectEqual("TextField disabled backspace ignored", field.onKeyDown(oneui::KeyEvent{oneui::Key::Backspace}) ? 1 : 0, 0);
    expectEqual("TextField disabled paste ignored", field.pasteFromClipboard(clipboard) ? 1 : 0, 0);
    expectEqual("TextField disabled cut ignored", field.cutSelectionToClipboard(clipboard) ? 1 : 0, 0);
    expectWideEqual("TextField disabled keeps text", field.text(), L"abcdef");
    expectWideEqual("TextField disabled cut keeps clipboard", clipboard.text(), L"keep");
    expectEqual("TextField disabled emits no changes", changes, 0);
}

void testTextFieldReadOnlyAllowsSelectionCopyAndNavigationButNotMutation() {
    oneui::TextField field(L"Name");
    field.setText(L"abcdef");
    field.setSelectionRange(1, 4);
    field.setReadOnly(true);

    oneui::MemoryClipboard clipboard;
    clipboard.setText(L"keep");
    field.setClipboard(std::make_shared<oneui::MemoryClipboard>());

    int changes = 0;
    field.setOnChanged([&](const std::wstring&) {
        ++changes;
    });

    const auto info = field.accessibilityInfo();
    expectEqual("TextField readOnly property", field.readOnly() ? 1 : 0, 1);
    expectEqual("TextField readOnly accessibility state", info.state.readOnly ? 1 : 0, 1);
    expectEqual("TextField readOnly still focusable", field.isFocusable() ? 1 : 0, 1);

    expectEqual("TextField readOnly copy selection handled", field.copySelectionToClipboard(clipboard) ? 1 : 0, 1);
    expectWideEqual("TextField readOnly copy writes selected text", clipboard.text(), L"bcd");

    clipboard.setText(L"keep");
    expectEqual("TextField readOnly cut ignored", field.cutSelectionToClipboard(clipboard) ? 1 : 0, 0);
    expectWideEqual("TextField readOnly cut keeps text", field.text(), L"abcdef");
    expectWideEqual("TextField readOnly cut keeps clipboard", clipboard.text(), L"keep");

    clipboard.setText(L"XYZ");
    expectEqual("TextField readOnly paste ignored", field.pasteFromClipboard(clipboard) ? 1 : 0, 0);
    expectWideEqual("TextField readOnly paste keeps text", field.text(), L"abcdef");

    expectEqual("TextField readOnly text input ignored", field.onTextInput(L'Z') ? 1 : 0, 0);
    expectEqual("TextField readOnly Delete ignored", field.onKeyDown(oneui::KeyEvent{oneui::Key::Delete}) ? 1 : 0, 0);
    expectEqual("TextField readOnly Backspace ignored", field.onKeyDown(oneui::KeyEvent{oneui::Key::Backspace}) ? 1 : 0, 0);
    expectWideEqual("TextField readOnly mutation keys keep text", field.text(), L"abcdef");

    field.clearSelection();
    field.setCaretIndex(2);
    expectEqual("TextField readOnly Right navigates", field.onKeyDown(oneui::KeyEvent{oneui::Key::Right}) ? 1 : 0, 1);
    expectEqual("TextField readOnly Right updates caret", static_cast<int>(field.caretIndex()), 3);
    expectEqual("TextField readOnly Shift+Right navigates selection", field.onKeyDown(oneui::KeyEvent{oneui::Key::Right, true}) ? 1 : 0, 1);
    expectEqual("TextField readOnly can select", field.hasSelection() ? 1 : 0, 1);

    field.selectAll();
    expectEqual("TextField readOnly Primary+A handled", field.onKeyDown(oneui::test::editKey(oneui::Key::A)) ? 1 : 0, 1);
    expectEqual("TextField readOnly Primary+X consumed by disabled command", field.onKeyDown(oneui::test::editKey(oneui::Key::X)) ? 1 : 0, 1);
    expectWideEqual("TextField readOnly Ctrl+X keeps text", field.text(), L"abcdef");
    expectEqual("TextField readOnly emits no changes", changes, 0);
}

void testTextFieldPasswordModeMasksDisplayOnly() {
    oneui::TextField field(L"Password");
    field.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 36.0f});
    field.setText(L"secret");
    field.setPasswordMode(true);

    expectEqual("TextField password mode enabled", field.passwordMode() ? 1 : 0, 1);
    expectWideEqual("TextField password mode keeps real text", field.text(), L"secret");

    RecordingCanvas canvas;
    field.paint(canvas);

    expectEqual("TextField password paint emits text", canvas.texts.empty() ? 0 : 1, 1);
    if (!canvas.texts.empty()) {
        expectWideEqual("TextField password paint masks value", canvas.texts.back().text, L"******");
    }

    field.setPasswordMask(L'#');
    RecordingCanvas customMaskCanvas;
    field.paint(customMaskCanvas);
    expectEqual("TextField password custom mask stored", field.passwordMask() == L'#' ? 1 : 0, 1);
    if (!customMaskCanvas.texts.empty()) {
        expectWideEqual("TextField password custom mask paints", customMaskCanvas.texts.back().text, L"######");
    }

    field.setSelectionRange(0, 6);
    oneui::MemoryClipboard clipboard;
    expectEqual("TextField password copy is disabled", field.copySelectionToClipboard(clipboard) ? 1 : 0, 0);
    expectWideEqual("TextField password copy does not reveal value", clipboard.text(), L"");

    const auto info = field.accessibilityInfo();
    expectWideEqual("TextField password accessibility value is masked", info.value, L"######");
}

void testTextFieldHorizontalScrollClipsAndFollowsCaret() {
    oneui::TextField field(L"Name");
    field.setFrame(oneui::Rect{0.0f, 0.0f, 80.0f, 36.0f});
    field.setText(L"abcdefghijkl");
    field.onFocusChanged(true);

    RecordingCanvas scrolledCanvas;
    field.paint(scrolledCanvas);

    expectEqual("TextField horizontal scroll clips once", static_cast<int>(scrolledCanvas.clips.size()), 1);
    if (!scrolledCanvas.clips.empty()) {
        expectRect("TextField horizontal scroll clips content rect", scrolledCanvas.clips.back(), oneui::Rect{12.0f, 0.0f, 56.0f, 36.0f});
    }
    expectEqual("TextField horizontal scroll balances save", scrolledCanvas.saves, 1);
    expectEqual("TextField horizontal scroll balances restore", scrolledCanvas.restores, 1);
    expectEqual("TextField horizontal scroll paints text", scrolledCanvas.texts.empty() ? 0 : 1, 1);
    if (!scrolledCanvas.texts.empty()) {
        expectWideEqual("TextField horizontal scroll keeps real drawn text", scrolledCanvas.texts.back().text, L"abcdefghijkl");
        oneui::text::LayoutOptions options;
        options.size = field.fontSize();
        options.family = field.textFontFamily();
        options.scale = field.textDpiScale();
        options.text = field.textOptions();
        const auto layout = oneui::text::Layout::make(field.text(), options);
        expectNear("TextField horizontal scroll follows shaped caret", scrolledCanvas.texts.back().rect.x + layout->caret({field.text().size()}).x, 65.0f);
    }
    expectEqual("TextField horizontal scroll paints caret", countFillRectsWithColor(scrolledCanvas, oneui::theme().primary), 1);
    if (!scrolledCanvas.fillRects.empty()) {
        expectNear("TextField horizontal scroll keeps caret inside content", scrolledCanvas.fillRects.back().rect.x, 66.5f);
    }

    field.onMouseDown(oneui::MouseEvent{oneui::Point{19.0f, 18.0f}});
    oneui::text::LayoutOptions options;
    options.size = field.fontSize();
    options.family = field.textFontFamily();
    options.scale = field.textDpiScale();
    options.text = field.textOptions();
    const auto layout = oneui::text::Layout::make(field.text(), options);
    const auto expected = layout->hitTest({19.0f - scrolledCanvas.texts.back().rect.x, layout->height() / 2});
    expectEqual("TextField horizontal scroll click maps through shaped offset", static_cast<int>(field.caretIndex()), static_cast<int>(expected.offset));

    field.setCaretIndex(0);
    RecordingCanvas resetCanvas;
    field.paint(resetCanvas);
    if (!resetCanvas.texts.empty()) {
        expectNear("TextField horizontal scroll resets when caret returns", resetCanvas.texts.back().rect.x, 12.0f);
    }
}

void testTextFieldCaretBlinkPaintsAndHidesOnSchedule() {
    const oneui::internal::ScopedUiClock clock([] { return 1000.0; });
    oneui::TextField field(L"Name");
    field.setFrame(oneui::Rect{0.0f, 0.0f, 160.0f, 36.0f});
    field.setText(L"abc");
    field.onFocusChanged(true);

    RecordingCanvas visibleCanvas;
    field.paint(visibleCanvas);
    expectEqual("TextField focused caret paints initially", countCaretRects(visibleCanvas), 1);

    expectEqual("TextField keeps scheduling blink without a deferred wake", field.tickAnimations(1100.0), 1);
    {
        oneui::internal::AnimationWakeScope wake;
        expectEqual("TextField can sleep between caret changes", field.tickAnimations(1100.0), 0);
        expectEqual("TextField wakes to hide the caret", static_cast<int>(wake.dueMs()), 1530);
    }
    {
        oneui::internal::AnimationWakeScope wake;
        field.tickAnimations(1530.0);
        expectEqual("TextField wakes to show the caret", static_cast<int>(wake.dueMs()), 2060);
    }
    RecordingCanvas hiddenCanvas;
    field.paint(hiddenCanvas);
    expectEqual("TextField focused caret hides after blink interval", countCaretRects(hiddenCanvas), 0);

    field.tickAnimations(2060.0);
    RecordingCanvas visibleAgainCanvas;
    field.paint(visibleAgainCanvas);
    expectEqual("TextField focused caret returns after blink period", countCaretRects(visibleAgainCanvas), 1);
}

void testTextFieldFocusedEmptyHidesPlaceholderAndOffsetsCaret() {
    oneui::TextField field(L"Enter code");
    field.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 42.0f});

    RecordingCanvas unfocusedCanvas;
    field.paint(unfocusedCanvas);
    expectEqual("TextField unfocused empty paints placeholder", countTextsWithText(unfocusedCanvas, L"Enter code"), 1);

    field.onFocusChanged(true);

    RecordingCanvas focusedCanvas;
    field.paint(focusedCanvas);
    expectEqual("TextField focused empty hides placeholder", countTextsWithText(focusedCanvas, L"Enter code"), 0);
    field.setPlaceholderVisibleWhenFocused(true);
    RecordingCanvas optInCanvas;
    field.paint(optInCanvas);
    expectEqual("TextField can retain focused placeholder", countTextsWithText(optInCanvas, L"Enter code"), 1);
    expectEqual("TextField focused empty paints caret", countCaretRects(focusedCanvas), 1);
    if (!focusedCanvas.fillRects.empty()) {
        const auto caret = focusedCanvas.fillRects.back().rect;
        expectNear("TextField focused empty caret offset from content edge", caret.x, 13.5f);
        expectNear("TextField focused empty caret product height", caret.height, 14.0f);
    }
}

void testTextFieldStartsCaretBlinkWhenSchedulerArrivesAfterFocus() {
    oneui::TextField field(L"Name");
    field.setFrame(oneui::Rect{0.0f, 0.0f, 160.0f, 36.0f});
    field.setText(L"abc");
    field.onFocusChanged(true);

    int schedules = 0;
    field.setAnimationScheduler([&] {
        ++schedules;
    });

    expectEqual("TextField schedules caret blink after scheduler install", schedules, 1);
}

void testTextFieldPasswordHorizontalScrollMasksAndClips() {
    oneui::TextField field(L"Password");
    field.setFrame(oneui::Rect{0.0f, 0.0f, 80.0f, 36.0f});
    field.setText(L"supersecret");
    field.setPasswordMode(true);
    field.onFocusChanged(true);

    RecordingCanvas canvas;
    field.paint(canvas);

    expectEqual("TextField password horizontal scroll clips once", static_cast<int>(canvas.clips.size()), 1);
    expectEqual("TextField password horizontal scroll paints text", canvas.texts.empty() ? 0 : 1, 1);
    if (!canvas.texts.empty()) {
        expectWideEqual("TextField password horizontal scroll masks full display", canvas.texts.back().text, L"***********");
        oneui::text::LayoutOptions options;
        options.size = field.fontSize();
        options.family = field.textFontFamily();
        options.scale = field.textDpiScale();
        options.text = field.textOptions();
        const auto layout = oneui::text::Layout::make(L"***********", options);
        expectNear("TextField password scroll follows shaped mask", canvas.texts.back().rect.x + layout->caret({11}).x, 65.0f);
    }
    expectEqual("TextField password horizontal scroll keeps real value", field.text() == L"supersecret" ? 1 : 0, 1);
}

void testTextFieldUsesMeasuredTextWidthsForCaretHitTesting() {
    oneui::TextField field(L"Name");
    field.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 36.0f});
    field.setText(L"WiWi");

    RecordingCanvas canvas;
    field.paint(canvas);

    field.onMouseDown(oneui::MouseEvent{oneui::Point{23.0f, 18.0f}});
    expectEqual("TextField proportional hit test lands after wide glyph", static_cast<int>(field.caretIndex()), 1);

    field.setSelectionRange(0, 1);
    RecordingCanvas selectionCanvas;
    field.paint(selectionCanvas);
    expectEqual("TextField proportional selection adds overlay fill", static_cast<int>(selectionCanvas.fillRects.size()) >= 2 ? 1 : 0, 1);
    if (selectionCanvas.fillRects.size() >= 2) {
        oneui::text::LayoutOptions options;
        options.size = field.fontSize();
        options.family = field.textFontFamily();
        options.scale = field.textDpiScale();
        options.text = field.textOptions();
        const auto layout = oneui::text::Layout::make(L"WiWi", options);
        expectNear("TextField selection width follows shaped glyph", selectionCanvas.fillRects[1].rect.width, layout->selection(0, 1).at(0).width);
    }
}

void testTextFieldStyleOverridePaintsCustomColors() {
    oneui::TextField field(L"Name");
    field.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 36.0f});
    field.setText(L"OneUI");
    field.setSelectionRange(0, 3);
    field.onFocusChanged(true);

    const oneui::Color background{20, 30, 40};
    const oneui::Color foreground{230, 240, 250};
    const oneui::Color border{70, 80, 90};
    const oneui::Color selection{100, 110, 120};
    const oneui::Color caret{130, 140, 150};
    oneui::TextFieldStyleOverride style;
    oneui::TextFieldStateStyleOverride normal;
    normal.background = background;
    normal.foreground = foreground;
    normal.border = border;
    normal.selectionBackground = selection;
    normal.caretColor = caret;
    normal.borderWidth = 3.0f;
    normal.radius = 9.0f;
    normal.padding = oneui::Insets{0.0f, 16.0f};
    normal.shadows = std::vector<oneui::ControlShadowStyle>{
        oneui::ControlShadowStyle{oneui::Color{0, 0, 0, 80}, oneui::Point{0.0f, 2.0f}, 8.0f, 0.0f, false},
        oneui::ControlShadowStyle{oneui::Color{255, 255, 255, 24}, oneui::Point{}, 1.0f, 0.0f, true}};
    style.normal = normal;
    field.setStyleOverride(style);

    RecordingCanvas canvas;
    field.paint(canvas);

    expectEqual("TextField style override background", countFillRectsWithColor(canvas, background), 1);
    expectEqual("TextField style override selection", countFillRectsWithColor(canvas, selection), 1);
    expectEqual("TextField style override border", countStrokeRectsWithColor(canvas, border), 1);
    expectEqual("TextField style override outer shadow", static_cast<int>(canvas.boxShadows.size()), 1);
    expectEqual("TextField style override inset shadow", static_cast<int>(canvas.insetShadows.size()), 1);
    expectEqual("TextField style override text", countTextsWithColor(canvas, foreground), 1);
    expectEqual("TextField style override caret", countFillRectsWithColor(canvas, caret), 1);
    if (!canvas.clips.empty()) {
        expectRect("TextField style override padding affects content clip", canvas.clips.back(), oneui::Rect{16.0f, 0.0f, 148.0f, 36.0f});
    }
}

void testTextFieldEmptyStyleOverrideKeepsDefaultPaint() {
    oneui::TextField field(L"Name");
    field.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 36.0f});
    field.setText(L"OneUI");
    field.setStyleOverride(oneui::TextFieldStyleOverride{});

    RecordingCanvas canvas;
    field.paint(canvas);

    expectEqual("TextField empty style override keeps default background", countFillRectsWithColor(canvas, oneui::theme().surface), 1);
    expectEqual("TextField empty style override keeps default text", countTextsWithColor(canvas, oneui::theme().text), 1);
    expectEqual("TextField empty style override keeps default border", countStrokeRectsWithColor(canvas, oneui::theme().border), 1);
}

void testTextFieldStyleOverrideCanHideFocusRingAndStylePlaceholder() {
    oneui::TextField field(L"Name");
    field.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 36.0f});
    const oneui::Color placeholder{42, 52, 62};
    oneui::TextFieldStyleOverride style;
    oneui::TextFieldStateStyleOverride normal;
    normal.placeholderForeground = placeholder;
    style.normal = normal;

    oneui::TextFieldStateStyleOverride focus;
    oneui::FocusRingStyleOverride ring;
    ring.visible = false;
    focus.focusRing = ring;
    style.focusVisible = focus;
    field.setStyleOverride(style);

    RecordingCanvas canvas;
    field.paint(canvas);

    expectEqual("TextField style override placeholder", countTextsWithColor(canvas, placeholder), 1);

    field.onFocusChanged(true);
    field.setFocusVisible(true);

    RecordingCanvas focusedCanvas;
    field.paint(focusedCanvas);
    expectEqual("TextField style override hides focused empty placeholder", countTextsWithColor(focusedCanvas, placeholder), 0);
    expectEqual("TextField style override hides focus ring", countPrimaryOrThickStrokeRects(focusedCanvas), 0);
}

void testTextFieldReadOnlyStyleOverridePaintsStateWithoutCaret() {
    oneui::TextField field(L"Name");
    field.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 36.0f});
    field.setText(L"OneUI");
    field.setReadOnly(true);
    field.onFocusChanged(true);

    const oneui::Color background{32, 36, 44};
    const oneui::Color foreground{210, 220, 230};
    const oneui::Color border{80, 90, 105};
    oneui::TextFieldStyleOverride style;
    oneui::TextFieldStateStyleOverride readOnly;
    readOnly.background = background;
    readOnly.foreground = foreground;
    readOnly.border = border;
    style.readOnly = readOnly;
    field.setStyleOverride(style);

    RecordingCanvas canvas;
    field.paint(canvas);

    expectEqual("TextField readOnly style background", countFillRectsWithColor(canvas, background), 1);
    expectEqual("TextField readOnly style foreground", countTextsWithColor(canvas, foreground), 1);
    expectEqual("TextField readOnly style border", countStrokeRectsWithColor(canvas, border), 1);
    expectEqual("TextField readOnly focused does not paint editable caret", canvas.lines.empty() ? 1 : 0, 1);
}

void testCardDrawsConfiguredShadow() {
    oneui::Card card;
    card.setFrame(oneui::Rect{10.0f, 20.0f, 120.0f, 64.0f});
    card.setRadius(10.0f);
    card.setShadow(oneui::BoxShadow{oneui::Color{1, 2, 3, 64}, oneui::Point{0.0f, 6.0f}, 18.0f, 2.0f});

    RecordingCanvas canvas;
    card.paint(canvas);

    expectEqual("Card paints one box shadow", static_cast<int>(canvas.boxShadows.size()), 1);
    if (!canvas.boxShadows.empty()) {
        expectRect("Card shadow uses card frame", canvas.boxShadows[0].rect, oneui::Rect{10.0f, 20.0f, 120.0f, 64.0f});
        expectEqual("Card shadow color r", canvas.boxShadows[0].shadow.color.r, 1);
        expectEqual("Card shadow offset y", static_cast<int>(canvas.boxShadows[0].shadow.offset.y), 6);
        expectNear("Card shadow blur", canvas.boxShadows[0].shadow.blurRadius, 18.0f);
        expectNear("Card shadow spread", canvas.boxShadows[0].shadow.spreadRadius, 2.0f);
        expectNear("Card shadow radius", canvas.boxShadows[0].radius, 10.0f);
    }
}

void testFormFieldHelperErrorAndRequiredMarker() {
    oneui::FormField field;
    field.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 90.0f});
    field.setLabel(L"Project name");
    field.setHelperText(L"Shown in the title");
    field.setErrorText(L"Project key is invalid");
    field.setRequired(true);
    field.setChild(std::make_shared<LayoutProbe>(oneui::Size{0.0f, 24.0f}));

    RecordingCanvas helperCanvas;
    field.paint(helperCanvas);

    expectEqual("FormField helper text paints when valid", countTextsWithTextAndColor(helperCanvas, L"Shown in the title", oneui::theme().formField.helperColor), 1);
    expectEqual("FormField error text is hidden when valid", countTextsWithTextAndColor(helperCanvas, L"Project key is invalid", oneui::theme().formField.errorColor), 0);
    expectEqual("FormField required marker paints", countTextsWithTextAndColor(helperCanvas, L"*", oneui::theme().formField.requiredMarkerColor), 1);

    field.setInvalid(true);

    RecordingCanvas errorCanvas;
    field.paint(errorCanvas);

    expectEqual("FormField helper text is hidden when invalid", countTextsWithTextAndColor(errorCanvas, L"Shown in the title", oneui::theme().formField.helperColor), 0);
    expectEqual("FormField error text paints when invalid", countTextsWithTextAndColor(errorCanvas, L"Project key is invalid", oneui::theme().formField.errorColor), 1);
}

void testFormFieldPropagatesAccessibilityToChild() {
    auto input = std::make_shared<oneui::TextField>(L"Fallback placeholder");

    oneui::FormField field;
    field.setLabel(L"Project key");
    field.setHelperText(L"Use lowercase letters");
    field.setErrorText(L"Project key is invalid");
    field.setRequired(true);
    field.setChild(input);

    auto validInfo = input->accessibilityInfo();
    expectWideEqual("FormField child accessibility name from label", validInfo.name, L"Project key");
    expectWideEqual("FormField child accessibility helper description", validInfo.description, L"Use lowercase letters");
    expectEqual("FormField child accessibility required state", validInfo.state.required ? 1 : 0, 1);
    expectEqual("FormField child accessibility valid state", validInfo.state.invalid ? 1 : 0, 0);

    field.setInvalid(true);

    auto invalidInfo = input->accessibilityInfo();
    expectWideEqual("FormField child accessibility error description", invalidInfo.description, L"Project key is invalid");
    expectEqual("FormField child accessibility invalid state", invalidInfo.state.invalid ? 1 : 0, 1);

    input->setAccessibleName(L"Custom project key");
    field.setLabel(L"Project code");

    auto customInfo = input->accessibilityInfo();
    expectWideEqual("FormField preserves explicit child accessibility name", customInfo.name, L"Custom project key");
}

void testFormFieldStyleOverridePaintsCustomColors() {
    oneui::FormField field;
    field.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 90.0f});
    field.setLabel(L"Project name");
    field.setHelperText(L"Helper copy");
    field.setRequired(true);

    const oneui::Color label{12, 34, 56};
    const oneui::Color helper{44, 66, 88};
    const oneui::Color marker{200, 30, 40};
    oneui::FormFieldStyleOverride style;
    style.labelColor = label;
    style.helperColor = helper;
    style.requiredMarkerColor = marker;
    field.setStyleOverride(style);

    RecordingCanvas canvas;
    field.paint(canvas);

    expectEqual("FormField style override label", countTextsWithTextAndColor(canvas, L"Project name", label), 1);
    expectEqual("FormField style override helper", countTextsWithTextAndColor(canvas, L"Helper copy", helper), 1);
    expectEqual("FormField style override required marker", countTextsWithTextAndColor(canvas, L"*", marker), 1);
}

void testValidationMessageStyleOverridePaintsCustomColors() {
    oneui::ValidationMessage helper(L"Helper message");
    helper.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 18.0f});

    const oneui::Color helperColor{20, 80, 120};
    const oneui::Color errorColor{180, 20, 20};
    oneui::ValidationMessageStyleOverride style;
    style.helperColor = helperColor;
    style.errorColor = errorColor;
    style.lineHeight = 24.0f;
    helper.setStyleOverride(style);

    RecordingCanvas helperCanvas;
    helper.paint(helperCanvas);

    expectEqual("ValidationMessage helper style override", countTextsWithTextAndColor(helperCanvas, L"Helper message", helperColor), 1);
    expectNear("ValidationMessage line-height style override", helper.preferredSize().height, 24.0f);

    helper.setTone(oneui::ValidationMessageTone::Error);

    RecordingCanvas errorCanvas;
    helper.paint(errorCanvas);

    expectEqual("ValidationMessage error style override", countTextsWithTextAndColor(errorCanvas, L"Helper message", errorColor), 1);
}

void testFormFieldChildLayoutUsesLabelPaddingAndControlWidth() {
    oneui::FormField field;
    field.setFrame(oneui::Rect{10.0f, 20.0f, 200.0f, 120.0f});
    field.setLabel(L"Platform");

    oneui::FormFieldStyleOverride style;
    style.padding = oneui::Insets{2.0f, 6.0f, 4.0f, 8.0f};
    style.labelLineHeight = 10.0f;
    style.labelGap = 3.0f;
    field.setStyleOverride(style);

    auto child = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 24.0f});
    field.setChild(child);

    RecordingCanvas canvas;
    field.paint(canvas);

    expectRect("FormField child frame", child->frame(), oneui::Rect{18.0f, 35.0f, 186.0f, 24.0f});
}

void testWrapLaysOutRowsWithPaddingAndGaps() {
    oneui::Wrap wrap;
    wrap.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 100.0f});
    wrap.setPadding(oneui::Insets{4.0f, 6.0f, 8.0f, 10.0f});
    wrap.setGap(5.0f);
    wrap.setRowGap(7.0f);

    auto first = std::make_shared<LayoutProbe>(oneui::Size{40.0f, 12.0f});
    auto hidden = std::make_shared<LayoutProbe>(oneui::Size{90.0f, 50.0f});
    auto second = std::make_shared<LayoutProbe>(oneui::Size{50.0f, 18.0f});
    auto third = std::make_shared<LayoutProbe>(oneui::Size{40.0f, 10.0f});
    hidden->setVisible(false);

    wrap.add(first);
    wrap.add(hidden);
    wrap.add(second);
    wrap.add(third);

    RecordingCanvas canvas;
    wrap.paint(canvas);

    expectRect("Wrap first frame", first->frame(), oneui::Rect{10.0f, 4.0f, 40.0f, 12.0f});
    expectRect("Wrap second frame", second->frame(), oneui::Rect{55.0f, 4.0f, 50.0f, 18.0f});
    expectRect("Wrap third frame", third->frame(), oneui::Rect{10.0f, 29.0f, 40.0f, 10.0f});
    expectRect("Wrap hidden child unchanged", hidden->frame(), oneui::Rect{0.0f, 0.0f, 0.0f, 0.0f});
}

void testDockViewLaysOutRegionsWithPaddingGapAndHiddenChild() {
    oneui::DockView dock;
    dock.setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 150.0f});
    dock.setPadding(oneui::Insets{10.0f});
    dock.setGap(5.0f);

    auto top = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 20.0f});
    auto right = std::make_shared<LayoutProbe>(oneui::Size{30.0f, 0.0f});
    auto bottom = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 15.0f});
    auto left = std::make_shared<LayoutProbe>(oneui::Size{25.0f, 0.0f});
    auto center = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 0.0f});

    dock.setTop(top);
    dock.setRight(right);
    dock.setBottom(bottom);
    dock.setLeft(left);
    dock.setCenter(center);

    RecordingCanvas canvas;
    dock.paint(canvas);

    expectRect("Dock top frame", top->frame(), oneui::Rect{10.0f, 10.0f, 180.0f, 20.0f});
    expectRect("Dock bottom frame", bottom->frame(), oneui::Rect{10.0f, 125.0f, 180.0f, 15.0f});
    expectRect("Dock left frame", left->frame(), oneui::Rect{10.0f, 35.0f, 25.0f, 85.0f});
    expectRect("Dock right frame", right->frame(), oneui::Rect{160.0f, 35.0f, 30.0f, 85.0f});
    expectRect("Dock center frame", center->frame(), oneui::Rect{40.0f, 35.0f, 115.0f, 85.0f});

    left->setVisible(false);
    dock.paint(canvas);

    expectRect("Dock hidden left keeps previous frame", left->frame(), oneui::Rect{10.0f, 35.0f, 25.0f, 85.0f});
    expectRect("Dock center expands past hidden left", center->frame(), oneui::Rect{10.0f, 35.0f, 145.0f, 85.0f});
}

void testAppShellLaysOutProductRegionsAndCollapsibleSidebar() {
    oneui::AppShell shell;
    shell.setFrame(oneui::Rect{0.0f, 0.0f, 1000.0f, 700.0f});
    shell.setPadding(oneui::Insets{10.0f});
    shell.setGap(4.0f);
    shell.setSidebarWidth(200.0f);
    shell.setHeaderHeight(60.0f);
    shell.setFooterHeight(30.0f);

    auto sidebar = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 0.0f});
    auto header = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 0.0f});
    auto content = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 0.0f});
    auto footer = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 0.0f});

    shell.setSidebar(sidebar);
    shell.setHeader(header);
    shell.setContent(content);
    shell.setFooter(footer);

    RecordingCanvas canvas;
    shell.paint(canvas);

    expectRect("AppShell sidebar frame", sidebar->frame(), oneui::Rect{10.0f, 10.0f, 200.0f, 680.0f});
    expectRect("AppShell header frame", header->frame(), oneui::Rect{214.0f, 10.0f, 776.0f, 60.0f});
    expectRect("AppShell content frame", content->frame(), oneui::Rect{214.0f, 74.0f, 776.0f, 582.0f});
    expectRect("AppShell footer frame", footer->frame(), oneui::Rect{214.0f, 660.0f, 776.0f, 30.0f});

    shell.setSidebarVisible(false);
    shell.paint(canvas);

    expectRect("AppShell hidden sidebar keeps previous frame", sidebar->frame(), oneui::Rect{10.0f, 10.0f, 200.0f, 680.0f});
    expectRect("AppShell header expands with hidden sidebar", header->frame(), oneui::Rect{10.0f, 10.0f, 980.0f, 60.0f});
    expectRect("AppShell content expands with hidden sidebar", content->frame(), oneui::Rect{10.0f, 74.0f, 980.0f, 582.0f});
    expectRect("AppShell footer expands with hidden sidebar", footer->frame(), oneui::Rect{10.0f, 660.0f, 980.0f, 30.0f});

    shell.setSidebarVisible(true);
    shell.setFooterSpanSidebar(true);
    shell.paint(canvas);

    expectTrue("AppShell footer span flag", shell.footerSpansSidebar());
    expectRect("AppShell spanning footer", footer->frame(), oneui::Rect{10.0f, 660.0f, 980.0f, 30.0f});
    expectRect("AppShell spanning footer shortens sidebar", sidebar->frame(), oneui::Rect{10.0f, 10.0f, 200.0f, 646.0f});
    expectRect("AppShell spanning footer keeps content above status", content->frame(), oneui::Rect{214.0f, 74.0f, 776.0f, 582.0f});
}

void testProductShellComputesReusableRemoteClientLayout() {
    oneui::ProductShellMetrics metrics;
    metrics.sidebarWidth = 180.0f;
    metrics.headerHeight = 80.0f;
    metrics.footerHeight = 30.0f;
    metrics.contentPadding = 20.0f;
    metrics.cardGap = 12.0f;
    metrics.serviceCardHeight = 70.0f;
    metrics.actionCardHeight = 150.0f;
    metrics.minLogHeight = 120.0f;

    const auto shell = oneui::computeProductShellLayout(oneui::Size{1000.0f, 700.0f}, metrics);
    expectEqual("ProductShell sidebar visible", shell.sidebarVisible ? 1 : 0, 1);
    expectRect("ProductShell sidebar", shell.sidebar, oneui::Rect{0.0f, 0.0f, 180.0f, 700.0f});
    expectRect("ProductShell header", shell.header, oneui::Rect{180.0f, 0.0f, 820.0f, 80.0f});
    expectRect("ProductShell content", shell.content, oneui::Rect{180.0f, 80.0f, 820.0f, 590.0f});
    expectRect("ProductShell footer", shell.footer, oneui::Rect{180.0f, 670.0f, 820.0f, 30.0f});

    const auto sidebarChrome = oneui::computeProductSidebarLayout(shell.sidebar, metrics);
    expectRect("ProductSidebar avatar", sidebarChrome.avatar, oneui::Rect{12.0f, 21.0f, 32.0f, 32.0f});
    expectRect("ProductSidebar first nav", sidebarChrome.navItems[0], oneui::Rect{8.0f, 82.0f, 164.0f, 38.0f});
    expectRect("ProductSidebar bottom settings", sidebarChrome.bottomSettings, oneui::Rect{8.0f, 638.0f, 164.0f, 38.0f});

    const auto topBar = oneui::computeProductTopBarLayout(shell.header, metrics);
    expectRect("ProductTopBar search", topBar.search, oneui::Rect{278.4f, 12.0f, 472.0f, 32.0f});
    expectRect("ProductTopBar new segment", topBar.newSegment, oneui::Rect{874.0f, 12.0f, 56.0f, 32.0f});
    expectRect("ProductTopBar notification", topBar.notification, oneui::Rect{948.0f, 12.0f, 32.0f, 32.0f});

    const auto dashboard = oneui::computeProductDashboardLayout(shell.content, metrics);
    expectEqual("ProductDashboard two columns", dashboard.twoColumns ? 1 : 0, 1);
    expectRect("ProductDashboard service", dashboard.serviceCard, oneui::Rect{200.0f, 100.0f, 780.0f, 70.0f});
    expectRect("ProductDashboard primary", dashboard.primaryCard, oneui::Rect{200.0f, 182.0f, 384.0f, 150.0f});
    expectRect("ProductDashboard secondary", dashboard.secondaryCard, oneui::Rect{596.0f, 182.0f, 384.0f, 150.0f});
    expectRect("ProductDashboard log", dashboard.logCard, oneui::Rect{200.0f, 344.0f, 780.0f, 306.0f});

    const auto compact = oneui::computeProductShellLayout(oneui::Size{700.0f, 500.0f}, metrics);
    expectEqual("ProductShell compact hides sidebar", compact.sidebarVisible ? 1 : 0, 0);
    expectRect("ProductShell compact header", compact.header, oneui::Rect{0.0f, 0.0f, 700.0f, 80.0f});

    const auto row = oneui::computeProductFormRowLayout(dashboard.primaryCard, 220.0f, 96.0f, metrics);
    expectRect("ProductFormRow label", row.label, oneui::Rect{216.0f, 222.0f, 108.0f, 26.0f});
    expectRect("ProductFormRow control", row.control, oneui::Rect{324.0f, 220.0f, 136.0f, 26.0f});
    expectRect("ProductFormRow trailing", row.trailing, oneui::Rect{472.0f, 220.0f, 96.0f, 26.0f});

    const auto assist = oneui::computeProductAssistHomeLayout(shell.content, metrics);
    expectRect("ProductAssist local title", assist.localTitle, oneui::Rect{270.0f, 98.0f, 640.0f, 28.0f});
    expectRect("ProductAssist local device pill", assist.localDevicePill, oneui::Rect{490.0f, 97.0f, 104.0f, 28.0f});
    expectRect("ProductAssist local switch", assist.localSwitch, oneui::Rect{432.0f, 100.0f, 48.0f, 24.0f});
    expectRect("ProductAssist local code", assist.localCode, oneui::Rect{270.0f, 152.0f, 640.0f, 56.0f});
    expectRect("ProductAssist permanent code", assist.permanentCode, oneui::Rect{270.0f, 212.0f, 640.0f, 28.0f});
    expectRect("ProductAssist local credential input", assist.localCredentialInput, oneui::Rect{270.0f, 262.0f, 438.0f, 42.0f});
    expectRect("ProductAssist generate button", assist.generateButton, oneui::Rect{720.0f, 262.0f, 190.0f, 42.0f});
    expectRect("ProductAssist remote device", assist.remoteDeviceInput, oneui::Rect{270.0f, 380.0f, 254.04f, 42.0f});
    expectRect("ProductAssist remote code", assist.remoteCodeInput, oneui::Rect{536.04f, 380.0f, 171.96f, 42.0f});
    expectRect("ProductAssist connect button", assist.remoteConnectButton, oneui::Rect{720.0f, 380.0f, 190.0f, 42.0f});
    expectEqual("ProductAssist recent card count", assist.recentCardCount, 6);
    expectRect("ProductAssist first recent card", assist.recentCards[0], oneui::Rect{270.0f, 508.0f, 190.0f, 88.0f});
    expectRect("ProductAssist third recent card", assist.recentCards[2], oneui::Rect{674.0f, 508.0f, 190.0f, 88.0f});

    const auto status = oneui::computeProductStatusStripLayout(oneui::Rect{270.0f, 612.0f, 640.0f, 54.0f});
    expectRect("ProductStatus icon", status.icon, oneui::Rect{286.0f, 628.0f, 16.0f, 16.0f});
    expectRect("ProductStatus copy button", status.copyButton, oneui::Rect{792.0f, 623.0f, 48.0f, 26.0f});
    expectRect("ProductStatus details button", status.detailsButton, oneui::Rect{848.0f, 623.0f, 48.0f, 26.0f});
    expectRect("ProductStatus collapsed details", status.details, oneui::Rect{312.0f, 666.0f, 584.0f, 0.0f});

    const auto expandedStatus = oneui::computeProductStatusStripLayout(oneui::Rect{270.0f, 612.0f, 640.0f, 132.0f}, true);
    expectRect("ProductStatus expanded details", expandedStatus.details, oneui::Rect{312.0f, 670.0f, 584.0f, 64.0f});

    const auto chrome = oneui::computeProductWindowChromeLayout(oneui::Size{1000.0f, 700.0f}, metrics);
    expectRect("ProductChrome frame", chrome.frame, oneui::Rect{0.0f, 0.0f, 1000.0f, 700.0f});
    expectRect("ProductChrome title bar", chrome.titleBar, oneui::Rect{1.0f, 1.0f, 998.0f, 34.0f});
    expectRect("ProductChrome minimize", chrome.minimizeButton, oneui::Rect{861.0f, 1.0f, 46.0f, 34.0f});
    expectRect("ProductChrome maximize", chrome.maximizeButton, oneui::Rect{907.0f, 1.0f, 46.0f, 34.0f});
    expectRect("ProductChrome close", chrome.closeButton, oneui::Rect{953.0f, 1.0f, 46.0f, 34.0f});
    expectRect("ProductChrome content", chrome.content, oneui::Rect{1.0f, 35.0f, 998.0f, 664.0f});
}

void testMaterial3TokensResolveStateLayersAndElevation() {
    const oneui::Color base{29, 27, 32};
    const oneui::Color state{230, 225, 229};
    const auto hover = oneui::material3StateLayer(base, state, oneui::MaterialState::Hovered);
    const auto focus = oneui::material3StateLayer(base, state, oneui::MaterialState::Focused);
    const auto pressed = oneui::material3StateLayer(base, state, oneui::MaterialState::Pressed);

    expectEqual("Material3 hover red", hover.r, 45);
    expectEqual("Material3 hover green", hover.g, 43);
    expectEqual("Material3 hover blue", hover.b, 48);
    expectEqual("Material3 focus red", focus.r, 49);
    expectEqual("Material3 pressed equals focus", pressed.r, focus.r);

    const auto level0 = oneui::material3ElevationShadow(oneui::MaterialElevationLevel::Level0);
    const auto level2 = oneui::material3ElevationShadow(oneui::MaterialElevationLevel::Level2);
    expectNear("Material3 level0 blur", level0.blurRadius, 0.0f);
    expectNear("Material3 level2 blur", level2.blurRadius, 6.0f);
    expectNear("Material3 level2 y", level2.offset.y, 2.0f);
}

void testAnimationTransitionsInterpolateAndComplete() {
    expectNear("Animation clamp lower", static_cast<float>(oneui::clampUnit(-0.5)), 0.0f);
    expectNear("Animation clamp upper", static_cast<float>(oneui::clampUnit(1.5)), 1.0f);
    expectNear("Animation linear easing", static_cast<float>(oneui::applyEasing(oneui::EasingCurve::Linear, 0.25)), 0.25f);

    oneui::FloatTransition alpha(0.0f);
    alpha.animateTo(1.0f, 1000.0, oneui::TransitionSpec{100.0, oneui::EasingCurve::Linear});
    expectEqual("FloatTransition starts running", alpha.running() ? 1 : 0, 1);
    const float firstAlpha = alpha.value();
    alpha.tick(1004.0);
    expectNear("FloatTransition high-refresh frame keeps the initial advance", alpha.value(), firstAlpha);
    expectEqual("FloatTransition mid tick handled", alpha.tick(1050.0) ? 1 : 0, 1);
    expectNear("FloatTransition mid value", alpha.value(), 0.5f);
    expectEqual("FloatTransition complete tick handled", alpha.tick(1100.0) ? 1 : 0, 1);
    expectNear("FloatTransition final value", alpha.value(), 1.0f);
    expectEqual("FloatTransition stops at target", alpha.running() ? 1 : 0, 0);

    oneui::ColorTransition color(oneui::Color{0, 10, 20, 30});
    color.animateTo(oneui::Color{100, 110, 120, 130}, 0.0, oneui::TransitionSpec{100.0, oneui::EasingCurve::Linear});
    const auto firstColor = color.value();
    color.tick(4.0);
    expectEqual("ColorTransition high-refresh frame keeps the initial advance", color.value().r, firstColor.r);
    color.tick(50.0);
    expectEqual("ColorTransition red halfway", color.value().r, 50);
    expectEqual("ColorTransition alpha halfway", color.value().a, 80);
    color.tick(100.0);
    expectEqual("ColorTransition final blue", color.value().b, 120);
    expectEqual("ColorTransition complete", color.running() ? 1 : 0, 0);
}

void testStyleSheetResolvesCssLikeSelectorsAndStates() {
    oneui::StyleSheet sheet;
    expectEqual("StyleSheet initial version", static_cast<int>(sheet.version()), 0);

    oneui::StyleRule base;
    base.selector = ".button";
    base.box.background.color = oneui::Color{32, 34, 42};
    base.box.borderColor = oneui::Color{54, 58, 70};
    base.box.borderWidth = 1.0f;
    base.box.radius = 6.0f;
    sheet.addRule(base);
    expectEqual("StyleSheet addRule bumps version", static_cast<int>(sheet.version()), 1);

    oneui::StyleRule primary;
    primary.selector = ".button.primary";
    primary.box.background.color = oneui::Color{39, 94, 225};
    primary.box.foreground = oneui::Color{255, 255, 255};
    sheet.addRule(primary);

    oneui::StyleRule hover;
    hover.selector = ".button.primary:hover";
    hover.box.background.color = oneui::Color{52, 113, 246};
    hover.box.shadows.push_back(oneui::StyleShadow{oneui::Color{0, 0, 0, 90}, oneui::Point{0.0f, 8.0f}, 18.0f, 0.0f, false});
    sheet.addRule(hover);

    const oneui::StyleBox resolved = sheet.resolve(
        oneui::StyleNode{"button", {"button", "primary"}, oneui::StyleStateHover});

    expectEqual("StyleSheet hover keeps base radius", static_cast<int>(resolved.radius.value_or(0.0f)), 6);
    expectEqual("StyleSheet hover color wins", resolved.background.color->r, 52);
    expectEqual("StyleSheet class foreground wins", resolved.foreground->b, 255);
    expectEqual("StyleSheet hover shadow applied", static_cast<int>(resolved.shadows.size()), 1);

    oneui::StyleRule lateHover;
    lateHover.selector = ".button.primary:hover";
    lateHover.box.background.color = oneui::Color{77, 128, 255};
    sheet.addRule(lateHover);
    expectEqual("StyleSheet later addRule bumps version", static_cast<int>(sheet.version()), 4);
    const oneui::StyleBox afterCacheInvalidation = sheet.resolve(
        oneui::StyleNode{"button", {"button", "primary"}, oneui::StyleStateHover});
    expectEqual("StyleSheet resolve cache invalidates after addRule", afterCacheInvalidation.background.color->r, 77);

    sheet.setCustomProperty("--accent", "#123456");
    expectEqual("StyleSheet custom property bumps version", static_cast<int>(sheet.version()), 5);

    expectEqual("StyleSheet selected pseudo parsing", static_cast<int>(oneui::parseStylePseudoState("selected")), static_cast<int>(oneui::StyleStateSelected));
    expectEqual("StyleSheet read-only pseudo parsing", static_cast<int>(oneui::parseStylePseudoState("read-only")), static_cast<int>(oneui::StyleStateReadOnly));
    expectEqual("StyleSheet focus-visible pseudo parsing", static_cast<int>(oneui::parseStylePseudoState("focus-visible")), static_cast<int>(oneui::StyleStateFocus));
    expectEqual(
        "StyleSheet unsupported pseudo does not match normal state",
        oneui::selectorMatches(
            ".button:unsupported",
            oneui::StyleNode{"button", {"button"}, oneui::StyleStateNone})
            ? 1
            : 0,
        0);
}

void testCompiledSelectorsPreserveMatchingAndSheetCopies() {
    oneui::StyleSheet sheet;
    const std::vector<std::string> selectors = {
        "button", ".primary", "button.primary:hover", ".primary:active:selected",
        ".primary:unsupported", "label.primary", " .primary.focused:focus-visible ",
        "", ".primary.primary", ".primary:disabled", ".primary:read-only"
    };
    for (std::size_t index = 0; index < selectors.size(); ++index) {
        oneui::StyleRule rule;
        rule.selector = selectors[index];
        rule.box.radius = static_cast<float>(index + 1);
        sheet.addRule(rule);
    }
    const auto check = [&](const oneui::StyleSheet& value) {
        for (unsigned state = 0; state < 128; ++state) {
            for (const auto& tag : {"button", "label", "panel"}) {
                const oneui::StyleNode node{tag, {"primary", "focused"}, state};
                std::vector<const oneui::StyleRule*> matches;
                for (const auto& rule : value.rules()) {
                    if (oneui::selectorMatches(rule.selector, node)) matches.push_back(&rule);
                }
                std::stable_sort(matches.begin(), matches.end(), [](const auto* a, const auto* b) {
                    const int x = oneui::selectorSpecificity(a->selector), y = oneui::selectorSpecificity(b->selector);
                    return x == y ? a->order < b->order : x < y;
                });
                const int expected = matches.empty() ? 0 : static_cast<int>(*matches.back()->box.radius);
                expectEqual("compiled selector preserves string matcher cascade", static_cast<int>(value.resolve(node).radius.value_or(0)), expected);
            }
        }
    };
    check(sheet);
    auto copy = sheet;
    oneui::StyleRule late; late.selector = ".primary.primary"; late.box.radius = 99.0f;
    copy.addRule(late);
    copy.setCustomProperty("--accent", "#ffffff");
    check(copy);
    auto moved = std::move(copy);
    check(moved);
    sheet = moved;
    check(sheet);
}

void testStyleSheetParsesCssLikeRules() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool ok = sheet.addRulesFromCss(std::string("\xEF\xBB\xBF") + R"css(
        :root {
            --input-bg: #191a20;
            --input-fg: #eef2ff;
            --focus-blue: #4a79e6;
            --missing-fallback-check: #010203;
        }

        .input {
            background: var(--input-bg);
            color: var(--input-fg);
            placeholder-color: #8b92a3;
            caret-color: var(--focus-blue);
            selection-color: #2859c566;
            border-color: #2a2d38;
            border-width: 1px;
            border-radius: 8px;
            width: 240px;
            height: 42px;
            grid-min-column-width: 228px;
            font-size: 13px;
            font-weight: 600;
            detail-font-size: 11px;
            detail-font-weight: 400;
            text-inset: 9px;
            title-offset-y: 4px;
            detail-offset-y: 22px;
            scrollbar-color: #6d7188aa;
            scrollbar-width: 3px;
            outline-color: var(--unknown-outline, #1f54da44);
            outline-width: 2px;
            outline-offset: 1px;
            opacity: 0.5;
            content-background-color: #17181e;
            content-inset: 10px 12px;
            content-radius: 4px;
            transition-duration: 140ms;
            transition-timing-function: ease-out;
            box-shadow: 0px 2px 8px #00000070, inset 0px 0px 1px #ffffff18;
        }

        .input:focus {
            border-color: var(--focus-blue);
        }

        .input:read-only {
            background: #20222a;
            color: #a8afbd;
        }

        .recent-card {
            background: linear-gradient(135deg, #5386ff, #5930d2);
        }

        .transparent-surface {
            background: transparent;
        }

        .chip {
            border: 2px solid rgba(42, 45, 56, 0.75);
            outline: 3px solid rgb(31, 84, 218);
            transition: all 90ms ease-in-out;
            box-shadow: 0px 6px 18px rgba(0, 0, 0, 0.28), inset 0px 0px 1px rgba(255, 255, 255, 0.10);
        }
    )css", &error);

    expectEqual("StyleSheet CSS parse succeeds", ok ? 1 : 0, 1);
    expectEqual("StyleSheet CSS parse stores rules", static_cast<int>(sheet.rules().size()), 6);
    expectEqual("StyleSheet CSS stores root variables", static_cast<int>(sheet.customProperties().size()), 4);
    const auto inputBg = sheet.customProperty("--input-bg");
    expectEqual("StyleSheet CSS custom property lookup exists", inputBg ? 1 : 0, 1);
    if (inputBg) {
        expectEqual("StyleSheet CSS custom property lookup value", *inputBg == "#191a20" ? 1 : 0, 1);
    }

    const auto beforeThemeChange =
        sheet.resolve(oneui::StyleNode{"input", {"input"}, oneui::StyleStateNone});
    expectEqual("StyleSheet CSS variable initially resolves", beforeThemeChange.background.color->r, 25);
    sheet.setCustomProperty("--input-bg", "#f5f6f8");
    const auto afterThemeChange =
        sheet.resolve(oneui::StyleNode{"input", {"input"}, oneui::StyleStateNone});
    expectEqual("StyleSheet CSS variable re-resolves after update", afterThemeChange.background.color->r, 245);

    const auto focused = sheet.resolve(oneui::StyleNode{"input", {"input"}, oneui::StyleStateFocus});
    expectEqual("StyleSheet CSS focus border wins", focused.borderColor->r, 74);
    expectEqual("StyleSheet CSS keeps base radius", static_cast<int>(focused.radius.value_or(0.0f)), 8);
    expectEqual("StyleSheet CSS parses outline width", static_cast<int>(focused.outlineWidth.value_or(0.0f)), 2);
    expectEqual("StyleSheet CSS parses outline alpha", focused.outlineColor->a, 68);
    expectEqual("StyleSheet CSS parses opacity", static_cast<int>(focused.opacity.value_or(0.0f) * 100.0f), 50);
    expectEqual("StyleSheet CSS parses font size", static_cast<int>(focused.fontSize.value_or(0.0f)), 13);
    expectEqual("StyleSheet CSS parses font weight", focused.fontWeight.value_or(0), 600);
    expectEqual("StyleSheet CSS parses detail font size", static_cast<int>(focused.detailFontSize.value_or(0.0f)), 11);
    expectEqual("StyleSheet CSS parses detail font weight", focused.detailFontWeight.value_or(0), 400);
    expectEqual("StyleSheet CSS parses text inset", static_cast<int>(focused.textInset.value_or(0.0f)), 9);
    expectEqual("StyleSheet CSS parses title offset", static_cast<int>(focused.titleOffsetY.value_or(0.0f)), 4);
    expectEqual("StyleSheet CSS parses detail offset", static_cast<int>(focused.detailOffsetY.value_or(0.0f)), 22);
    expectEqual("StyleSheet CSS parses scrollbar alpha", focused.scrollbarColor->a, 170);
    expectEqual("StyleSheet CSS parses scrollbar width", static_cast<int>(focused.scrollbarWidth.value_or(0.0f)), 3);
    expectEqual("StyleSheet CSS parses width", static_cast<int>(focused.width.value_or(0.0f)), 240);
    expectEqual("StyleSheet CSS parses height", static_cast<int>(focused.height.value_or(0.0f)), 42);
    expectEqual("StyleSheet CSS parses grid minimum column width", static_cast<int>(focused.gridMinColumnWidth.value_or(0.0f)), 228);
    expectEqual("StyleSheet CSS parses placeholder color", focused.placeholderColor->r, 139);
    expectEqual("StyleSheet CSS parses caret color", focused.caretColor->b, 230);
    expectEqual("StyleSheet CSS parses selection color alpha", focused.selectionColor->a, 102);
    expectEqual("StyleSheet CSS parses content radius", static_cast<int>(focused.content.radius.value_or(0.0f)), 4);
    expectEqual("StyleSheet CSS parses content inset left", static_cast<int>(focused.content.inset->left), 12);
    expectEqual("StyleSheet CSS parses transition duration", static_cast<int>(focused.transitionDurationMs.value_or(0.0)), 140);
    expectEqual("StyleSheet CSS parses transition easing", static_cast<int>(focused.transitionEasing.value_or(oneui::EasingCurve::Linear)), static_cast<int>(oneui::EasingCurve::EaseOutCubic));
    expectEqual("StyleSheet CSS parses two shadows", static_cast<int>(focused.shadows.size()), 2);
    expectEqual("StyleSheet CSS parses alpha", focused.shadows.back().color.a, 24);

    const auto readOnly = sheet.resolve(oneui::StyleNode{"input", {"input"}, oneui::StyleStateReadOnly});
    expectEqual("StyleSheet CSS read-only background wins", readOnly.background.color->r, 32);
    expectEqual("StyleSheet CSS read-only foreground wins", readOnly.foreground->r, 168);

    const auto card = sheet.resolve(oneui::StyleNode{"div", {"recent-card"}, oneui::StyleStateNone});
    expectEqual("StyleSheet CSS gradient start blue", card.background.gradientStart->b, 255);
    expectEqual("StyleSheet CSS gradient end red", card.background.gradientEnd->r, 89);
    expectEqual("StyleSheet CSS gradient angle", static_cast<int>(card.background.gradientAngleDegrees.value_or(0.0f)), 135);

    const auto transparent = sheet.resolve(oneui::StyleNode{"div", {"transparent-surface"}, oneui::StyleStateNone});
    expectEqual("StyleSheet CSS parses transparent keyword", transparent.background.color->a, 0);

    const auto chip = sheet.resolve(oneui::StyleNode{"span", {"chip"}, oneui::StyleStateNone});
    expectEqual("StyleSheet CSS border shorthand width", static_cast<int>(chip.borderWidth.value_or(0.0f)), 2);
    expectEqual("StyleSheet CSS border shorthand rgba alpha", chip.borderColor->a, 191);
    expectEqual("StyleSheet CSS outline shorthand width", static_cast<int>(chip.outlineWidth.value_or(0.0f)), 3);
    expectEqual("StyleSheet CSS outline shorthand rgb blue", chip.outlineColor->b, 218);
    expectEqual("StyleSheet CSS transition shorthand duration", static_cast<int>(chip.transitionDurationMs.value_or(0.0)), 90);
    expectEqual("StyleSheet CSS transition shorthand easing", static_cast<int>(chip.transitionEasing.value_or(oneui::EasingCurve::Linear)), static_cast<int>(oneui::EasingCurve::EaseInOutCubic));
    expectEqual("StyleSheet CSS box-shadow rgba count", static_cast<int>(chip.shadows.size()), 2);
    expectEqual("StyleSheet CSS box-shadow rgba alpha", chip.shadows.front().color.a, 71);
    expectEqual("StyleSheet CSS inset rgba alpha", chip.shadows.back().color.a, 26);

    oneui::StyleSheet invalidSheet;
    std::string invalidError;
    const bool invalidOk = invalidSheet.addRulesFromCss(".bad { color: var(--missing-token); }", &invalidError);
    expectEqual("StyleSheet CSS unknown variable without fallback fails", invalidOk ? 1 : 0, 0);
    expectEqual("StyleSheet CSS unknown variable reports token", invalidError.find("--missing-token") != std::string::npos ? 1 : 0, 1);
}

void testStyleAdapterBuildsButtonAndTextFieldOverrides() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool ok = sheet.addRulesFromCss(R"css(
        .button {
            background: #20222a;
            color: #ffffff;
            border-color: #363a46;
            border-width: 1px;
            border-radius: 6px;
            outline-color: #1f54da44;
            outline-width: 2px;
            outline-offset: 1px;
            transition-duration: 90ms;
            transition-timing-function: ease-in-out;
            box-shadow: 0px 4px 14px #00000050;
        }

        .button:hover {
            background: #3471f6;
        }

        .button:active {
            background: #2459d9;
        }

        .button:disabled {
            color: #7b8190;
        }

        .input {
            background: #191a20;
            color: #e9edf7;
            placeholder-color: #8b92a3;
            caret-color: #4a79e6;
            selection-color: #2859d960;
            border-color: #2a2d38;
            border-radius: 8px;
            padding: 0px 14px;
            outline-color: #1f54da44;
            outline-width: 2px;
            outline-offset: 1px;
            transition-duration: 0.16s;
            transition-timing-function: linear;
            box-shadow: 0px 2px 8px #00000050, inset 0px 0px 1px #ffffff18;
        }

        .input:focus {
            border-color: #4a79e6;
        }

        .input:read-only {
            background: #20222a;
            color: #a8afbd;
        }

        .select {
            background: #22242b;
            content-background: #111318;
            color: #d7dbe5;
            border-color: #414552;
            border-width: 1px;
            border-radius: 4px;
            content-radius: 3px;
            padding: 0px 8px;
            outline-color: #1f54da44;
            outline-width: 2px;
            outline-offset: 1px;
        }

        .select:hover {
            background: #333640;
        }

        .select:selected {
            content-background: #44495a;
            color: #f2f4f8;
        }

        .select:focus {
            border-color: #4a79e6;
        }

        .progress {
            background: #303440;
            color: #5b55d6;
            border-radius: 3px;
        }

        .progress:disabled {
            color: #686b76;
        }

        .popup {
            background: #14161c;
            color: #eef1f7;
            border-color: #363b48;
            border-width: 2px;
            border-radius: 6px;
            padding: 4px 8px;
            gap: 7px;
            box-shadow: 0px 20px 30px #00000080;
        }

        .interactive-surface {
            background: #1f2130;
            border-color: #3a3e50;
            border-width: 1px;
            border-radius: 8px;
            transition-duration: 120ms;
            transition-timing-function: ease-out;
        }

        .interactive-surface:hover {
            background: #292d40;
        }

        .interactive-surface:active {
            background: #191b28;
        }

        .interactive-surface:disabled {
            border-color: #252836;
        }

        .interactive-surface:focus {
            border-color: #4a79e6;
            border-width: 2px;
        }

        .card {
            background: #181a20;
            border-color: #303440;
            border-radius: 10px;
            box-shadow: 0px 10px 24px #0000005a, inset 0px 0px 1px #ffffff18;
        }

        .window {
            background: #101116;
        }

        .sidebar {
            background: #1d1e24;
        }

        .nav-item:selected {
            background: #35323f;
            color: #ff2d74;
        }

        .legacy-nav.selected {
            background: #3a3444;
            color: #f4f4f8;
        }
    )css", &error);

    expectEqual("StyleAdapter CSS parse succeeds", ok ? 1 : 0, 1);

    const auto button = oneui::buttonStyleOverrideFromStyleSheet(sheet, oneui::StyleNode{"button", {"button"}, oneui::StyleStateNone});
    expectEqual("StyleAdapter button normal background", button.normal->background->r, 32);
    expectEqual("StyleAdapter button hover background", button.hovered->background->r, 52);
    expectEqual("StyleAdapter button pressed background", button.pressed->background->r, 36);
    expectEqual("StyleAdapter button disabled foreground", button.disabled->foreground->r, 123);
    expectEqual("StyleAdapter button shadows", static_cast<int>(button.normal->shadows->size()), 1);
    expectEqual("StyleAdapter button transition duration", static_cast<int>(button.normal->transition->durationMs), 90);
    expectEqual("StyleAdapter button transition easing", static_cast<int>(button.normal->transition->easing), static_cast<int>(oneui::EasingCurve::EaseInOutCubic));
    expectEqual("StyleAdapter button focus ring width", static_cast<int>(button.focusVisible->focusRing->width.value_or(0.0f)), 2);
    expectEqual("StyleAdapter button focus ring alpha", button.focusVisible->focusRing->color->a, 68);

    const auto textField = oneui::textFieldStyleOverrideFromStyleSheet(sheet, oneui::StyleNode{"input", {"input"}, oneui::StyleStateNone});
    expectEqual("StyleAdapter input normal background", textField.normal->background->r, 25);
    expectEqual("StyleAdapter input normal foreground", textField.normal->foreground->r, 233);
    expectEqual("StyleAdapter input placeholder", textField.normal->placeholderForeground->r, 139);
    expectEqual("StyleAdapter input caret", textField.normal->caretColor->b, 230);
    expectEqual("StyleAdapter input selection", textField.normal->selectionBackground->a, 96);
    expectEqual("StyleAdapter input padding left", static_cast<int>(textField.normal->padding->left), 14);
    expectEqual("StyleAdapter input shadows", static_cast<int>(textField.normal->shadows->size()), 2);
    expectEqual("StyleAdapter input transition duration", static_cast<int>(textField.normal->transition->durationMs), 160);
    expectEqual("StyleAdapter input transition easing", static_cast<int>(textField.normal->transition->easing), static_cast<int>(oneui::EasingCurve::Linear));
    expectEqual("StyleAdapter input focus border", textField.focusVisible->border->r, 74);
    expectEqual("StyleAdapter input read-only background", textField.readOnly->background->r, 32);
    expectEqual("StyleAdapter input read-only foreground", textField.readOnly->foreground->r, 168);

    const auto select = oneui::selectStyleOverrideFromStyleSheet(
        sheet,
        oneui::StyleNode{"select", {"select"}, oneui::StyleStateNone});
    expectEqual("StyleAdapter select normal background", select.normal->background->r, 34);
    expectEqual("StyleAdapter select popup background", select.normal->popupBackground->r, 17);
    expectEqual("StyleAdapter select option foreground", select.normal->optionForeground->r, 215);
    expectEqual("StyleAdapter select hover option background", select.hovered->optionBackground->r, 51);
    expectEqual(
        "StyleAdapter select selected option background",
        select.selected->selectedOptionBackground->r,
        68);
    expectEqual("StyleAdapter select focus border", select.focusVisible->border->r, 74);

    const auto progress = oneui::progressBarStyleOverrideFromStyleSheet(
        sheet,
        oneui::StyleNode{"progress", {"progress"}, oneui::StyleStateNone});
    expectEqual("StyleAdapter progress track background", progress.trackBackground->r, 48);
    expectEqual("StyleAdapter progress fill", progress.fill->r, 91);
    expectEqual("StyleAdapter progress disabled fill", progress.disabledFill->r, 104);
    expectEqual("StyleAdapter progress radius", static_cast<int>(*progress.radius), 3);

    const auto popup = oneui::popupStyleOverrideFromStyleSheet(
        sheet,
        oneui::StyleNode{"popup", {"popup"}, oneui::StyleStateNone});
    expectEqual("StyleAdapter popup background", popup.background->r, 20);
    expectEqual("StyleAdapter popup foreground", popup.foreground->r, 238);
    expectEqual("StyleAdapter popup border", popup.border->r, 54);
    expectEqual("StyleAdapter popup border width", static_cast<int>(*popup.borderWidth), 2);
    expectEqual("StyleAdapter popup radius", static_cast<int>(*popup.radius), 6);
    expectEqual("StyleAdapter popup padding left", static_cast<int>(popup.padding->left), 8);
    expectEqual("StyleAdapter popup offset", static_cast<int>(*popup.offset), 7);
    expectEqual("StyleAdapter popup elevation", static_cast<int>(*popup.elevation), 3);

    const auto interactive = oneui::interactiveSurfaceStyleFromStyleSheet(
        sheet,
        oneui::StyleNode{"interactive-surface", {"interactive-surface"}, oneui::StyleStateNone});
    expectEqual("StyleAdapter interactive normal background", interactive.normal.background.r, 31);
    expectEqual("StyleAdapter interactive hover background", interactive.hovered.background.r, 41);
    expectEqual("StyleAdapter interactive pressed background", interactive.pressed.background.r, 25);
    expectEqual("StyleAdapter interactive disabled border", interactive.disabled.border.r, 37);
    expectEqual("StyleAdapter interactive focus border", interactive.focusVisible.border.r, 74);
    expectEqual("StyleAdapter interactive focus width", static_cast<int>(interactive.focusVisible.borderWidth), 2);
    expectEqual("StyleAdapter interactive transition duration", static_cast<int>(interactive.transition.durationMs), 120);
    expectEqual("StyleAdapter interactive transition easing", static_cast<int>(interactive.transition.easing), static_cast<int>(oneui::EasingCurve::EaseOutCubic));

    const auto card = oneui::cardStyleBoxFromStyleSheet(sheet, oneui::StyleNode{"section", {"card"}, oneui::StyleStateNone});
    expectEqual("StyleAdapter card background", card.background.color->r, 24);
    expectEqual("StyleAdapter card border", card.borderColor->r, 48);
    expectEqual("StyleAdapter card shadows", static_cast<int>(card.shadows.size()), 2);

    const auto shell = oneui::productShellStyleFromStyleSheet(sheet);
    expectEqual("StyleAdapter shell window background", shell.window.background.color->r, 16);
    expectEqual("StyleAdapter shell sidebar background", shell.sidebar.background.color->r, 29);
    expectEqual("StyleAdapter shell selected nav background", shell.selectedNavItem.background.color->r, 53);
    expectEqual("StyleAdapter shell selected nav foreground", shell.selectedNavItem.foreground->r, 255);

    const auto legacyNav = oneui::buttonStyleOverrideFromStyleSheet(sheet, oneui::StyleNode{"button", {"legacy-nav"}, oneui::StyleStateNone});
    expectEqual("StyleAdapter selected also resolves selected class background", legacyNav.selected->background->r, 58);
    expectEqual("StyleAdapter selected also resolves selected class foreground", legacyNav.selected->foreground->r, 244);
    expectEqual("StyleAdapter synthesized selected class does not affect focus",
        legacyNav.focusVisible->background.has_value() ? 1 : 0, 0);
    const auto authoredSelected = oneui::buttonStyleOverrideFromStyleSheet(
        sheet, {"button", {"legacy-nav", "selected"}, oneui::StyleStateNone});
    expectEqual("StyleAdapter preserves authored selected class for later states",
        authoredSelected.focusVisible->background->r, 58);

    const auto hoveredButtonBox = oneui::buttonStyleBoxFromStyleSheet(sheet, oneui::StyleNode{"button", {"button"}, oneui::StyleStateNone}, oneui::StyleStateHover);
    expectEqual("StyleAdapter button style box helper resolves hover", hoveredButtonBox.background.color->r, 52);

    const auto focusedInputBox = oneui::textFieldStyleBoxFromStyleSheet(sheet, oneui::StyleNode{"input", {"input"}, oneui::StyleStateNone}, oneui::StyleStateFocus);
    expectEqual("StyleAdapter input style box helper resolves focus", focusedInputBox.borderColor->r, 74);
}

void testTextInputBridgeComputesHostEditorGeometryAndStates() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool ok = sheet.addRulesFromCss(R"css(
        .input {
            background: #101116;
            border-color: #2a2d38;
            content-inset: 4px 12px;
            border-radius: 8px;
        }

        .input:focus {
            border-color: #4a79e6;
        }

        .input:read-only {
            background: #20222a;
        }
    )css", &error);
    expectEqual("TextInputBridge CSS parse succeeds", ok ? 1 : 0, 1);

    oneui::TextInputBridgeConfig config;
    config.focused = true;
    config.revealNativeEditor = true;
    config.leadingReservedWidth = 20.0f;
    const auto layout = oneui::computeTextInputBridgeLayout(sheet, oneui::Rect{10.0f, 20.0f, 240.0f, 42.0f}, config);
    expectEqual("TextInputBridge focused border", layout.frameStyle.borderColor->r, 74);
    expectNear("TextInputBridge content reserves leading width", layout.contentRect.x, 42.0f);
    expectNear("TextInputBridge editor max height", layout.editorRect.height, 20.0f);
    expectEqual("TextInputBridge focused shows native editor", layout.showNativeEditor ? 1 : 0, 1);

    config.readOnly = true;
    const auto readOnlyLayout = oneui::computeTextInputBridgeLayout(sheet, oneui::Rect{10.0f, 20.0f, 240.0f, 42.0f}, config);
    expectEqual("TextInputBridge read-only background", readOnlyLayout.frameStyle.background.color->r, 32);
    expectEqual("TextInputBridge read-only hides native editor", readOnlyLayout.showNativeEditor ? 1 : 0, 0);
}

void testTitleBarBridgeComputesChromeGeometryAndStates() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool ok = sheet.addRulesFromCss(R"css(
        .titlebar {
            background: #121117;
            border-color: #24212a;
        }

        .logo {
            background: #2b2930;
            border-radius: 10px;
        }

        .chrome-button {
            background: #00000000;
            border-radius: 5px;
        }

        .chrome-button:hover {
            background: #28252e;
        }

        .chrome-button.close:hover {
            background: #e5485b;
        }
    )css", &error);
    expectEqual("TitleBarBridge CSS parse succeeds", ok ? 1 : 0, 1);

    oneui::TitleBarBridgeConfig config;
    config.chrome = oneui::computeProductWindowChromeLayout(oneui::Size{980.0f, 720.0f});
    config.hoveredButton = oneui::TitleBarButtonId::Close;
    config.maximized = true;

    const auto layout = oneui::computeTitleBarBridgeLayout(sheet, config);
    expectEqual("TitleBarBridge titlebar background", layout.titleBarStyle.background.color->r, 18);
    expectNear("TitleBarBridge logo x", layout.logo.x, config.chrome.caption.x + 6.0f);
    expectEqual("TitleBarBridge maximize uses restore icon", static_cast<int>(layout.buttons[1].symbol), static_cast<int>(oneui::IconSymbol::Restore));
    expectEqual("TitleBarBridge close hover background", layout.buttons[2].style.background.color->r, 229);
    expectEqual("TitleBarBridge hit close", static_cast<int>(oneui::hitTestTitleBarButton(layout, oneui::Point{layout.buttons[2].frame.x + 1.0f, layout.buttons[2].frame.y + 1.0f})), static_cast<int>(oneui::TitleBarButtonId::Close));
    expectEqual("TitleBarBridge hit empty", static_cast<int>(oneui::hitTestTitleBarButton(layout, oneui::Point{20.0f, 20.0f})), static_cast<int>(oneui::TitleBarButtonId::None));
}

void testSidebarNavBridgeComputesItemGeometryAndStates() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool ok = sheet.addRulesFromCss(R"css(
        .nav-item {
            background: #00000000;
            color: #caced6;
            border-radius: 5px;
        }

        .nav-item:hover {
            background: #2b2930;
        }

        .nav-item.selected {
            background: #38343d;
            color: #ff2f69;
        }
    )css", &error);
    expectEqual("SidebarNavBridge CSS parse succeeds", ok ? 1 : 0, 1);

    oneui::SidebarNavItemBridgeConfig config;
    config.frame = oneui::Rect{20.0f, 80.0f, 152.0f, 38.0f};
    config.icon = oneui::Rect{28.0f, 92.0f, 14.0f, 14.0f};
    config.symbol = oneui::IconSymbol::RemoteAssist;
    config.selected = true;

    const auto layout = oneui::computeSidebarNavItemBridgeLayout(sheet, config);
    expectEqual("SidebarNavBridge selected background", layout.style.background.color->r, 56);
    expectEqual("SidebarNavBridge selected foreground", layout.foreground.r, 255);
    expectNear("SidebarNavBridge label x", layout.label.x, 59.0f);
    expectEqual("SidebarNavBridge hit inside", oneui::hitTestSidebarNavItem(layout, oneui::Point{21.0f, 81.0f}) ? 1 : 0, 1);
    expectEqual("SidebarNavBridge hit outside", oneui::hitTestSidebarNavItem(layout, oneui::Point{5.0f, 5.0f}) ? 1 : 0, 0);

    config.selected = false;
    config.hovered = true;
    const auto hovered = oneui::computeSidebarNavItemBridgeLayout(sheet, config);
    expectEqual("SidebarNavBridge hover background", hovered.style.background.color->r, 43);
    expectEqual("SidebarNavBridge hover foreground", hovered.foreground.r, 202);
}

void testButtonBridgeComputesButtonGeometryAndStates() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool ok = sheet.addRulesFromCss(R"css(
        .button {
            background: #2b2930;
            color: #ffffff;
            border-color: #49454f;
            content-inset: 2px 10px;
            border-radius: 6px;
        }

        .button.primary {
            background: #2f66d8;
        }

        .button.primary:hover {
            background: #4478ec;
        }

        .button:disabled {
            background: #211f26;
            color: #9297a4;
        }
    )css", &error);
    expectEqual("ButtonBridge CSS parse succeeds", ok ? 1 : 0, 1);

    oneui::ButtonBridgeConfig config;
    config.frame = oneui::Rect{10.0f, 20.0f, 190.0f, 42.0f};
    config.node = oneui::StyleNode{"button", {"button", "primary"}, oneui::StyleStateNone};
    config.hovered = true;
    const auto layout = oneui::computeButtonBridgeLayout(sheet, config);
    expectEqual("ButtonBridge hover primary background", layout.style.background.color->r, 68);
    expectEqual("ButtonBridge foreground from CSS", layout.foreground.r, 255);
    expectNear("ButtonBridge content inset x", layout.content.x, 20.0f);
    expectEqual("ButtonBridge hit inside", oneui::hitTestButtonBridge(layout, oneui::Point{11.0f, 21.0f}) ? 1 : 0, 1);

    config.hovered = false;
    config.disabled = true;
    const auto disabled = oneui::computeButtonBridgeLayout(sheet, config);
    expectEqual("ButtonBridge disabled background", disabled.style.background.color->r, 33);
    expectEqual("ButtonBridge disabled foreground", disabled.foreground.r, 146);
}

void testStyleBoxPainterDrawsShadowFillBorderAndInset() {
    RecordingCanvas canvas;
    oneui::StyleBox box;
    box.background.color = oneui::Color{18, 18, 23};
    box.borderColor = oneui::Color{42, 45, 56};
    box.borderWidth = 1.0f;
    box.outlineColor = oneui::Color{31, 84, 218, 70};
    box.outlineWidth = 2.0f;
    box.outlineOffset = 1.0f;
    box.content.backgroundColor = oneui::Color{23, 24, 30};
    box.opacity = 0.5f;
    box.content.inset = oneui::Insets{8.0f, 10.0f};
    box.content.radius = 4.0f;
    box.radius = 8.0f;
    box.shadows.push_back(oneui::StyleShadow{oneui::Color{0, 0, 0, 120}, oneui::Point{0.0f, 8.0f}, 20.0f, 0.0f, false});
    box.shadows.push_back(oneui::StyleShadow{oneui::Color{255, 255, 255, 18}, oneui::Point{}, 1.0f, 0.0f, true});

    oneui::paintStyleBox(canvas, oneui::Rect{10.0f, 12.0f, 100.0f, 40.0f}, box);

    expectEqual("StyleBox painter emits outer shadow", static_cast<int>(canvas.boxShadows.size()), 1);
    expectEqual("StyleBox painter emits shell and content fills", static_cast<int>(canvas.fillRects.size()), 2);
    expectEqual("StyleBox painter emits border and outline strokes", static_cast<int>(canvas.strokeRects.size()), 2);
    expectEqual("StyleBox painter emits a real inset shadow", static_cast<int>(canvas.insetShadows.size()), 1);
    expectEqual("StyleBox painter fill alpha applies opacity", canvas.fillRects.front().color.a, 127);
    expectEqual("StyleBox painter content inset x", static_cast<int>(canvas.fillRects.back().rect.x), 20);
    expectEqual("StyleBox painter outline expands", static_cast<int>(canvas.strokeRects.back().rect.x), 8);
}

void testStyleBoxTransitionInterpolatesCommonVisualProperties() {
    oneui::StyleBox from;
    from.background.color = oneui::Color{0, 0, 0, 255};
    from.foreground = oneui::Color{20, 20, 20, 255};
    from.borderColor = oneui::Color{40, 40, 40, 255};
    from.opacity = 1.0f;

    oneui::StyleBox target;
    target.background.color = oneui::Color{100, 100, 100, 255};
    target.foreground = oneui::Color{120, 120, 120, 255};
    target.borderColor = oneui::Color{140, 140, 140, 255};
    target.opacity = 0.5f;
    target.transitionDurationMs = 100.0;
    target.transitionEasing = oneui::EasingCurve::Linear;

    oneui::StyleBoxTransition transition;
    transition.animateTo(from, target, 0.0);
    expectEqual("StyleBoxTransition initializes", transition.initialized() ? 1 : 0, 1);
    expectEqual("StyleBoxTransition starts running", transition.running() ? 1 : 0, 1);
    expectEqual("StyleBoxTransition ticks mid frame", transition.tick(50.0) ? 1 : 0, 1);

    const oneui::StyleBox mid = transition.applyTo(target);
    expectEqual("StyleBoxTransition interpolates background", mid.background.color->r, 50);
    expectEqual("StyleBoxTransition interpolates foreground", mid.foreground->r, 70);
    expectEqual("StyleBoxTransition interpolates border", mid.borderColor->r, 90);
    expectEqual("StyleBoxTransition interpolates opacity", static_cast<int>(mid.opacity.value_or(0.0f) * 100.0f), 75);

    transition.tick(100.0);
    const oneui::StyleBox done = transition.applyTo(target);
    expectEqual("StyleBoxTransition finishes", transition.running() ? 1 : 0, 0);
    expectEqual("StyleBoxTransition final background", done.background.color->r, 100);
    expectEqual("StyleBoxTransition final opacity", static_cast<int>(done.opacity.value_or(0.0f) * 100.0f), 50);
}

void testCardCanPaintStyleBox() {
    oneui::Card card;
    card.setFrame(oneui::Rect{10.0f, 20.0f, 120.0f, 64.0f});

    oneui::StyleBox style;
    style.background.color = oneui::Color{18, 19, 24};
    style.borderColor = oneui::Color{48, 52, 64};
    style.borderWidth = 2.0f;
    style.radius = 9.0f;
    style.shadows.push_back(oneui::StyleShadow{oneui::Color{0, 0, 0, 90}, oneui::Point{0.0f, 10.0f}, 24.0f, 0.0f, false});
    style.shadows.push_back(oneui::StyleShadow{oneui::Color{255, 255, 255, 24}, oneui::Point{}, 1.0f, 0.0f, true});
    card.setStyleBox(style);

    RecordingCanvas canvas;
    card.paint(canvas);

    expectEqual("Card style box draws one outer shadow", static_cast<int>(canvas.boxShadows.size()), 1);
    expectEqual("Card style box background", countFillRectsWithColor(canvas, oneui::Color{18, 19, 24}), 1);
    expectEqual("Card style box border", countStrokeRectsWithColor(canvas, oneui::Color{48, 52, 64}), 1);
    expectEqual("Card style box inset shadow", static_cast<int>(canvas.insetShadows.size()), 1);

    card.clearStyleBox();
    RecordingCanvas defaultCanvas;
    card.paint(defaultCanvas);
    expectEqual("Card clear style box restores default background", countFillRectsWithColor(defaultCanvas, oneui::Color{255, 255, 255}), 1);
}

void testToastPaintsAndDispatchesActions() {
    oneui::Toast toast(L"Notice", L"Reusable toast message");
    toast.setFrame(oneui::Rect{0.0f, 0.0f, 320.0f, 88.0f});
    toast.setPrimaryAction(L"Use now");
    toast.setSecondaryAction(L"Close");
    toast.setIconSymbol(oneui::IconSymbol::Sparkle);

    oneui::StyleSheet sheet;
    std::string error;
    sheet.addRulesFromCss(R"css(
        .toast {
            background: #303039;
            border-color: #51515d;
            border-width: 1px;
            border-radius: 8px;
            color: #ffffff;
            padding: 14px 16px 14px 16px;
            box-shadow: 0px 10px 24px 0px #00000060;
        }
        .toast-action {
            background: #101018;
            border-color: #444450;
            border-width: 1px;
            border-radius: 6px;
            color: #eeeeff;
        }
        .toast-action.primary {
            background: #2f66d8;
            border-color: #2f66d8;
        }
        .toast-action.primary:active {
            background: #244fb0;
            border-color: #244fb0;
        }
      )css", &error);
    toast.setStyleSheet(std::make_shared<oneui::StyleSheet>(sheet), oneui::StyleNode{"toast", {"toast"}, oneui::StyleStateNone});

    RecordingCanvas canvas;
    toast.paint(canvas);

    expectEqual("Toast paints configured shadow", static_cast<int>(canvas.boxShadows.size()), 1);
    expectEqual("Toast paints CSS primary action background", countFillRectsWithColor(canvas, oneui::Color{47, 102, 216}), 1);
    expectEqual("Toast paints CSS secondary action background", countFillRectsWithColor(canvas, oneui::Color{16, 16, 24}), 1);
    expectEqual("Toast paints title and message text", static_cast<int>(canvas.texts.size()) >= 2 ? 1 : 0, 1);

    int primaryClicks = 0;
    int closeClicks = 0;
    toast.setOnPrimaryAction([&] {
        ++primaryClicks;
    });
    toast.setOnSecondaryAction([&] {
        ++closeClicks;
    });

    toast.onMouseDown(oneui::MouseEvent{oneui::Point{270.0f, 44.0f}});
    RecordingCanvas activeCanvas;
    toast.paint(activeCanvas);
    expectEqual("Toast active action style comes from CSS", countFillRectsWithColor(activeCanvas, oneui::Color{36, 79, 176}), 1);
    toast.onMouseUp(oneui::MouseEvent{oneui::Point{270.0f, 44.0f}});
    expectEqual("Toast primary action click", primaryClicks, 1);
    expectEqual("Toast secondary action untouched", closeClicks, 0);

    toast.onMouseDown(oneui::MouseEvent{oneui::Point{200.0f, 44.0f}});
    toast.onMouseUp(oneui::MouseEvent{oneui::Point{200.0f, 44.0f}});
    expectEqual("Toast secondary action click", closeClicks, 1);
}

void testToastMissingGlobalRuleRetainsOpaqueSurfaceAndReadableMessage() {
    oneui::Toast toast(L"诊断完成", L"本机服务与平台连接检查已结束");
    toast.setFrame(oneui::Rect{0.0f, 0.0f, 420.0f, 76.0f});
    auto sheet = std::make_shared<oneui::StyleSheet>();
    std::string error;
    sheet->addRulesFromCss("button { color: #454c59; }", &error);
    toast.setStyleSheet(sheet, oneui::StyleNode{"toast", {"client-toast"}, oneui::StyleStateNone});
    RecordingCanvas fallback;
    toast.paint(fallback);
    expectEqual("Toast missing rule keeps opaque fallback", countFillRectsWithColor(fallback, oneui::Color{43,43,49}), 1);
    expectTrue("Toast ignores unrelated button foreground for message", fallback.texts.size() >= 2 && fallback.texts[1].color.r > 150);
    sheet->addRulesFromCss("toast.client-toast { background: #ffffff; color: #172338; } .client-toast.toast-message { color: #536279; }", &error);
    RecordingCanvas themed;
    toast.paint(themed);
    expectEqual("Toast light theme has opaque white surface", countFillRectsWithColor(themed,oneui::Color{255,255,255}),1);
    expectTrue("Toast preserves message content", themed.texts.size() >= 2);
    if (themed.texts.size() >= 2) {
        expectTrue("Toast message uses selected theme foreground", themed.texts[1].color.r == 83 && themed.texts[1].color.g == 98 && themed.texts[1].color.b == 121);
        expectTrue("Toast title reserves close affordance", themed.texts[0].rect.x + themed.texts[0].rect.width <= 374.0f);
        expectTrue("Toast message reserves close affordance", themed.texts[1].rect.x + themed.texts[1].rect.width <= 374.0f);
    }
    int closed = 0;
    toast.setOnClose([&] { ++closed; });
    expectTrue("Toast Escape handles dismissal", toast.onKeyDown(oneui::KeyEvent{oneui::Key::Escape}));
    expectEqual("Toast Escape closes once", closed, 1);
}

void testStatusStripActionStyleComesFromCss() {
    oneui::StatusStrip strip(L"Status", L"Reusable status text");
    strip.setFrame(oneui::Rect{0.0f, 0.0f, 360.0f, 62.0f});
    strip.setPrimaryAction(L"Copy");
    strip.setSecondaryAction(L"Details");

    oneui::StyleSheet sheet;
    std::string error;
    sheet.addRulesFromCss(R"css(
        .status-strip {
            background: #202028;
            border-color: #4a4a56;
            border-width: 1px;
            border-radius: 7px;
            color: #f4f5fa;
            padding: 12px 18px 12px 18px;
        }
        .status-strip-action {
            background: #15151b;
            border-color: #393946;
            border-width: 1px;
            border-radius: 6px;
            color: #dde0ea;
        }
        .status-strip-action:hover {
            background: #292932;
            border-color: #535362;
        }
        .status-strip-action.link {
            background: #00000000;
            border-width: 0px;
            color: #3158d4;
        }
    )css", &error);
    strip.setStyleSheet(std::make_shared<oneui::StyleSheet>(sheet), oneui::StyleNode{"status-strip", {"status-strip"}, oneui::StyleStateNone});

    RecordingCanvas canvas;
    strip.paint(canvas);
    expectEqual("StatusStrip action background comes from CSS", countFillRectsWithColor(canvas, oneui::Color{21, 21, 27}), 2);

    strip.onMouseMove(oneui::MouseEvent{oneui::Point{260.0f, 26.0f}});
    RecordingCanvas hoverCanvas;
    strip.paint(hoverCanvas);
    expectEqual("StatusStrip hover action background comes from CSS", countFillRectsWithColor(hoverCanvas, oneui::Color{41, 41, 50}), 1);

    strip.onMouseMove(oneui::MouseEvent{oneui::Point{-1.0f, -1.0f}});
    strip.setPrimaryActionPresentation(oneui::StatusStripActionPresentation::Link);
    strip.setPrimaryActionTrailingIcon(oneui::IconSymbol::ChevronRight);
    RecordingCanvas linkCanvas;
    strip.paint(linkCanvas);
    expectEqual("StatusStrip link action removes button surface", countFillRectsWithColor(linkCanvas, oneui::Color{21, 21, 27}), 1);
    expectTrue("StatusStrip link action paints trailing icon", !linkCanvas.lines.empty());
}

void testStateViewPaintsSemanticContentAndDispatchesAction() {
    oneui::StateView state(L"No hosts yet", L"Create a host or import an existing connection.");
    state.setFrame(oneui::Rect{0.0f, 0.0f, 400.0f, 220.0f});
    state.setAction(L"Create host");

    int actionClicks = 0;
    state.setOnAction([&] {
        ++actionClicks;
    });

    oneui::StyleSheet sheet;
    std::string error;
    sheet.addRulesFromCss(R"css(
        .content-state {
            background: #171821;
            color: #f2f3f8;
            padding: 24px;
        }
        .state-view-action {
            background: #5146d9;
            border-color: #6e64ef;
            border-width: 1px;
            border-radius: 6px;
            color: #ffffff;
        }
        .state-view-action:hover {
            background: #665be8;
        }
    )css", &error);
    state.setStyleSheet(
        std::make_shared<oneui::StyleSheet>(sheet),
        oneui::StyleNode{"state-view", {"content-state"}, oneui::StyleStateNone});

    RecordingCanvas canvas;
    state.paint(canvas);
    expectEqual("StateView paints semantic title", countTextsWithText(canvas, L"No hosts yet"), 1);
    expectEqual("StateView paints semantic message", countTextsWithText(canvas, L"Create a host or import an existing connection."), 1);
    expectEqual("StateView paints CSS action background", countFillRectsWithColor(canvas, oneui::Color{81, 70, 217}), 1);

    state.onMouseMove(oneui::MouseEvent{oneui::Point{200.0f, 178.0f}});
    RecordingCanvas hoverCanvas;
    state.paint(hoverCanvas);
    expectEqual("StateView hover action background comes from CSS", countFillRectsWithColor(hoverCanvas, oneui::Color{102, 91, 232}), 1);
    state.onMouseDown(oneui::MouseEvent{oneui::Point{200.0f, 178.0f}});
    state.onMouseUp(oneui::MouseEvent{oneui::Point{200.0f, 178.0f}});
    expectEqual("StateView action click", actionClicks, 1);

    oneui::StateView positioned(L"No devices", L"Connect another computer.");
    positioned.setFrame(oneui::Rect{0.0f, 0.0f, 400.0f, 400.0f});
    positioned.setAction(L"Refresh");
    positioned.setIconSize(oneui::Size{96.0f, 64.0f});
    positioned.setContentOffsetY(-40.0f);
    RecordingCanvas positionedCanvas;
    positioned.paint(positionedCanvas);
    const auto positionedTitle = std::find_if(positionedCanvas.texts.begin(), positionedCanvas.texts.end(), [](const DrawTextCall& call) {
        return call.text == L"No devices";
    });
    expectEqual("StateView positioned title paints", positionedTitle != positionedCanvas.texts.end() ? 1 : 0, 1);
    if (positionedTitle != positionedCanvas.texts.end()) {
        expectNear("StateView content offset and icon size affect layout", positionedTitle->rect.y, 138.0f);
    }
}

void testStateViewCompactRecoveryAndKeyboard() {
    for (const float height : {48.0f, 80.0f, 120.0f, 180.0f}) {
        oneui::StateView state(L"Unavailable", L"Check the connection and retry.");
        state.setFrame(oneui::Rect{10, 20, 220, height});
        state.setAction(L"Retry");
        int calls = 0;
        state.setOnAction([&] { ++calls; });
        RecordingCanvas canvas;
        state.paint(canvas);
        const auto action=std::find_if(canvas.texts.begin(),canvas.texts.end(),[](const DrawTextCall& text){return text.text==L"Retry";});
        expectEqual("Compact state retains recovery action", action!=canvas.texts.end()?1:0, 1);
        if(action!=canvas.texts.end()) {
            expectEqual("Compact recovery stays within viewport", action->rect.y>=20 && action->rect.y+action->rect.height<=20+height ? 1:0, 1);
            const oneui::Point point{action->rect.x+action->rect.width/2, action->rect.y+action->rect.height/2};
            state.onMouseDown(oneui::MouseEvent{point});state.onMouseUp(oneui::MouseEvent{point});
            expectEqual("Compact recovery is clickable",calls,1);
        }
        state.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
        state.onKeyDown(oneui::KeyEvent{oneui::Key::Space});
        expectEqual("State recovery supports Enter and Space",calls,3);
        state.setDisabled(true);
        state.onKeyDown(oneui::KeyEvent{oneui::Key::Enter});
        expectEqual("Disabled recovery does not dispatch",calls,3);
    }
}

void testCardLaysOutContentWithPadding() {
    oneui::Card card;
    card.setFrame(oneui::Rect{10.0f, 20.0f, 200.0f, 80.0f});
    card.setPadding(oneui::Insets{6.0f, 8.0f, 10.0f, 12.0f});

    auto child = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 0.0f});
    card.setContent(child);

    RecordingCanvas canvas;
    card.paint(canvas);

    const auto frame = child->frame();
    expectEqual("Card padded child x", static_cast<int>(frame.x), 22);
    expectEqual("Card padded child y", static_cast<int>(frame.y), 26);
    expectEqual("Card padded child width", static_cast<int>(frame.width), 180);
    expectEqual("Card padded child height", static_cast<int>(frame.height), 64);
}

void testIconPrimitivesProvideReusableNativeShapes() {
    const auto search = oneui::buildIconPrimitives(
        oneui::IconSymbol::Search,
        oneui::Rect{0.0f, 0.0f, 16.0f, 16.0f},
        oneui::Color{220, 224, 234});
    expectEqual("Icon search primitive count", static_cast<int>(search.size()), 2);
    expectEqual("Icon search circle kind", static_cast<int>(search.front().kind), static_cast<int>(oneui::IconPrimitiveKind::Circle));

    const auto brand = oneui::buildIconPrimitives(
        oneui::IconSymbol::BrandBloom,
        oneui::Rect{0.0f, 0.0f, 24.0f, 24.0f},
        oneui::Color{255, 255, 255},
        oneui::Color{255, 47, 105});
    expectEqual("Icon brand bloom has petals", static_cast<int>(brand.size()), 6);
    expectEqual("Icon brand background filled", brand.front().filled ? 1 : 0, 1);

    const auto monitor = oneui::buildIconPrimitives(
        oneui::IconSymbol::Monitor,
        oneui::Rect{0.0f, 0.0f, 24.0f, 18.0f},
        oneui::Color{209, 218, 255, 92});
    expectEqual("Icon primitive preserves alpha", monitor.front().color.a, 92);

    const auto radio = oneui::buildIconPrimitives(
        oneui::IconSymbol::RadioOn,
        oneui::Rect{0.0f, 0.0f, 16.0f, 16.0f},
        oneui::Color{120, 128, 144},
        oneui::Color{80, 145, 255});
    expectEqual("Icon radio on emits ring and dot", static_cast<int>(radio.size()), 2);
    expectEqual("Icon radio dot filled", radio.back().filled ? 1 : 0, 1);

    const auto toggle = oneui::buildIconPrimitives(
        oneui::IconSymbol::ToggleOn,
        oneui::Rect{0.0f, 0.0f, 42.0f, 22.0f},
        oneui::Color{255, 255, 255},
        oneui::Color{80, 145, 255});
    expectEqual("Icon toggle emits track and knob", static_cast<int>(toggle.size()), 2);
    expectEqual("Icon toggle track filled", toggle.front().filled ? 1 : 0, 1);

    const auto copy = oneui::buildIconPrimitives(
        oneui::IconSymbol::Copy,
        oneui::Rect{0.0f, 0.0f, 16.0f, 16.0f},
        oneui::Color{160, 168, 184});
    expectEqual("Icon copy emits two sheets", static_cast<int>(copy.size()), 2);

    const auto terminal = oneui::buildIconPrimitives(
        oneui::IconSymbol::Terminal,
        oneui::Rect{0.0f, 0.0f, 24.0f, 24.0f},
        oneui::Color{209, 218, 255});
    expectEqual("Icon terminal emits frame prompt and baseline", static_cast<int>(terminal.size()), 3);
    expectEqual("Icon terminal starts with rounded frame", static_cast<int>(terminal.front().kind), static_cast<int>(oneui::IconPrimitiveKind::RoundRect));

    const auto grid = oneui::buildIconPrimitives(
        oneui::IconSymbol::LayoutGrid,
        oneui::Rect{0.0f, 0.0f, 16.0f, 16.0f},
        oneui::Color{209, 218, 255});
    expectEqual("Icon grid emits four cells", static_cast<int>(grid.size()), 4);

    const auto edit = oneui::buildIconPrimitives(
        oneui::IconSymbol::Edit,
        oneui::Rect{0.0f, 0.0f, 16.0f, 16.0f},
        oneui::Color{209, 218, 255});
    expectEqual("Icon edit emits pencil and baseline", static_cast<int>(edit.size()), 3);

    const auto trash = oneui::buildIconPrimitives(
        oneui::IconSymbol::Trash,
        oneui::Rect{0.0f, 0.0f, 16.0f, 16.0f},
        oneui::Color{209, 218, 255});
    expectEqual("Icon trash emits bin structure", static_cast<int>(trash.size()), 5);
}

void testIconViewPaintsRegistryPrimitives() {
    oneui::IconView icon(oneui::IconSymbol::BrandBloom);
    icon.setFrame(oneui::Rect{0.0f, 0.0f, 24.0f, 24.0f});
    icon.setColor(oneui::Color{255, 255, 255});
    icon.setAccent(oneui::Color{255, 47, 105});

    RecordingCanvas canvas;
    icon.paint(canvas);

    expectEqual("IconView brand paints filled circles", static_cast<int>(canvas.fillEllipses.size()), 6);
    expectEqual("IconView accent alpha", canvas.fillEllipses.front().color.a, 255);
}

void testIconViewGlyphSizeStaysCentredInStretchedFrame() {
    oneui::IconView icon(oneui::IconSymbol::BrandBloom);
    icon.setFrame(oneui::Rect{10.0f, 20.0f, 40.0f, 30.0f});
    RecordingCanvas stretched;
    icon.paint(stretched);
    float widest = 0.0f;
    for (const auto& call : stretched.fillEllipses) widest = std::max(widest, call.rect.x + call.rect.width - 10.0f);
    expectTrue("IconView without glyph size scales with its frame", widest > 20.0f);

    icon.setGlyphSize(14.0f);
    RecordingCanvas sized;
    icon.paint(sized);
    bool inside = !sized.fillEllipses.empty();
    for (const auto& call : sized.fillEllipses) {
        inside = inside && call.rect.x >= 23.0f - 0.01f && call.rect.y >= 28.0f - 0.01f &&
                 call.rect.x + call.rect.width <= 37.0f + 0.01f && call.rect.y + call.rect.height <= 42.0f + 0.01f;
    }
    expectTrue("IconView glyph size paints a centred square inside a larger frame", inside);
    icon.setGlyphSize(std::nullopt);
    expectTrue("IconView glyph size can be cleared", !icon.glyphSize().has_value());
}

void testButtonSupportsLeadingContentAndTrailingMetadata() {
    oneui::Button button(L"default");
    button.setFrame(oneui::Rect{0.0f, 0.0f, 200.0f, 32.0f});
    button.setContentAlign(oneui::TextAlign::Left);
    button.setTrailingText(L"4");

    RecordingCanvas canvas;
    button.paint(canvas);

    expectEqual("Button trailing metadata paints both labels", static_cast<int>(canvas.texts.size()), 2);
    expectEqual("Button primary label stays left", static_cast<int>(canvas.texts[0].rect.x), 12);
    expectEqual("Button trailing metadata stays right", static_cast<int>(canvas.texts[1].rect.x), 181);
}

void testButtonIndependentIconSizeAndGap() {
    oneui::StyleSheet sheet;
    expectTrue("Button icon-size CSS parses",sheet.addRulesFromCss("button.exact {font-size:13px;icon-size:19px;gap:8px;padding:0px 7px;}"));
    oneui::Button button(L"Files");button.setFrame({0,0,100,32});
    button.setContentAlign(oneui::TextAlign::Left);button.setIcon(oneui::IconSymbol::OutlineWorkbenchFolder);
    button.setStyleOverride(oneui::buttonStyleOverrideFromStyleSheet(sheet,{"button",{"exact"},oneui::StyleStateNone}));
    RecordingCanvas canvas;button.paint(canvas);
    expectEqual("Explicit icon size keeps the label",countTextsWithText(canvas,L"Files"),1);
    if(!canvas.texts.empty()) {
        expectNear("Icon size does not inflate label font",canvas.texts.back().size,13);
        expectNear("Icon and label use independent gap",canvas.texts.back().rect.x,34);
    }
    const auto natural=button.naturalContentSize();
    expectTrue("Button intrinsic size includes explicit icon",natural.height>=19);
    int clicks=0;button.setOnClick([&](){++clicks;});
    button.onMouseDown({{96,16},oneui::MouseButton::Left});button.onMouseUp({{96,16},oneui::MouseButton::Left});
    expectEqual("Icon size preserves the full button hit target",clicks,1);
    button.setDisabled(true);button.onMouseDown({{96,16},oneui::MouseButton::Left});button.onMouseUp({{96,16},oneui::MouseButton::Left});
    expectEqual("Icon styling preserves disabled behavior",clicks,1);
}

void testButtonSupportsLeadingAndTrailingIcons() {
    oneui::Button button(L"Network");
    button.setFrame(oneui::Rect{0.0f, 0.0f, 220.0f, 40.0f});
    button.setContentAlign(oneui::TextAlign::Left);
    button.setIcon(oneui::IconSymbol::Globe);
    button.setTrailingIcon(oneui::IconSymbol::ChevronDown);

    RecordingCanvas canvas;
    button.paint(canvas);

    expectEqual("Button with two icons still paints one label", countTextsWithText(canvas, L"Network"), 1);
    expectTrue("Button with two icons paints icon primitives", !canvas.lines.empty() || !canvas.strokeEllipses.empty());

    button.clearTrailingIcon();
    RecordingCanvas withoutTrailing;
    button.paint(withoutTrailing);
    expectEqual("Button trailing icon can be cleared", countTextsWithText(withoutTrailing, L"Network"), 1);
}

void testWindowTitleBarPaintsAndDispatchesChromeActions() {
    oneui::WindowTitleBar titleBar(L"Remote");
    titleBar.setFrame(oneui::Rect{0.0f, 0.0f, 980.0f, 34.0f});
    int animationRequests = 0;
    titleBar.setAnimationScheduler([&]() {
        ++animationRequests;
    });

    int minimizeCount = 0;
    int maximizeCount = 0;
    int closeCount = 0;
    titleBar.setOnMinimize([&]() { ++minimizeCount; });
    titleBar.setOnMaximize([&]() { ++maximizeCount; });
    titleBar.setOnClose([&]() { ++closeCount; });

    RecordingCanvas canvas;
    titleBar.paint(canvas);

    expectEqual("WindowTitleBar paints title text", static_cast<int>(canvas.texts.empty() ? 0 : 1), 1);
    expectEqual("WindowTitleBar paints brand mark", static_cast<int>(canvas.fillEllipses.empty() ? 0 : 1), 1);

    titleBar.onMouseMove(oneui::MouseEvent{oneui::Point{960.0f, 17.0f}});
    expectEqual("WindowTitleBar hover requests animation", animationRequests > 0 ? 1 : 0, 1);
    expectEqual("WindowTitleBar hover animation ticking", titleBar.tickAnimations(0.0) ? 1 : 0, 1);
    titleBar.onMouseDown(oneui::MouseEvent{oneui::Point{960.0f, 17.0f}});
    titleBar.onMouseUp(oneui::MouseEvent{oneui::Point{960.0f, 17.0f}});

    expectEqual("WindowTitleBar close callback", closeCount, 1);
    expectEqual("WindowTitleBar minimize untouched", minimizeCount, 0);
    expectEqual("WindowTitleBar maximize untouched", maximizeCount, 0);
}

void testWindowTitleBarAccessoryReceivesLayoutAndPointerInput() {
    oneui::WindowTitleBar titleBar(L"Remote");
    titleBar.setFrame(oneui::Rect{0.0f, 0.0f, 900.0f, 36.0f});
    auto leading = std::make_shared<oneui::Panel>();
    leading->setPreferredSize(oneui::Size{286.0f, 30.0f});
    auto accessory = std::make_shared<oneui::Button>(L"Session");
    accessory->setTooltip(L"Active terminal session");
    int clicks = 0;
    accessory->setOnClick([&] {
        ++clicks;
    });
    titleBar.setLeading(leading);
    titleBar.setAccessory(accessory);

    RecordingCanvas canvas;
    titleBar.paint(canvas);
    const auto accessoryFrame = accessory->frame();
    expectNear("WindowTitleBar leading starts at standard inset", leading->frame().x, 16.0f);
    expectNear("WindowTitleBar leading keeps preferred width", leading->frame().width, 286.0f);
    expectEqual("WindowTitleBar custom leading suppresses built-in title", static_cast<int>(canvas.texts.size()), 1);
    expectEqual("WindowTitleBar accessory has usable width", accessoryFrame.width > 120.0f ? 1 : 0, 1);
    expectEqual("WindowTitleBar accessory is vertically inset", accessoryFrame.y > titleBar.frame().y ? 1 : 0, 1);

    const oneui::Point center{
        accessoryFrame.x + accessoryFrame.width * 0.5f,
        accessoryFrame.y + accessoryFrame.height * 0.5f};
    titleBar.onMouseDown(oneui::MouseEvent{center});
    titleBar.onMouseUp(oneui::MouseEvent{center});
    expectEqual("WindowTitleBar accessory receives click", clicks, 1);
    const auto* tooltip = titleBar.tooltipAt(center);
    expectWideEqual("WindowTitleBar accessory exposes tooltip", tooltip ? *tooltip : L"", L"Active terminal session");
}

void testNavItemPaintsSelectionAndDispatchesClick() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool ok = sheet.addRulesFromCss(R"css(
        .nav-item {
            background: #1f1f24;
            border-color: #1f1f24;
            border-width: 1px;
            border-radius: 5px;
            color: #dadbe1;
        }
        .nav-item.selected {
            background: #3b3843;
            border-color: #484451;
            color: #ff3870;
        }
    )css", &error);
    expectEqual("NavItem CSS parse succeeds", ok ? 1 : 0, 1);

    oneui::NavItem item(L"Remote Assist", oneui::IconSymbol::RemoteAssist);
    item.setFrame(oneui::Rect{0.0f, 0.0f, 160.0f, 38.0f});
    item.setSelected(true);
    item.setStyleSheet(std::make_shared<oneui::StyleSheet>(sheet));
    int clickCount = 0;
    item.setOnClick([&]() { ++clickCount; });

    RecordingCanvas canvas;
    item.paint(canvas);

    expectEqual("NavItem paints label", static_cast<int>(canvas.texts.empty() ? 0 : 1), 1);
    if (!canvas.texts.empty()) {
        expectEqual("NavItem selected text red", canvas.texts.front().color.r, 255);
    }

    item.onMouseDown(oneui::MouseEvent{oneui::Point{12.0f, 12.0f}});
    item.onMouseUp(oneui::MouseEvent{oneui::Point{12.0f, 12.0f}});
    expectEqual("NavItem click callback", clickCount, 1);
}

void testNavItemSupportsExplicitSelectionIndicatorColor() {
    oneui::NavItem item(L"Overview", oneui::IconSymbol::RemoteAssist);
    item.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 44.0f});
    item.setSelected(true);
    item.setSelectionIndicatorVisible(true);
    item.setSelectionIndicatorColor(oneui::Color{9, 105, 247});
    item.setContentInsets(15.0f, 54.0f);

    RecordingCanvas canvas;
    item.paint(canvas);

    expectEqual("NavItem explicit selection indicator paints blue", countFillRectsWithColor(canvas, oneui::Color{9, 105, 247}), 1);
    expectEqual("NavItem exposes selection indicator", item.selectionIndicatorVisible() ? 1 : 0, 1);
    expectEqual("NavItem stores explicit indicator color", item.selectionIndicatorColor().has_value() ? 1 : 0, 1);
}

void testNavItemHoverKeepsSemanticForegroundFallback() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool ok = sheet.addRulesFromCss(R"css(
        .nav-item {
            background: #1f1f24;
            border-color: #1f1f24;
            transition-duration: 120ms;
        }
        .nav-item:hover {
            background: #2b2b32;
            border-color: #41414a;
        }
    )css", &error);
    expectEqual("NavItem fallback hover CSS parse succeeds", ok ? 1 : 0, 1);

    oneui::NavItem item(L"Device", oneui::IconSymbol::Device);
    item.setFrame(oneui::Rect{0.0f, 0.0f, 160.0f, 38.0f});
    item.setStyleSheet(std::make_shared<oneui::StyleSheet>(sheet));
    item.onMouseMove(oneui::MouseEvent{oneui::Point{20.0f, 18.0f}});

    RecordingCanvas canvas;
    item.paint(canvas);

    expectEqual("NavItem hover fallback text visible", countTextsWithText(canvas, L"Device"), 1);
    if (!canvas.texts.empty()) {
        expectEqual("NavItem hover fallback text alpha", canvas.texts.front().color.a > 0 ? 1 : 0, 1);
    }
}

void testSwitchStyleSheetOverridePaintsCheckedState() {
    oneui::StyleSheet sheet;
    std::string error;
    const bool ok = sheet.addRulesFromCss(R"css(
        .local-switch {
            background: #41424a;
            content-background: #f2f4f8;
            border-color: #4a4b54;
            border-width: 1px;
            border-radius: 12px;
        }
        .local-switch:checked {
            background: #3d82ff;
            content-background: #ffffff;
            border-color: #5b98ff;
        }
    )css", &error);
    expectEqual("Switch CSS parse succeeds", ok ? 1 : 0, 1);

    oneui::Switch control;
    control.setFrame(oneui::Rect{0.0f, 0.0f, 54.0f, 28.0f});
    control.setChecked(true);
    control.setStyleOverride(oneui::switchStyleOverrideFromStyleSheet(sheet, oneui::StyleNode{"switch", {"local-switch"}, oneui::StyleStateNone}));

    RecordingCanvas canvas;
    control.paint(canvas);

    expectEqual("Switch checked track fill from CSS", canvas.fillRects.front().color.b, 255);
    expectEqual("Switch checked thumb fill from CSS", canvas.fillRects.back().color.r, 255);
    expectEqual("Switch checked border from CSS", canvas.strokeRects.front().color.g, 152);
}

void testTextFieldAffixIconsPaintAndOffsetText() {
    oneui::TextField field(L"Search");
    field.setText(L"http://127.0.0.1:8080");
    field.setPrefixIcon(oneui::IconSymbol::Search);
    field.setSuffixIcon(oneui::IconSymbol::ChevronDown);
    field.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 36.0f});

    RecordingCanvas canvas;
    field.paint(canvas);

    expectEqual("TextField affix icon uses canvas lines", static_cast<int>(canvas.lines.empty() ? 0 : 1), 1);
    expectEqual("TextField affix icon uses circle primitive", static_cast<int>(canvas.strokeEllipses.empty() ? 0 : 1), 1);
    if (!canvas.texts.empty()) {
        expectEqual("TextField affix offsets text", canvas.texts.front().rect.x > 24.0f ? 1 : 0, 1);
    }
}

void testSidebarNavItemsRemainVisibleAfterHoverSweep() {
    auto root = std::make_shared<oneui::Panel>();
    root->setFrame(oneui::Rect{0.0f, 0.0f, 980.0f, 720.0f});

    auto sidebar = std::make_shared<oneui::Panel>();
    sidebar->setPreferredSize(oneui::Size{184.0f, 0.0f});
    auto sidebarStack = std::make_shared<oneui::Stack>(oneui::StackDirection::Column);
    sidebarStack->setGap(10.0f);
    sidebarStack->setAlign(oneui::StackAlign::Stretch);
    sidebar->setContent(sidebarStack);

    auto brand = std::make_shared<oneui::Label>(L"Brand");
    brand->setPreferredSize(oneui::Size{0.0f, 54.0f});
    sidebarStack->add(brand);

    std::vector<std::shared_ptr<oneui::NavItem>> navItems;
    for (const auto& item : {
             std::make_pair(L"远程协助", true),
             std::make_pair(L"设备", false),
             std::make_pair(L"工具包", false),
             std::make_pair(L"贝锐", false)}) {
        auto nav = std::make_shared<oneui::NavItem>(item.first, oneui::IconSymbol::RemoteAssist);
        nav->setSelected(item.second);
        sidebarStack->add(nav);
        navItems.push_back(nav);
    }

    auto divider = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 1.0f});
    sidebarStack->add(divider);
    auto spacer = std::make_shared<oneui::Label>(L"");
    spacer->setPreferredSize(oneui::Size{0.0f, 0.0f});
    sidebarStack->add(spacer);
    auto settings = std::make_shared<oneui::NavItem>(L"设置", oneui::IconSymbol::Settings);
    sidebarStack->add(settings);

    auto shell = std::make_shared<oneui::AppShell>();
    shell->setFrame(oneui::Rect{0.0f, 0.0f, 980.0f, 720.0f});
    shell->setSidebarWidth(184.0f);
    shell->setSidebar(sidebar);
    shell->setContent(root);

    oneui::View view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 980.0f, 720.0f});
    int scheduledFrames = 0;
    view.setAnimationScheduler([&] {
        ++scheduledFrames;
    });
    view.add(shell);

    RecordingCanvas initialCanvas;
    view.paint(initialCanvas);
    expectEqual("Sidebar initial nav 1 text visible", countTextsWithText(initialCanvas, L"远程协助"), 1);
    expectEqual("Sidebar initial nav 2 text visible", countTextsWithText(initialCanvas, L"设备"), 1);
    expectEqual("Sidebar initial nav 3 text visible", countTextsWithText(initialCanvas, L"工具包"), 1);
    expectEqual("Sidebar initial nav 4 text visible", countTextsWithText(initialCanvas, L"贝锐"), 1);
    expectNear("Sidebar initial nav 1 height", navItems[0]->frame().height, 38.0f);
    expectNear("Sidebar initial nav 2 y", navItems[1]->frame().y, navItems[0]->frame().y + 48.0f);
    expectNear("Sidebar initial nav 4 y", navItems[3]->frame().y, navItems[2]->frame().y + 48.0f);

    for (const auto& point : {
             oneui::Point{60.0f, 130.0f},
             oneui::Point{60.0f, 178.0f},
             oneui::Point{60.0f, 226.0f},
             oneui::Point{60.0f, 274.0f},
             oneui::Point{60.0f, 660.0f} }) {
        view.onMouseMove(oneui::MouseEvent{point});
    }

    RecordingCanvas hoverCanvas;
    view.paint(hoverCanvas);
    expectEqual("Sidebar hover sweep keeps nav 1 text visible", countTextsWithText(hoverCanvas, L"远程协助"), 1);
    expectEqual("Sidebar hover sweep keeps nav 2 text visible", countTextsWithText(hoverCanvas, L"设备"), 1);
    expectEqual("Sidebar hover sweep keeps nav 3 text visible", countTextsWithText(hoverCanvas, L"工具包"), 1);
    expectEqual("Sidebar hover sweep keeps nav 4 text visible", countTextsWithText(hoverCanvas, L"贝锐"), 1);
    expectNear("Sidebar hover nav 1 height", navItems[0]->frame().height, 38.0f);
    expectNear("Sidebar hover nav 2 y", navItems[1]->frame().y, navItems[0]->frame().y + 48.0f);
    expectNear("Sidebar hover nav 4 y", navItems[3]->frame().y, navItems[2]->frame().y + 48.0f);
    expectEqual("Sidebar hover schedules animation frames", scheduledFrames > 0 ? 1 : 0, 1);
}

void testSplitViewRatioGapPaddingAndHiddenChild() {
    oneui::SplitView split;
    split.setFrame(oneui::Rect{0.0f, 0.0f, 210.0f, 100.0f});
    split.setPadding(oneui::Insets{5.0f});
    split.setGap(10.0f);
    split.setSplitRatio(0.25f);

    auto first = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 0.0f});
    auto second = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 0.0f});
    split.setFirst(first);
    split.setSecond(second);

    RecordingCanvas canvas;
    split.paint(canvas);

    expectRect("Split horizontal first frame", first->frame(), oneui::Rect{5.0f, 5.0f, 47.5f, 90.0f});
    expectRect("Split horizontal second frame", second->frame(), oneui::Rect{62.5f, 5.0f, 142.5f, 90.0f});

    split.setOrientation(oneui::SplitOrientation::Vertical);
    split.setSplitRatio(2.0f);
    split.paint(canvas);

    expectRect("Split vertical clamped first frame", first->frame(), oneui::Rect{5.0f, 5.0f, 200.0f, 80.0f});
    expectRect("Split vertical clamped second frame", second->frame(), oneui::Rect{5.0f, 95.0f, 200.0f, 0.0f});

    first->setVisible(false);
    split.paint(canvas);

    expectRect("Split hidden first keeps previous frame", first->frame(), oneui::Rect{5.0f, 5.0f, 200.0f, 80.0f});
    expectRect("Split second fills when first hidden", second->frame(), oneui::Rect{5.0f, 5.0f, 200.0f, 90.0f});
}

void testSplitViewResizableDividerHonorsMinimumExtents() {
    oneui::SplitView split;
    split.setFrame(oneui::Rect{0.0f, 0.0f, 210.0f, 100.0f});
    split.setPadding(oneui::Insets{5.0f});
    split.setGap(10.0f);
    split.setResizable(true);
    split.setMinimumPaneExtent(60.0f, 40.0f);

    auto first = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 0.0f});
    auto second = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 0.0f});
    split.setFirst(first);
    split.setSecond(second);

    int changeCount = 0;
    int commitCount = 0;
    float changedRatio = 0.0f;
    float committedRatio = 0.0f;
    split.setOnSplitRatioChanged([&](float ratio) {
        ++changeCount;
        changedRatio = ratio;
    });
    split.setOnSplitRatioCommitted([&](float ratio) {
        ++commitCount;
        committedRatio = ratio;
    });

    RecordingCanvas canvas;
    split.paint(canvas);
    expectEqual(
        "Split divider exposes horizontal resize cursor",
        split.cursor(oneui::Point{105.0f, 50.0f}) == oneui::CursorKind::ResizeHorizontal ? 1 : 0,
        1);
    expectEqual(
        "Split divider starts drag",
        split.onMouseDown(oneui::MouseEvent{oneui::Point{105.0f, 50.0f}, oneui::MouseButton::Left}) ? 1 : 0,
        1);
    split.onMouseMove(oneui::MouseEvent{oneui::Point{10.0f, 50.0f}, oneui::MouseButton::Left});
    split.paint(canvas);

    expectNear("Split drag clamps first minimum", first->frame().width, 60.0f);
    expectNear("Split drag preserves second extent", second->frame().width, 130.0f);
    expectEqual("Split drag reports one ratio change", changeCount, 1);
    expectNear("Split drag reports constrained ratio", changedRatio, 60.0f / 190.0f);
    expectEqual(
        "Split divider ends drag",
        split.onMouseUp(oneui::MouseEvent{oneui::Point{10.0f, 50.0f}, oneui::MouseButton::Left}) ? 1 : 0,
        1);
    expectEqual("Split drag commits once on mouse up", commitCount, 1);
    expectNear("Split drag commits final constrained ratio", committedRatio, 60.0f / 190.0f);

    split.paint(canvas);
    split.onMouseDown(oneui::MouseEvent{{70.0f, 50.0f}, oneui::MouseButton::Left});
    split.onMouseMove(oneui::MouseEvent{{85.0f, 50.0f}, oneui::MouseButton::Left});
    split.onMouseUp(oneui::MouseEvent{{124.0f, 50.0f}, oneui::MouseButton::Left});
    expectNear("Split commit uses release point after coalesced moves", committedRatio, 114.0f / 190.0f);
    expectEqual("Final release commits only once", commitCount, 2);

    split.setOrientation(oneui::SplitOrientation::Vertical);
    split.setSplitRatio(0.5f);
    split.paint(canvas);
    expectEqual(
        "Split divider exposes vertical resize cursor",
        split.cursor(oneui::Point{105.0f, 58.0f}) == oneui::CursorKind::ResizeVertical ? 1 : 0,
        1);
    expectEqual(
        "Split vertical divider starts drag before capture loss",
        split.onMouseDown(oneui::MouseEvent{oneui::Point{105.0f, 58.0f}, oneui::MouseButton::Left}) ? 1 : 0,
        1);
    split.setResizable(false);
    expectEqual("Split capture loss commits the visible ratio once", commitCount, 3);
}

void testSplitViewKeyboardCancellationAndDoubleClick() {
    auto split = std::make_shared<oneui::SplitView>();
    split->setFrame({0, 0, 805, 400});
    split->setGap(5);
    split->setMinimumPaneExtent(220, 220);
    split->setResizable(true);
    auto first = std::make_shared<oneui::Button>(L"First");
    auto second = std::make_shared<oneui::Button>(L"Second");
    split->setFirst(first);
    split->setSecond(second);
    oneui::View root;
    root.setFrame({0, 0, 805, 400});
    root.add(split);
    RecordingCanvas canvas;
    root.paint(canvas);
    int commits = 0;
    float observed = 0.5f;
    split->setOnSplitRatioChanged([&](float value) { observed = value; });
    split->setOnSplitRatioCommitted([&](float) { ++commits; });
    root.focusFirstLeaf();
    expectEqual("Split first pane receives focus first", first->focused(), true);
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Right});
    expectNear("Pane arrows cannot resize enclosing split", split->splitRatio(), 0.5f);
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Tab});
    auto divider = split->activeFocusChild();
    expectEqual("Tab exposes divider between panes", divider && divider.get() != first.get() && divider.get() != second.get(), true);
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Right});
    expectNear("Divider arrow step is 2.5 percent", split->splitRatio(), 0.525f);
    expectEqual("Keyboard resize commits once", commits, 1);
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Home});
    expectNear("Home respects first minimum", split->splitRatio(), 220.0f / 800.0f);
    root.onKeyDown(oneui::KeyEvent{oneui::Key::End});
    expectNear("End respects second minimum", split->splitRatio(), 580.0f / 800.0f);
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Tab});
    expectEqual("Tab leaves divider for second pane", second->focused(), true);
    split->setSplitRatio(0.5f);
    root.paint(canvas);
    root.onMouseDown({{402.5f, 100}});
    root.onMouseMove({{550, 100}});
    expectEqual("Drag previews changed ratio", split->splitRatio() > 0.6f, true);
    const int beforeCancel = commits;
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Escape});
    expectNear("Escape restores start ratio", split->splitRatio(), 0.5f);
    expectNear("Rollback notifies bound ratio", observed, 0.5f);
    root.onMouseUp({{550, 100}});
    expectEqual("Cancelled gesture cannot commit on release", commits, beforeCancel);
    split->setSplitRatio(0.65f);
    root.paint(canvas);
    oneui::MouseEvent doubleClick{{522.5f, 100}};
    doubleClick.clickCount = 2;
    root.onMouseDown(doubleClick);
    root.onMouseUp(doubleClick);
    expectNear("Double click equalizes", split->splitRatio(), 0.5f);
    expectEqual("Double click commits once", commits, beforeCancel + 1);
    split->setOrientation(oneui::SplitOrientation::Vertical);
    split->setMinimumPaneExtent(100, 100);
    root.paint(canvas);
    root.onMouseDown({{100, 200}});
    root.onMouseUp({{100, 200}});
    expectEqual("Pointer press on the divider keeps pane focus", second->focused(), true);
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Down});
    expectNear("Pane arrows after a divider press cannot resize", split->splitRatio(), 0.5f);
    oneui::KeyEvent back{oneui::Key::Tab};
    back.shift = true;
    root.onKeyDown(back);
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Down});
    expectNear("Vertical divider down increases first pane", split->splitRatio(), 0.525f);
    root.onKeyDown(oneui::KeyEvent{oneui::Key::Right});
    expectNear("Orthogonal arrow does not resize", split->splitRatio(), 0.525f);
    second->setVisible(false);
    root.paint(canvas);
    expectEqual("Single pane has no focusable divider", divider->isFocusable(), false);
    split.reset(); // root still owns it; a retained divider is safe after both owners release.
    root.clearChildren();
    expectEqual("Retained divider after parent disposal is inert", divider->onKeyDown(oneui::KeyEvent{oneui::Key::Down}), false);
}

void testScrollViewWheelClampsToContentBounds() {
    auto content = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 300.0f});
    oneui::ScrollView scroll;
    scroll.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 100.0f});
    scroll.setContent(content);
    scroll.setWheelStep(50.0f);

    scroll.onMouseWheel(oneui::MouseWheelEvent{oneui::Point{20.0f, 20.0f}, -1.0f});
    expectNear("ScrollView wheel waits for a sampled frame", scroll.scrollOffset(), 0.0f);
    scroll.tickAnimations(1.0e15);
    expectNear("ScrollView wheel down offset", scroll.scrollOffset(), 50.0f);
    expectRect("ScrollView content shifted after wheel", content->frame(), oneui::Rect{0.0f, -50.0f, 106.0f, 300.0f});

    scroll.onMouseWheel(oneui::MouseWheelEvent{oneui::Point{20.0f, 20.0f}, -10.0f});
    scroll.tickAnimations(1.0e15);
    expectNear("ScrollView clamps bottom", scroll.scrollOffset(), 200.0f);

    scroll.onMouseWheel(oneui::MouseWheelEvent{oneui::Point{20.0f, 20.0f}, 10.0f});
    scroll.tickAnimations(1.0e15);
    expectNear("ScrollView clamps top", scroll.scrollOffset(), 0.0f);

    scroll.setScrollbarStyle(oneui::Color{131, 144, 159, 96}, 7.0f);
    scroll.setScrollbarInset(0.0f);
    RecordingCanvas canvas;
    scroll.paint(canvas);
    expectNear("Edge scrollbar reserves only its thickness", content->frame().width, 113.0f);
    scroll.setScrollbarInset(5.0f);
    scroll.paint(canvas);
    expectNear("Restoring scrollbar inset reserves both margins", content->frame().width, 103.0f);
}

void testLabelStatusIndicatorFollowsContentAndReservesSpace() {
    oneui::Label label(L"Connected");
    label.setFrame({12, 20, 120, 22});
    const auto plainWidth = label.naturalTextSize().width;
    label.setColor({20, 180, 120});
    label.setStatusIndicator(10, 8);
    expectNear("Status label includes dot and gap in intrinsic width", label.naturalTextSize().width, plainWidth + 18);
    RecordingCanvas connected;
    label.paint(connected);
    expectEqual("Status label paints one geometric dot", static_cast<int>(connected.fillEllipses.size()), 1);
    expectNear("Status dot diameter is independent of font glyph", connected.fillEllipses.front().rect.width, 10);
    expectNear("Status dot is vertically centered", connected.fillEllipses.front().rect.y, 26);
    expectNear("Status text starts after dot and gap", connected.textBlocks.front().rect.x, 30);
    expectNear("Status text has remaining width", connected.textBlocks.front().rect.width, 102);
    oneui::TextStyleSpan failed;
    failed.start = 0; failed.end = 6; failed.foreground = {230, 60, 70};
    label.setRichText(L"Failed", {failed});
    RecordingCanvas error;
    label.paint(error);
    expectEqual("Status dot changes atomically with rich text color", error.fillEllipses.front().color.r, 230);
    label.setStatusIndicator(0, 8);
    RecordingCanvas plain;
    label.paint(plain);
    expectEqual("Ordinary labels have no status decoration", static_cast<int>(plain.fillEllipses.size()), 0);
    expectNear("Disabled indicator releases its inset", plain.textBlocks.front().rect.x, 12);
    label.setStatusIndicator(10, 8);
    label.setFrame({0, 0, 6, 5});
    RecordingCanvas narrow;
    label.paint(narrow);
    expectNear("Indicator stays inside tiny bounds", narrow.fillEllipses.front().rect.width, 5);
    expectEqual("No negative-width text draw", static_cast<int>(narrow.textBlocks.size()), 0);
}

void testLabelBoxPaddingBackgroundAndBorder() {
    // Declarative Text accepts a CSS box like other components.
    oneui::ui::syntax::css("Text.badge {padding:2px 8px;background-color:#123456;border-color:#abcdef;border-width:1px;border-radius:4px;}");
    oneui::Label label(L"UTF-8");
    const auto text = label.naturalTextSize();
    expectNear("Plain label natural width is its text", label.naturalSize().width, text.width);
    label.setPadding({2, 8, 2, 8});
    expectNear("Padding adds to natural width", label.naturalSize().width, text.width + 16);
    expectNear("Padding adds to natural height", label.naturalSize().height, text.height + 4);
    expectNear("Single-line measure includes padding", label.measure({500, 100}).width, text.width + 16);
    label.setBoxStyle({18, 52, 86}, {171, 205, 239}, 1, 4);
    label.setFrame({10, 20, 100, 24});
    RecordingCanvas canvas;
    label.paint(canvas);
    expectEqual("Box background painted once", static_cast<int>(canvas.fillRects.size()), 1);
    expectNear("Background covers the frame", canvas.fillRects.front().rect.width, 100);
    expectEqual("Border painted once", static_cast<int>(canvas.strokeRects.size()), 1);
    expectNear("Text starts after left padding", canvas.textBlocks.front().rect.x, 18);
    expectNear("Text width excludes horizontal padding", canvas.textBlocks.front().rect.width, 84);
    label.setTextWrapping(true);
    expectNear("Wrapped measure keeps padding inside available width", label.measure({60, 100}).width <= 60 ? 1 : 0, 1);
    oneui::Label plain(L"x");
    plain.setFrame({0, 0, 40, 20});
    RecordingCanvas none;
    plain.paint(none);
    expectEqual("Labels without a box paint no rectangles", static_cast<int>(none.fillRects.size() + none.strokeRects.size()), 0);
}

void testWindowTitleBarAdvancesAccessoryThemeTransition() {
    oneui::WindowTitleBar titleBar(L"Theme transition");
    titleBar.setFrame(oneui::Rect{0, 0, 900, 38});
    auto accessory = std::make_shared<oneui::Button>(L"Monitor");
    titleBar.setAccessory(accessory);
    titleBar.setAnimationScheduler([] {});
    oneui::ButtonStyleOverride style;
    style.normal.emplace();
    style.normal->background = oneui::Color{34, 118, 227, 28};
    style.normal->transition = oneui::TransitionSpec{};
    style.normal->transition->durationMs = 150.0;
    accessory->setStyleOverride(style);
    titleBar.tickAnimations(testSteadyTimeMs() + 1000.0);
    RecordingCanvas canvas;
    titleBar.paint(canvas);
    const auto color = canvas.fillRects.back().color;
    expectEqual("Title bar accessory transition reaches red", color.r, 34);
    expectEqual("Title bar accessory transition reaches green", color.g, 118);
    expectEqual("Title bar accessory transition reaches blue", color.b, 227);
    expectEqual("Title bar accessory transition reaches alpha", color.a, 28);
}

void testScrollViewNoOverflowDoesNotScrollOrPaintThumb() {
    auto content = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 80.0f});
    oneui::ScrollView scroll;
    scroll.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 100.0f});
    scroll.setContent(content);

    const bool handled = scroll.onMouseWheel(oneui::MouseWheelEvent{oneui::Point{20.0f, 20.0f}, -1.0f});
    expectEqual("ScrollView no overflow skips wheel", handled ? 1 : 0, 0);
    expectNear("ScrollView no overflow offset", scroll.scrollOffset(), 0.0f);

    RecordingCanvas canvas;
    scroll.paint(canvas);
    expectEqual("ScrollView clips viewport", static_cast<int>(canvas.clips.size()), 1);
    expectEqual("ScrollView no overflow paints viewport fill only", static_cast<int>(canvas.fillRects.size()), 1);
}

void testScrollViewIgnoresWheelOutsideBounds() {
    auto content = std::make_shared<LayoutProbe>(oneui::Size{0.0f, 300.0f});
    oneui::ScrollView scroll;
    scroll.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 100.0f});
    scroll.setContent(content);

    const bool handled = scroll.onMouseWheel(oneui::MouseWheelEvent{oneui::Point{140.0f, 20.0f}, -1.0f});
    expectEqual("ScrollView outside wheel skipped", handled ? 1 : 0, 0);
    expectNear("ScrollView outside wheel offset", scroll.scrollOffset(), 0.0f);
}

void testPopupPlacementBottomStartUsesAnchorAndOffset() {
    const auto result = oneui::PopupPlacement::resolve(oneui::PopupPlacementRequest{
        oneui::Rect{20.0f, 30.0f, 80.0f, 24.0f},
        oneui::Size{120.0f, 60.0f},
        oneui::Rect{0.0f, 0.0f, 300.0f, 220.0f},
        oneui::PopupPreferredPlacement::BottomStart,
        6.0f
    });

    expectRect("PopupPlacement bottom-start rect", result.rect, oneui::Rect{20.0f, 60.0f, 120.0f, 60.0f});
    expectEqual("PopupPlacement bottom-start placement", static_cast<int>(result.placement), static_cast<int>(oneui::PopupPreferredPlacement::BottomStart));
    expectEqual("PopupPlacement bottom-start not flipped", result.flipped ? 1 : 0, 0);
}

void testPopupPlacementFlipsWhenBottomOverflows() {
    const auto result = oneui::PopupPlacement::resolve(oneui::PopupPlacementRequest{
        oneui::Rect{20.0f, 170.0f, 80.0f, 24.0f},
        oneui::Size{120.0f, 60.0f},
        oneui::Rect{0.0f, 0.0f, 300.0f, 220.0f},
        oneui::PopupPreferredPlacement::BottomStart,
        6.0f
    });

    expectRect("PopupPlacement flipped top-start rect", result.rect, oneui::Rect{20.0f, 104.0f, 120.0f, 60.0f});
    expectEqual("PopupPlacement flipped top-start placement", static_cast<int>(result.placement), static_cast<int>(oneui::PopupPreferredPlacement::TopStart));
    expectEqual("PopupPlacement flipped flag", result.flipped ? 1 : 0, 1);
}

void testPopupPlacementShiftsInsideViewport() {
    const auto result = oneui::PopupPlacement::resolve(oneui::PopupPlacementRequest{
        oneui::Rect{260.0f, 30.0f, 50.0f, 24.0f},
        oneui::Size{120.0f, 60.0f},
        oneui::Rect{0.0f, 0.0f, 300.0f, 220.0f},
        oneui::PopupPreferredPlacement::BottomStart,
        6.0f
    });

    expectRect("PopupPlacement right shift rect", result.rect, oneui::Rect{180.0f, 60.0f, 120.0f, 60.0f});
}

void testPopupPlacementRightStartUsesAnchorAndOffset() {
    const auto result = oneui::PopupPlacement::resolve(oneui::PopupPlacementRequest{
        oneui::Rect{40.0f, 50.0f, 30.0f, 20.0f},
        oneui::Size{80.0f, 50.0f},
        oneui::Rect{0.0f, 0.0f, 220.0f, 160.0f},
        oneui::PopupPreferredPlacement::RightStart,
        8.0f
    });

    expectRect("PopupPlacement right-start rect", result.rect, oneui::Rect{78.0f, 50.0f, 80.0f, 50.0f});
    expectEqual("PopupPlacement right-start placement", static_cast<int>(result.placement), static_cast<int>(oneui::PopupPreferredPlacement::RightStart));
    expectEqual("PopupPlacement right-start not flipped", result.flipped ? 1 : 0, 0);
}

void testPopupPlacementRightStartFlipsWhenRightOverflows() {
    const auto result = oneui::PopupPlacement::resolve(oneui::PopupPlacementRequest{
        oneui::Rect{160.0f, 40.0f, 40.0f, 20.0f},
        oneui::Size{70.0f, 50.0f},
        oneui::Rect{0.0f, 0.0f, 220.0f, 160.0f},
        oneui::PopupPreferredPlacement::RightStart,
        8.0f
    });

    expectRect("PopupPlacement right-start flipped left-start rect", result.rect, oneui::Rect{82.0f, 40.0f, 70.0f, 50.0f});
    expectEqual("PopupPlacement right-start flipped placement", static_cast<int>(result.placement), static_cast<int>(oneui::PopupPreferredPlacement::LeftStart));
    expectEqual("PopupPlacement right-start flipped flag", result.flipped ? 1 : 0, 1);
}

void testPopupPlacementLeftStartFlipsWhenLeftOverflows() {
    const auto result = oneui::PopupPlacement::resolve(oneui::PopupPlacementRequest{
        oneui::Rect{10.0f, 40.0f, 40.0f, 20.0f},
        oneui::Size{70.0f, 50.0f},
        oneui::Rect{0.0f, 0.0f, 220.0f, 160.0f},
        oneui::PopupPreferredPlacement::LeftStart,
        8.0f
    });

    expectRect("PopupPlacement left-start flipped right-start rect", result.rect, oneui::Rect{58.0f, 40.0f, 70.0f, 50.0f});
    expectEqual("PopupPlacement left-start flipped placement", static_cast<int>(result.placement), static_cast<int>(oneui::PopupPreferredPlacement::RightStart));
    expectEqual("PopupPlacement left-start flipped flag", result.flipped ? 1 : 0, 1);
}

void testPopupPlacementClampsOversizedPopup() {
    const auto result = oneui::PopupPlacement::resolve(oneui::PopupPlacementRequest{
        oneui::Rect{10.0f, 10.0f, 40.0f, 20.0f},
        oneui::Size{400.0f, 260.0f},
        oneui::Rect{5.0f, 7.0f, 180.0f, 90.0f},
        oneui::PopupPreferredPlacement::BottomEnd,
        4.0f
    });

    expectRect("PopupPlacement oversized clamped rect", result.rect, oneui::Rect{5.0f, 7.0f, 180.0f, 90.0f});
}

void testDisabledDangerMenuUsesDisabledPresentationAndCannotActivate() {
    oneui::Menu menu;
    menu.addHeader(L"Process", L"Actions");
    menu.addItem(L"Copy");
    const int danger = menu.addItem(L"Terminate", std::nullopt, true);
    menu.setItemDisabled(danger, true);
    menu.setFrame({0,0,196,menu.preferredHeight()});
    int action = -1; menu.setOnItemActivated([&](int i) { action = i; });
    const oneui::MouseEvent pointer{{30,106},oneui::MouseButton::Left};
    menu.onMouseDown(pointer); menu.onMouseUp(pointer);
    expectEqual("Disabled danger action ignores pointer",action,-1);
    menu.onKeyDown({oneui::Key::Down}); menu.onKeyDown({oneui::Key::Down}); menu.onKeyDown({oneui::Key::Enter});
    expectEqual("Menu navigation skips disabled danger",action,0);
    RecordingCanvas canvas; menu.paint(canvas);
    expectEqual("Disabled danger gets disabled text",countTextsWithTextAndColor(canvas,L"Terminate",oneui::Color{182,188,199}),1);
    expectEqual("Menu subtitle inherits neutral theme",countTextsWithTextAndColor(canvas,L"Actions",oneui::theme().textMuted),1);
}

void testMenuClearItemsResetsDynamicContent() {
    oneui::Menu menu;
    menu.addHeader(L"Sessions", L"2 active");
    expectEqual("Menu first item index starts at zero", menu.addItem(L"Alpha"), 0);
    menu.addSeparator();
    expectEqual("Menu second item index increments", menu.addItem(L"Beta"), 1);
    const float populatedHeight = menu.preferredHeight();

    menu.clearItems();
    expectEqual("Menu item index resets after clear", menu.addItem(L"Gamma"), 0);
    expectEqual(
        "Menu clear removes headers and separators",
        menu.preferredHeight() < populatedHeight ? 1 : 0,
        1);
}

void testPopupDrawsBoxShadowWhenElevated() {
    oneui::Popup popup;
    popup.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 180.0f});
    popup.setAnchorRect(oneui::Rect{20.0f, 20.0f, 80.0f, 30.0f});
    popup.setViewport(oneui::Rect{0.0f, 0.0f, 240.0f, 180.0f});
    popup.setAnchor(std::make_shared<oneui::Button>(L"Menu"));
    popup.anchor()->setPreferredSize(oneui::Size{80.0f, 30.0f});
    popup.setContent(std::make_shared<LayoutProbe>(oneui::Size{120.0f, 60.0f}));
    popup.setOpen(true);

    oneui::PopupStyleOverride style;
    style.elevation = 2.0f;
    style.radius = 10.0f;
    style.offset = 6.0f;
    popup.setStyleOverride(style);

    RecordingCanvas canvas;
    popup.paint(canvas);

    expectEqual("Popup paints one box shadow", static_cast<int>(canvas.boxShadows.size()), 1);
    if (!canvas.boxShadows.empty()) {
        expectRect("Popup shadow includes surface padding", canvas.boxShadows[0].rect, oneui::Rect{20.0f, 56.0f, 136.0f, 76.0f});
        expectNear("Popup shadow offset follows elevation", canvas.boxShadows[0].shadow.offset.y, 4.0f);
        expectNear("Popup shadow blur follows elevation", canvas.boxShadows[0].shadow.blurRadius, 20.0f);
        expectNear("Popup shadow radius uses style", canvas.boxShadows[0].radius, 10.0f);
    }
}

void testPopupOutsideHitTestFollowsClosePolicy() {
    oneui::Popup popup;
    popup.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 180.0f});
    popup.setAnchorRect(oneui::Rect{20.0f, 20.0f, 80.0f, 30.0f});
    popup.setViewport(oneui::Rect{0.0f, 0.0f, 240.0f, 180.0f});
    popup.setAnchor(std::make_shared<oneui::Button>(L"Menu"));
    popup.anchor()->setPreferredSize(oneui::Size{80.0f, 30.0f});
    popup.setContent(std::make_shared<LayoutProbe>(oneui::Size{120.0f, 60.0f}));
    popup.setOpen(true);

    const oneui::Point anchorPoint{24.0f, 24.0f};
    const oneui::Point contentPoint{24.0f, 60.0f};
    const oneui::Point outsidePoint{220.0f, 160.0f};

    popup.setCloseOnOutsideClick(false);
    expectEqual("Popup non-closing outside hit-test keeps anchor active", popup.hitTest(anchorPoint) ? 1 : 0, 1);
    expectEqual("Popup non-closing outside hit-test keeps content active", popup.hitTest(contentPoint) ? 1 : 0, 1);
    expectEqual("Popup non-closing outside hit-test does not swallow outside", popup.hitTest(outsidePoint) ? 1 : 0, 0);

    popup.setCloseOnOutsideClick(true);
    expectEqual("Popup closing outside hit-test captures outside", popup.hitTest(outsidePoint) ? 1 : 0, 1);
}

void testClosedPopupIgnoresHiddenSyntheticAnchor() {
    oneui::Popup popup;
    popup.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 180.0f});
    popup.setAnchorRect(oneui::Rect{20.0f, 20.0f, 1.0f, 1.0f});
    auto anchor = std::make_shared<oneui::Panel>();
    anchor->setVisible(false);
    popup.setAnchor(anchor);
    popup.setContent(std::make_shared<LayoutProbe>(oneui::Size{120.0f, 60.0f}));
    popup.setOpen(false);

    expectEqual(
        "Closed Popup ignores a hidden synthetic anchor",
        popup.hitTest(oneui::Point{20.0f, 20.0f}) ? 1 : 0,
        0);

    anchor->setVisible(true);
    expectEqual(
        "Closed Popup keeps a visible anchor interactive",
        popup.hitTest(oneui::Point{20.0f, 20.0f}) ? 1 : 0,
        1);
}

void testPopupOutsidePointerPolicyCanBlockWithoutClosing() {
    oneui::Popup popup;
    popup.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 180.0f});
    popup.setAnchorRect(oneui::Rect{20.0f, 20.0f, 80.0f, 30.0f});
    popup.setViewport(oneui::Rect{0.0f, 0.0f, 240.0f, 180.0f});
    popup.setAnchor(std::make_shared<oneui::Button>(L"Menu"));
    popup.anchor()->setPreferredSize(oneui::Size{80.0f, 30.0f});
    popup.setContent(std::make_shared<LayoutProbe>(oneui::Size{120.0f, 60.0f}));
    popup.setOpen(true);

    const oneui::Point outsidePoint{220.0f, 160.0f};

    popup.setOutsidePointerPolicy(oneui::PopupOutsidePointerPolicy::Block);
    expectEqual("Popup block outside policy getter",
                static_cast<int>(popup.outsidePointerPolicy()),
                static_cast<int>(oneui::PopupOutsidePointerPolicy::Block));
    expectEqual("Popup block outside hit-test captures outside", popup.hitTest(outsidePoint) ? 1 : 0, 1);
    expectEqual("Popup block outside mouse-down handled", popup.onMouseDown(oneui::MouseEvent{outsidePoint}) ? 1 : 0, 1);
    expectEqual("Popup block outside keeps popup open", popup.isOpen() ? 1 : 0, 1);
    expectEqual("Popup block outside wheel handled", popup.onMouseWheel(oneui::MouseWheelEvent{outsidePoint, 1.0f}) ? 1 : 0, 1);

    popup.setOutsidePointerPolicy(oneui::PopupOutsidePointerPolicy::Close);
    expectEqual("Popup close outside mouse-down handled", popup.onMouseDown(oneui::MouseEvent{outsidePoint}) ? 1 : 0, 1);
    expectEqual("Popup close outside closes popup", popup.isOpen() ? 1 : 0, 0);

    popup.setOpen(true);
    popup.setOutsidePointerPolicy(oneui::PopupOutsidePointerPolicy::PassThrough);
    expectEqual("Popup pass-through outside hit-test skips outside", popup.hitTest(outsidePoint) ? 1 : 0, 0);
    expectEqual("Popup pass-through outside mouse-down ignored", popup.onMouseDown(oneui::MouseEvent{outsidePoint}) ? 1 : 0, 0);
    expectEqual("Popup pass-through outside keeps popup open", popup.isOpen() ? 1 : 0, 1);
}

void testPopupInteractionModesMapToPointerPolicyAndOverlayOptions() {
    oneui::Popup popup;

    popup.setInteractionMode(oneui::PopupInteractionMode::Modeless);
    oneui::OverlayOptions modeless = popup.overlayOptions(3);
    expectEqual("Popup modeless mode getter",
                static_cast<int>(popup.interactionMode()),
                static_cast<int>(oneui::PopupInteractionMode::Modeless));
    expectEqual("Popup modeless pointer policy",
                static_cast<int>(popup.outsidePointerPolicy()),
                static_cast<int>(oneui::PopupOutsidePointerPolicy::PassThrough));
    expectEqual("Popup modeless overlay layer", modeless.layer, 3);
    expectEqual("Popup modeless overlay does not trap focus", modeless.trapsFocus ? 1 : 0, 0);
    expectEqual("Popup modeless overlay does not block outside pointer", modeless.blocksOutsidePointer ? 1 : 0, 0);

    popup.setInteractionMode(oneui::PopupInteractionMode::LightDismiss);
    oneui::OverlayOptions lightDismiss = popup.overlayOptions(5);
    expectEqual("Popup light-dismiss pointer policy",
                static_cast<int>(popup.outsidePointerPolicy()),
                static_cast<int>(oneui::PopupOutsidePointerPolicy::Close));
    expectEqual("Popup light-dismiss overlay layer", lightDismiss.layer, 5);
    expectEqual("Popup light-dismiss overlay does not trap focus", lightDismiss.trapsFocus ? 1 : 0, 0);
    expectEqual("Popup light-dismiss overlay does not block outside pointer", lightDismiss.blocksOutsidePointer ? 1 : 0, 0);

    popup.setInteractionMode(oneui::PopupInteractionMode::Modal);
    oneui::OverlayOptions modal = popup.overlayOptions(7);
    expectEqual("Popup modal pointer policy",
                static_cast<int>(popup.outsidePointerPolicy()),
                static_cast<int>(oneui::PopupOutsidePointerPolicy::Block));
    expectEqual("Popup modal overlay layer", modal.layer, 7);
    expectEqual("Popup modal overlay traps focus", modal.trapsFocus ? 1 : 0, 1);
    expectEqual("Popup modal overlay blocks outside pointer", modal.blocksOutsidePointer ? 1 : 0, 1);
}

void testPopupEscapeCloseFollowsClosePolicy() {
    oneui::Popup popup;
    popup.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 180.0f});
    popup.setAnchor(std::make_shared<oneui::Button>(L"Menu"));
    popup.anchor()->setPreferredSize(oneui::Size{80.0f, 30.0f});
    popup.setContent(std::make_shared<LayoutProbe>(oneui::Size{120.0f, 60.0f}));
    popup.setOpen(true);

    popup.setCloseOnEscape(false);
    expectEqual("Popup non-closing Escape is not handled", popup.onKeyDown(oneui::KeyEvent{oneui::Key::Escape}) ? 1 : 0, 0);
    expectEqual("Popup non-closing Escape keeps popup open", popup.isOpen() ? 1 : 0, 1);

    popup.setCloseOnEscape(true);
    expectEqual("Popup closing Escape is handled", popup.onKeyDown(oneui::KeyEvent{oneui::Key::Escape}) ? 1 : 0, 1);
    expectEqual("Popup closing Escape closes popup", popup.isOpen() ? 1 : 0, 0);
}

void testPopupMouseFocusHandoffDelegatesKeyboardAndRestoresChildFocus() {
    int anchorClicks = 0;
    int contentClicks = 0;

    auto anchor = std::make_shared<oneui::Button>(L"Menu");
    anchor->setPreferredSize(oneui::Size{80.0f, 30.0f});
    anchor->setOnClick([&] {
        ++anchorClicks;
    });

    auto content = std::make_shared<oneui::Button>(L"Item");
    content->setPreferredSize(oneui::Size{120.0f, 60.0f});
    content->setOnClick([&] {
        ++contentClicks;
    });

    oneui::Popup popup;
    popup.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 180.0f});
    popup.setAnchor(anchor);
    popup.setContent(content);
    popup.setOpen(true);

    expectEqual("Popup content mouse down handled", popup.onMouseDown(oneui::MouseEvent{oneui::Point{16.0f, 50.0f}}) ? 1 : 0, 1);
    expectEqual("Popup content receives mouse focus", content->focused() ? 1 : 0, 1);
    expectEqual("Popup anchor is not focused after content focus", anchor->focused() ? 1 : 0, 0);
    expectEqual("Popup mouse focus is not focus-visible", content->focusVisible() ? 1 : 0, 0);

    expectEqual("Popup delegates keyboard to focused content", popup.onKeyDown(oneui::KeyEvent{oneui::Key::Space}) ? 1 : 0, 1);
    expectEqual("Popup focused content keyboard click count", contentClicks, 1);
    expectEqual("Popup focused content does not click anchor", anchorClicks, 0);

    expectEqual("Popup anchor mouse down handled", popup.onMouseDown(oneui::MouseEvent{oneui::Point{16.0f, 16.0f}}) ? 1 : 0, 1);
    expectEqual("Popup anchor receives mouse focus", anchor->focused() ? 1 : 0, 1);
    expectEqual("Popup content loses focus after anchor focus", content->focused() ? 1 : 0, 0);

    expectEqual("Popup delegates keyboard to focused anchor", popup.onKeyDown(oneui::KeyEvent{oneui::Key::Space}) ? 1 : 0, 1);
    expectEqual("Popup focused anchor keyboard click count", anchorClicks, 1);
    expectEqual("Popup focused anchor leaves content click count unchanged", contentClicks, 1);

    popup.onFocusChanged(false);
    expectEqual("Popup blur clears focused child state", anchor->focused() ? 1 : 0, 0);

    popup.onFocusChanged(true);
    expectEqual("Popup refocus restores last focused child", anchor->focused() ? 1 : 0, 1);

    popup.setOpen(false);
    expectEqual("Popup closing keeps anchor focus because anchor remains visible", anchor->focused() ? 1 : 0, 1);
}

void testLogViewSelectionAndCopy() {
    oneui::LogView view;
    view.setFrame(oneui::Rect{0.0f, 0.0f, 400.0f, 200.0f});
    view.appendLine(L"alpha", oneui::Color{26, 29, 34, 255});
    view.appendLine(L"beta", oneui::Color{229, 72, 77, 255});
    view.appendLine(L"gamma", oneui::Color{36, 203, 141, 255});
    auto clipboard = std::make_shared<oneui::MemoryClipboard>();
    view.setClipboard(clipboard);

    expectEqual("LogView line count", static_cast<int>(view.lineCount()), 3);
    // 默认 padding(6,10)/lineHeight 20：内容高 = 6+6+3x20 = 72。
    expectEqual("LogView content height", static_cast<int>(view.contentHeight()), 72);

    // 从第 0 行行首拖到第 2 行行尾：跨行选区，复制内容按行拼接（\r\n）。
    view.onMouseDown(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});
    view.onMouseMove(oneui::MouseEvent{oneui::Point{300.0f, 56.0f}});
    view.onMouseUp(oneui::MouseEvent{oneui::Point{300.0f, 56.0f}});
    expectEqual("LogView drag creates selection", view.hasSelection() ? 1 : 0, 1);
    expectWideEqual("LogView cross-line selected text", view.selectedText(), L"alpha\r\nbeta\r\ngamma");

    expectEqual("LogView Primary+C handled", view.onKeyDown(oneui::test::editKey(oneui::Key::C)) ? 1 : 0, 1);
    expectWideEqual("LogView Ctrl+C copies selection", clipboard->text(), L"alpha\r\nbeta\r\ngamma");

    // Use the same shaped caret positions before the first paint, not guessed widths.
    oneui::text::LayoutOptions logOptions;
    logOptions.size = 12; logOptions.lineHeight = 20;
    const auto beta = oneui::text::Layout::make(L"beta", logOptions);
    const float fromX = 10 + beta->caret({1}).x, toX = 10 + beta->caret({3}).x;
    view.onMouseDown(oneui::MouseEvent{oneui::Point{fromX, 36.0f}});
    view.onMouseMove(oneui::MouseEvent{oneui::Point{toX, 36.0f}});
    view.onMouseUp(oneui::MouseEvent{oneui::Point{toX, 36.0f}});
    expectWideEqual("LogView partial line selection", view.selectedText(), L"et");

    expectEqual("LogView Primary+A handled", view.onKeyDown(oneui::test::editKey(oneui::Key::A)) ? 1 : 0, 1);
    expectWideEqual("LogView Ctrl+A selects all", view.selectedText(), L"alpha\r\nbeta\r\ngamma");

    expectEqual("LogView Escape clears selection", view.onKeyDown(oneui::KeyEvent{oneui::Key::Escape, false, false}) ? 1 : 0, 1);
    expectEqual("LogView selection cleared", view.hasSelection() ? 1 : 0, 0);

    // 点击不拖动不产生选区；clear 后组件回到空状态。
    view.onMouseDown(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});
    view.onMouseUp(oneui::MouseEvent{oneui::Point{10.0f, 10.0f}});
    expectEqual("LogView click without drag keeps no selection", view.hasSelection() ? 1 : 0, 0);
    view.clearLines();
    expectEqual("LogView clear empties lines", static_cast<int>(view.lineCount()), 0);
    expectEqual("LogView empty not focusable", view.isFocusable() ? 1 : 0, 0);
}

} // namespace

void testCompactSwitchPaintStaysInsideHitTarget() {
    oneui::Switch control;
    control.setFrame(oneui::Rect{10, 20, 40, 22});
    for (bool checked : {false, true}) {
        control.setChecked(checked);
        RecordingCanvas canvas;
        control.paint(canvas);
        for (const auto& fill : canvas.fillRects) {
            const auto& r = fill.rect;
            expectEqual("Compact switch paints within its hit target",
                r.x >= 10 && r.y >= 20 && r.x + r.width <= 50.01f && r.y + r.height <= 42.01f ? 1 : 0, 1);
        }
    }
}

void testPopupAdvancesContentAnimationsOnlyWhileOpen() {
    auto content = std::make_shared<LayoutProbe>(oneui::Size{200.0f, 900.0f});
    auto scroll = std::make_shared<oneui::ScrollView>();
    scroll->setContent(content);
    scroll->setContentHeight(900.0f);
    scroll->setPreferredSize({220.0f, 200.0f});
    scroll->setWheelStep(50.0f);
    oneui::Popup popup;
    popup.setFrame({0, 0, 600, 500});
    popup.setAnchorRect(oneui::Rect{20, 20, 1, 1});
    popup.setContent(scroll);
    popup.setOpen(true);
    RecordingCanvas canvas;
    popup.paint(canvas);
    const auto r = scroll->frame();
    expectTrue("Popup forwards wheel to scroll content",
        popup.onMouseWheel({{r.x + 20.0f, r.y + 20.0f}, -1.0f}));
    popup.tickAnimations(1.0e15);
    expectNear("Popup advances smooth scroll content", scroll->scrollOffset(), 50.0f);
    popup.onMouseWheel({{r.x + 20.0f, r.y + 20.0f}, -1.0f});
    const auto beforeClose = scroll->scrollOffset();
    popup.setOpen(false);
    expectEqual("Closed popup has no running content animation", popup.tickAnimations(1.0e15) ? 1 : 0, 0);
    expectNear("Closed popup does not tick hidden content", scroll->scrollOffset(), beforeClose);
    popup.setOpen(true);
    popup.tickAnimations(1.0e15);
    expectNear("Reopened popup resumes pending scroll", scroll->scrollOffset(), 100.0f);
}

void testPopupMenuPaddingKeyboardAndDismissal() {
    auto menu = std::make_shared<oneui::Menu>();
    menu->addHeader(L"Account", L"Test");
    menu->addItem(L"First");
    menu->addSeparator();
    menu->addItem(L"Disabled"); menu->setItemDisabled(1, true);
    menu->addItem(L"Last");
    menu->setPreferredSize({200.0f, menu->preferredHeight()});
    int selected = -1, dismissed = 0;
    menu->setOnItemActivated([&](int index) { selected = index; });
    oneui::Popup popup;
    popup.setFrame({0, 0, 600, 500});
    popup.setAnchorRect(oneui::Rect{20, 20, 80, 32});
    auto anchor = std::make_shared<oneui::Button>(L""); anchor->setVisible(false); popup.setAnchor(anchor);
    popup.setContent(menu); popup.setOnClosed([&] { ++dismissed; }); popup.setOpen(true);
    RecordingCanvas canvas; popup.paint(canvas);
    expectNear("Menu preferred height survives decorated popup", menu->frame().height, menu->preferredHeight());
    popup.onKeyDown({oneui::Key::Down}); popup.onKeyDown({oneui::Key::Down});
    popup.onMouseMove(oneui::MouseEvent{{590.0f, 490.0f}});
    menu->clearInteractionState(); // Window hover refresh must not erase keyboard selection.
    popup.onKeyDown({oneui::Key::Enter});
    expectEqual("Keyboard skips header separator and disabled item", selected, 2);
    popup.onKeyDown({oneui::Key::Home}); popup.onKeyDown({oneui::Key::Enter});
    expectEqual("Home selects first menu action", selected, 0);
    popup.onKeyDown({oneui::Key::Escape}); popup.setOpen(false);
    expectEqual("Close callback fires once", dismissed, 1);
    expectEqual("Closed synthetic popup cannot intercept sidebar", popup.hitTest({22,22}) ? 1 : 0, 0);
    selected = -1;
    popup.setOpen(true);
    popup.onKeyDown({oneui::Key::Enter});
    expectEqual("Reopened menu does not activate an old keyboard selection", selected, -1);
    popup.onKeyDown({oneui::Key::End});
    popup.onKeyDown({oneui::Key::Enter});
    expectEqual("End still selects the last enabled menu action", selected, 2);
    const auto r = menu->frame();
    const oneui::MouseEvent stationary{{r.x + 20.0f, r.y + 70.0f}};
    menu->onMouseMove(stationary);
    popup.onKeyDown({oneui::Key::End});
    menu->onMouseMove(stationary);
    popup.onKeyDown({oneui::Key::Enter});
    expectEqual("Stationary pointer refresh preserves keyboard selection", selected, 2);
    popup.setOpen(false);
}

void testCompactIconGlyphFitsAllocatedBox() {
    for (float extent : {12.0f, 15.0f, 16.0f, 19.0f, 23.0f, 30.0f, 57.0f}) {
        for (auto icon : {oneui::IconSymbol::Copy, oneui::IconSymbol::Globe, oneui::IconSymbol::Refresh}) {
            RecordingCanvas canvas;
            canvas.namedFontsSupported = true;
            oneui::paintIcon(canvas, icon, {0, 0, extent, extent}, oneui::Color{0, 0, 0, 255});
            expectEqual("Named icon emits one glyph", static_cast<int>(canvas.texts.size()), 1);
            if (!canvas.texts.empty()) {
                expectEqual("Icon font stays inside allocation", canvas.texts.front().size <= extent ? 1 : 0, 1);
            }
        }
    }
}

void testCompactTabsReserveBothTextInsets() {
    oneui::Tabs tabs;
    tabs.setItems({L"SFTP", L"AI assistant"});
    tabs.setFrame(oneui::Rect{0.0f, 0.0f, 500.0f, 38.0f});
    tabs.setSizingMode(oneui::TabsSizingMode::Compact);
    tabs.setItemWidthRange(1.0f, 240.0f);
    oneui::TabsStyleOverride style;
    oneui::TabsStateStyleOverride normal;
    normal.textInset = 12.0f;
    normal.itemInset = oneui::Insets{2.0f};
    normal.fontSize = 12.0f;
    style.normal = normal;
    tabs.setStyleOverride(style);
    RecordingCanvas canvas;
    tabs.paint(canvas);
    for (const auto& text : canvas.texts) {
        expectEqual("Compact tab fits its measured title with custom insets",
            text.rect.width + 0.01f >= canvas.measureTextWidth(text.text, text.size, text.weight) ? 1 : 0, 1);
    }
}

void testInteractiveSurfaceFocusNotificationTracksTransitions() {
    oneui::InteractiveSurface surface;
    std::vector<bool> changes;
    surface.setOnFocusChanged([&](bool focused) { changes.push_back(focused); });
    surface.onFocusChanged(true);
    surface.onFocusChanged(true);
    surface.onFocusChanged(false);
    expectEqual("Surface focus callback only reports state transitions", static_cast<int>(changes.size()), 2);
    expectEqual("Surface reports keyboard focus enter", changes.front() ? 1 : 0, 1);
    expectEqual("Surface reports keyboard focus exit", changes.back() ? 1 : 0, 0);
    surface.setOnFocusChanged({});
    surface.onFocusChanged(true);
    expectEqual("Surface focus callback can be safely removed", static_cast<int>(changes.size()), 2);
}

void testTableSelectionColumnPointerAndKeyboard() {
    oneui::Table table;
    table.setFrame({0,0,300,180});
    table.setColumns({{L"Name",0}});
    table.setRows({{L"one"},{L"two"},{L"three"}});
    table.setSelectionMode(oneui::SelectionMode::Multiple);
    table.setSelectedIndices({});
    table.setRowHeight(32);
    table.setHeaderHeight(34);
    table.setSelectionColumnVisible(true);
    int calls=0; table.setOnSelectionChanged([&](const std::vector<int>&){++calls;});
    const auto click=[&](float x,float y){oneui::MouseEvent event{{x,y},oneui::MouseButton::Left};table.onMouseDown(event);table.onMouseUp(event);};
    click(22,50);click(22,82);
    expectEqual("Checkbox column toggles multiple rows without Ctrl",static_cast<int>(table.selectedIndices().size()),2);
    click(22,16);
    expectEqual("Checkbox header selects all",static_cast<int>(table.selectedIndices().size()),3);
    click(22,16);
    expectEqual("Checkbox header clears all",static_cast<int>(table.selectedIndices().size()),0);
    click(22,50);
    table.onKeyDown(oneui::KeyEvent{oneui::Key::Space});
    expectEqual("Space toggles focused checkbox row",static_cast<int>(table.selectedIndices().size()),0);
    table.onMouseDown({{22,50},oneui::MouseButton::Left});
    table.onMouseUp({{22,82},oneui::MouseButton::Left});
    expectEqual("Checkbox release on another row does not select",static_cast<int>(table.selectedIndices().size()),0);
    table.setSelectionColumnWidth(64.0f);
    click(60,16);
    expectEqual("Expanded checkbox gutter shares hit testing",static_cast<int>(table.selectedIndices().size()),3);
    table.setSelectedIndices({});
    table.setSelectionColumnWidth(40.0f);
    click(60,16);
    expectEqual("Narrow gutter leaves column header usable",static_cast<int>(table.selectedIndices().size()),0);
    RecordingCanvas narrow;
    table.paint(narrow);
    const auto check=std::find_if(narrow.strokeRects.begin(),narrow.strokeRects.end(),[](const auto& call){return call.rect.width==16.0f && call.rect.height==16.0f;});
    expectEqual("Checkbox is painted",check!=narrow.strokeRects.end()?1:0,1);
    if(check!=narrow.strokeRects.end())expectNear("Checkbox centered in configured gutter",check->rect.x,12.0f);
    const int before=calls;table.setDisabled(true);click(22,16);
    expectEqual("Disabled checkbox header does not emit",calls,before);
}

#include "virtual_template_list_tests.inc"
void testSelectableLabelDragSelectAndCopy() {
    oneui::Label label(L"sudo systemctl status nginx");
    label.setFrame({0.0f, 0.0f, 320.0f, 30.0f});
    label.setTextWrapping(true);
    auto clipboard = std::make_shared<oneui::MemoryClipboard>();
    label.setClipboard(clipboard);
    expectEqual("Default label is not focusable", label.isFocusable() ? 1 : 0, 0);
    expectEqual("Default label uses default cursor", static_cast<int>(label.cursor({20.0f, 10.0f})), static_cast<int>(oneui::CursorKind::Default));

    label.setSelectable(true);
    expectEqual("Selectable label is focusable", label.isFocusable() ? 1 : 0, 1);
    expectEqual("Selectable label skips Tab traversal", label.tabStop() ? 1 : 0, 0);
    expectEqual("Selectable label uses Text cursor", static_cast<int>(label.cursor({20.0f, 10.0f})), static_cast<int>(oneui::CursorKind::Text));

    // Drag across text and copy via Ctrl/Cmd+C.
    expectTrue("Selectable label consumes left drag start", label.onMouseDown({{2.0f, 10.0f}, oneui::MouseButton::Left}));
    expectTrue("Selectable label consumes left drag move", label.onMouseMove({{180.0f, 10.0f}, oneui::MouseButton::Left}));
    expectTrue("Selectable label consumes left drag up", label.onMouseUp({{180.0f, 10.0f}, oneui::MouseButton::Left}));
    expectTrue("Selectable label has selection after drag", label.hasSelection() && !label.selectedText().empty());

    oneui::KeyEvent copyKey{};
    copyKey.key = oneui::Key::C;
    copyKey.pressed = true;
    copyKey.control = !oneui::platform::primaryUsesMeta;
    copyKey.win = oneui::platform::primaryUsesMeta;
    expectTrue("Selectable label handles Ctrl/Cmd+C", label.onKeyDown(copyKey));
    expectWideEqual("Selectable label copies selected substring", clipboard->text(), label.selectedText());

    // Triple click selects entire text.
    oneui::MouseEvent tripleClick{};
    tripleClick.position = {20.0f, 10.0f};
    tripleClick.button = oneui::MouseButton::Left;
    tripleClick.clickCount = 3;
    expectTrue("Selectable label handles triple click", label.onMouseDown(tripleClick));
    expectWideEqual("Triple click selects full label", label.selectedText(), L"sudo systemctl status nginx");

    // Escape clears selection.
    oneui::KeyEvent esc{};
    esc.key = oneui::Key::Escape;
    esc.pressed = true;
    expectTrue("Escape clears label selection", label.onKeyDown(esc));
    expectEqual("Label selection cleared after Escape", label.hasSelection() ? 1 : 0, 0);
}

int main() {
    testVirtualTemplateViewport();
    testOverlayHostRoutesTooltipsThroughContentAndFloatingSurfaces();
    testStyleBorderStaysInsideItsClip();
    testCompactIconGlyphFitsAllocatedBox();
    testPopupMenuPaddingKeyboardAndDismissal();
    testCompactSwitchPaintStaysInsideHitTarget();
    testSingleLineTextEllipsizesByMeasuredWidth();
    testWrappedLabelRespectsWidthHeightAndMaxLines();
    testRichLabelPreservesInlineStylesAsOneParagraph();
    testWidgetAccessibilityInfoReflectsSemanticAndDynamicState();
    testCommonControlsExposeDefaultAccessibilityInfo();
    testSelectionAndDataControlsExposeDefaultAccessibilityInfo();
    testCheckboxNoopOnChanged();
    testBoundCheckboxNoopOnChanged();
    testSwitchNoopOnChanged();
    testSliderNoopOnChanged();
    testTabsNoopOnChanged();
    testTabsInlineEditingUsesNativeTextAndStableLifecycle();
    testTitleBarRoutesInlineEditorFocusAndTextThroughTheRealViewTree();
    testTabsCompactSizingAndCloseInteraction();
    testTabsCompactUsesMeasuredContentWidths();
    testDocumentTabsKeepGeometryAndStatusAcrossHover();
    testDocumentTabsIndicatorAndOutlineStayWithSelectedItem();
    testTabsCompactOverflowWheelAndKeyboardNavigation();
    testCompactTabsReserveBothTextInsets();
    testTabsContextMenuReportsStableTarget();
    testTabsDragOutHandsGestureToOwnerUntilRelease();
    testTabsReorderReportsRequestWithoutMutatingSelection();
    testTabsPaintOptionalLeadingIconsWithoutCrowdingText();
    testRadioGroupNoopOnChanged();
    testLongSelectScrollsWithinViewportAndRevealsKeyboardSelection();
    testSelectNoopOnChanged();
    testListNoopOnChanged();
    testListSupportsOptionalSelection();
    testBoundListSelectedIndex();
    testBoundSelectEffectiveNoopOnChanged();
    testSelectSetItemsShrinkClampsAndEmitsOnce();
    testBoundSelectSetItemsShrinkUpdatesStateAndEmitsOnce();
    testSelectSetItemsSameEffectiveIndexDoesNotEmit();
    testSelectSetItemsEmptyClosesAndEmitsWhenSelectionChanges();
    testSelectFieldClickOpensWithoutCycling();
    testSelectOptionClickSelectsExactlyOnce();
    testSelectSameOptionClickDoesNotEmitOnChanged();
    testSelectSameHighlightedOptionCommitDoesNotEmitOnChanged();
    testDisabledSelectIgnoresMouseAndKeyboardEvents();
    testBoundDisabledSelectIgnoresMouseAndKeyboardEvents();
    testSelectOptionHitRegionsSelectExpectedItems();
    testOpenSelectReceivesOptionClickAboveLaterSibling();
    testOpenSelectClosesOnBlankViewClick();
    testOpenSelectClosesWhenAnotherSelectOpens();
    testOpenSelectOutsideControlClickPassesThrough();
    testSelectKeyboardOpenDoesNotChangeSelection();
    testSelectKeyboardHighlightThenCommitOnce();
    testSelectEscapeDismissesWithoutChangingSelection();
    testBoundSelectEscapeDismissesWithoutChangingSelection();
    testSelectKeyboardOpenClosesWhenFocusLost();
    testSelectLightDismissModelClosesWithoutCommit();
    testSelectClosesWhenDisabled();
    testSelectDisabledDuringOptionPressClearsPendingCommit();
    testSelectClosesWhenBoundDisabled();
    testSelectClosesWhenHidden();
    testSelectClosesWhenBoundHidden();
    testSelectClosesWhenFocusLost();
    testSelectClosesWhenItemsEmptied();
    testPressedButtonDisabledBeforeMouseUpDoesNotClick();
    testPressedButtonHiddenBeforeMouseUpDoesNotClick();
    testDisabledPressedChildDoesNotReceiveMouseUp();
    testHiddenPressedChildDoesNotReceiveMouseUp();
    testViewClearChildrenClearsFocusedAndPressedChild();
    testViewCanRequestFocusForNestedDescendant();
    testModalOverlayFitsSmallViewport();
    testOverlayRequestsFocusInsidePopup();
    testLightDismissPopupTraversesNestedControlsAndWraps();
    testScrollViewPreservesFocusedControlNavigation();
    testViewTooltipUsesDeepestVisibleEnabledChild();
    testViewMouseMoveDoesNotInvalidateSiblingsWhenHoverUnchanged();
    testViewMouseMoveKeepsSingleHoveredChild();
    testViewMouseMoveSweepInvalidatesOnlyExitAndEnter();
    testViewPropagatesChildDirtyRectWithoutFullInvalidation();
    testViewPaintSkipsChildrenOutsideClipBounds();
    testViewCursorDelegatesToTopmostInteractiveChild();
    testFormFieldCursorDelegatesToEditableChild();
    testOverlayHostCursorDelegatesToContentAndOverlay();
    testClearInteractionStateSkipsIdleInteractiveControls();
    testViewPropagatesAnimationSchedulerToInteractiveChildren();
    testCompositeControlsUpdateBaseFocusState();
    testButtonMouseFocusIsNotFocusVisible();
    testButtonKeyboardFocusVisibleAndActivates();
    testButtonStyleOverridePaintsCustomColors();
    testButtonPaletteScopeDoesNotRetainPreviousAnimatedInk();
    testButtonEmptyStyleOverrideKeepsDefaultPaint();
    testButtonStyleOverrideCanHideFocusRing();
    testCheckboxMouseFocusIsNotFocusVisible();
    testCheckboxKeyboardFocusVisible();
    testCheckboxStyleOverridePaintsCustomColors();
    testCheckboxStyleOverrideCanHideFocusRing();
    testRadioGroupStyleOverridePaintsCustomColorsAndGeometry();
    testRadioGroupHorizontalOrientationLaysOutColumns();
    testRadioGroupEmptyStyleOverrideKeepsDefaultPaint();
    testRadioGroupStyleOverrideCanHideFocusRingAndStylePressed();
    testRadioGroupDisabledStyleOverrideWinsAndClearRestoresDefault();
    testTabsStyleOverridePaintsCustomColorsAndGeometry();
    testCompactTabsKeepLeadingTextAlignment();
    testTabsEmptyStyleOverrideKeepsDefaultPaint();
    testTabsStyleOverrideCanHideFocusRingAndStylePressed();
    testTabsDisabledStyleOverrideWinsAndClearRestoresDefault();
    testListStyleOverridePaintsCustomColorsAndGeometry();
    testListClipsEveryRowWhenViewportIsTooShortForDetails();
    testListEmptyStyleOverrideKeepsDefaultPaint();
    testListStyleOverrideCanHideFocusRingAndStylePressed();
    testListDisabledStyleOverrideWinsAndClearRestoresDefault();
    testVirtualListPaintsOnlyViewportRowsAndMaintainsScrollSelection();
    testVirtualListClipsEveryVisibleRowWhenDetailsExceedRowHeight();
    testVirtualListUsesStandardMultipleSelectionSemantics();
    testVirtualListHitTestingUsesWindowCoordinatesForOffsetFrames();
    testVirtualListExposesStandardRowCommands();
    testVirtualListReportsReorderRequestsWithoutMutatingSelection();
    testVirtualListEmitsStableExternalItemDragWithoutBreakingReorder();
    testVirtualListExternalDragSurvivesNestedPageRouting();
    testVirtualListReorderIndicatorUsesCssFocusStyle();
    testReorderableGridOwnsLayoutGestureAndCssIndicator();
    testReorderableGridEmitsExternalItemDragWithoutInternalReorder();
    testPointerActivationUsesSystemClickCountAndSeparateContextAction();
    testInteractiveSurfaceKeepsSemanticAndNestedKeyboardTargetsDistinct();
    testInteractiveSurfaceFocusNotificationTracksTransitions();
    testTableSelectionColumnPointerAndKeyboard();
    testInteractiveSurfaceDragLifecycle();
    testWorkbenchSmallDotIconsHaveVisibleInk();
    testNestedPaneHeaderKeepsCaptureWithDragPreview();
    testFloatingHeaderWithOverlayChromeDragsFromBlankSpace();
    testMenuOverflowWheelAndKeyboardRevealLastItem();
    testCompletionListSingleClickIsOptIn();
    testTerminalCursorNotificationTracksRemoteEcho();
    testVirtualListCssControlsCompactTypographyAndScrollbar();
    testVirtualListPaintsRichOperationalRows();
    testTreeViewStyleAdapterSharesListContract();
    testTreeViewReportsStableReorderIdsAndPreservesToggleBehavior();
    testTreeViewOwnsTransientExternalDropTargetState();
    testTableVirtualizesRowsAndMaintainsScrollSelection();
    testTableUsesStandardSelectionAndRowCommands();
    testTableSupportsInternalReorderAndStableExternalItemDrag();
    testTableCssAdapterMapsNativeTableStates();
    testTableStyleOverridePaintsCustomColorsAndGeometry();
    testTableHeaderInsetAndIconGapRemainIndependent();
    testTableRichCellsAndColumnDividerVisibility();
    testWidgetSizeObserverUsesCommittedGeometryAndStableChildren();
    testTableRichDetailsAndCellActions();
    testTableScrollbarDragDoesNotSelectOrActivateRows();
    testTableSortableHeadersHavePointerAndKeyboardActions();
    testTablePercentRenderingIsExplicitAndIndependentOfLanguage();
    testBusyProgressClipsItsTrack();
    testProgressBarSegmentBoundsAndValidation();
    testTableEmptyStyleOverrideKeepsDefaultPaint();
    testTableDisabledStyleAndClearRestoresDefault();
    testBadgeStyleOverridePaintsCustomColorsAndGeometry();
    testBadgeEmptyStyleOverrideKeepsVariantPaintAndClearRestoresDefault();
    testProgressBarStyleOverridePaintsCustomColorsAndGeometry();
    testProgressBarSupportsSmoothAndIndeterminateModes();
    testProgressBarBusyPaintStaysInsideTrack();
    testProgressBarStartsAnimationWhenMounted();
    testProgressBarDisabledStyleAndClearRestoresDefault();
    testSparklineClampsSamplesAndPaintsAStableSeries();
    testDpiScaleContractCoversCommonWindowsSettings();
    testSeparatorStyleOverridePaintsCustomColorAndThickness();
    testSeparatorEmptyStyleOverrideAndClearRestoresDefault();
    testSliderMouseFocusIsNotFocusVisible();
    testSliderKeyboardFocusVisible();
    testSliderStyleOverridePaintsCustomColorsAndGeometry();
    testSliderEmptyStyleOverrideKeepsDefaultPaint();
    testSliderStyleOverrideCanHideFocusRingAndStylePressed();
    testSliderDisabledStyleOverrideWinsAndClearRestoresDefault();
    testNestedButtonKeyboardFocusVisible();
    testFieldMouseFocusIsNotFocusVisible();
    testFieldKeyboardFocusVisible();
    testSelectStyleOverridePaintsCustomColorsAndPopupGeometry();
    testSelectPopupGeometryUsesPopupPlacementAdapter();
    testSelectPopupFlipsInsideBottomViewportAndAcceptsPointerSelection();
    testSelectEmptyStyleOverrideKeepsDefaultPaint();
    testSelectDefaultStatesUseSemanticThemeTokens();
    testSelectStyleOverrideCanHideFocusRingAndStylePressed();
    testSelectDisabledStyleOverrideWinsAndClearRestoresDefault();
    testTextFieldCaretEditingKeys();
    testTextFieldSingleLineEnterSubmitsWithoutEditing();
    testTextFieldSelectionEditingKeys();
    testTextFieldMouseDragSelection();
    testClipboardFailuresRemainInspectableAndPreserveInput();
    testTextFieldClipboardOperations();
    testTextFieldLongTextInputAndPastePreserveCompleteValue();
    testTextFieldClipboardKeyboardShortcuts();
    testTextFieldUndoRedoEditingPaths();
    testTextFieldUndoRedoTextInputAndBinding();
    testTextAreaSupportsMultilineEditingAndLineNavigation();
    testTextAreaControlEnterSubmitsWithoutEditing();
    testTextAreaOptionalEnterSubmitPreservesShiftEnterEditing();
    testTextAreaReadOnlyDocumentScrollsWithWheelAndKeyboard();
    testImageViewOwnsValidatedRgbaPixels();
    testImageViewSupportsActualSizeAndContentAlignment();
    testTextAreaLongDocumentMeasurementIsLinearAndCached();
    testTextFieldDisabledDoesNotEditOrCut();
    testTextFieldReadOnlyAllowsSelectionCopyAndNavigationButNotMutation();
    testTextFieldPasswordModeMasksDisplayOnly();
    testTextFieldHorizontalScrollClipsAndFollowsCaret();
    testTextFieldCaretBlinkPaintsAndHidesOnSchedule();
    testTextFieldFocusedEmptyHidesPlaceholderAndOffsetsCaret();
    testTextFieldStartsCaretBlinkWhenSchedulerArrivesAfterFocus();
    testTextFieldPasswordHorizontalScrollMasksAndClips();
    testTextFieldUsesMeasuredTextWidthsForCaretHitTesting();
    testTextFieldStyleOverridePaintsCustomColors();
    testTextFieldEmptyStyleOverrideKeepsDefaultPaint();
    testTextFieldStyleOverrideCanHideFocusRingAndStylePlaceholder();
    testTextFieldReadOnlyStyleOverridePaintsStateWithoutCaret();
    testCardDrawsConfiguredShadow();
    testFormFieldHelperErrorAndRequiredMarker();
    testFormFieldPropagatesAccessibilityToChild();
    testFormFieldStyleOverridePaintsCustomColors();
    testValidationMessageStyleOverridePaintsCustomColors();
    testFormFieldChildLayoutUsesLabelPaddingAndControlWidth();
    testWrapLaysOutRowsWithPaddingAndGaps();
    testDockViewLaysOutRegionsWithPaddingGapAndHiddenChild();
    testAppShellLaysOutProductRegionsAndCollapsibleSidebar();
    testProductShellComputesReusableRemoteClientLayout();
    testMaterial3TokensResolveStateLayersAndElevation();
    testAnimationTransitionsInterpolateAndComplete();
    testStyleSheetResolvesCssLikeSelectorsAndStates();
    testCompiledSelectorsPreserveMatchingAndSheetCopies();
    testStyleSheetParsesCssLikeRules();
    testStyleAdapterBuildsButtonAndTextFieldOverrides();
    testTextInputBridgeComputesHostEditorGeometryAndStates();
    testTitleBarBridgeComputesChromeGeometryAndStates();
    testSidebarNavBridgeComputesItemGeometryAndStates();
    testButtonBridgeComputesButtonGeometryAndStates();
    testStyleBoxPainterDrawsShadowFillBorderAndInset();
    testStyleBoxTransitionInterpolatesCommonVisualProperties();
    testCardCanPaintStyleBox();
    testToastPaintsAndDispatchesActions();
    testToastMissingGlobalRuleRetainsOpaqueSurfaceAndReadableMessage();
    testStatusStripActionStyleComesFromCss();
    testStateViewPaintsSemanticContentAndDispatchesAction();
    testStateViewCompactRecoveryAndKeyboard();
    testCardLaysOutContentWithPadding();
    testIconPrimitivesProvideReusableNativeShapes();
    testButtonSupportsLeadingContentAndTrailingMetadata();
    testButtonIndependentIconSizeAndGap();
    testFontFamilyCascadesAndSurvivesWindowChanges();
    testDisabledButtonOpacityCompositesTheWholeControl();
    testButtonSupportsLeadingAndTrailingIcons();
    testIconViewPaintsRegistryPrimitives();
    testIconViewGlyphSizeStaysCentredInStretchedFrame();
    testOpenSelectOwnsTooltipAndPaintBoundsOfItsPopup();
    testWindowTitleBarPaintsAndDispatchesChromeActions();
    testWindowTitleBarAdvancesAccessoryThemeTransition();
    testLabelStatusIndicatorFollowsContentAndReservesSpace();
    testLabelBoxPaddingBackgroundAndBorder();
    testWindowTitleBarAccessoryReceivesLayoutAndPointerInput();
    testNavItemPaintsSelectionAndDispatchesClick();
    testNavItemSupportsExplicitSelectionIndicatorColor();
    testNavItemHoverKeepsSemanticForegroundFallback();
    testSwitchStyleSheetOverridePaintsCheckedState();
    testTextFieldAffixIconsPaintAndOffsetText();
    testSidebarNavItemsRemainVisibleAfterHoverSweep();
    testSplitViewRatioGapPaddingAndHiddenChild();
    testSplitViewResizableDividerHonorsMinimumExtents();
    testSplitViewKeyboardCancellationAndDoubleClick();
    testScrollViewWheelClampsToContentBounds();
    testScrollViewNoOverflowDoesNotScrollOrPaintThumb();
    testScrollViewIgnoresWheelOutsideBounds();
    testPopupPlacementBottomStartUsesAnchorAndOffset();
    testPopupPlacementFlipsWhenBottomOverflows();
    testPopupPlacementShiftsInsideViewport();
    testPopupPlacementRightStartUsesAnchorAndOffset();
    testPopupPlacementRightStartFlipsWhenRightOverflows();
    testPopupPlacementLeftStartFlipsWhenLeftOverflows();
    testPopupPlacementClampsOversizedPopup();
    testDisabledDangerMenuUsesDisabledPresentationAndCannotActivate();
    testMenuClearItemsResetsDynamicContent();
    testPopupDrawsBoxShadowWhenElevated();
    testPopupOutsideHitTestFollowsClosePolicy();
    testClosedPopupIgnoresHiddenSyntheticAnchor();
    testPopupOutsidePointerPolicyCanBlockWithoutClosing();
    testPopupInteractionModesMapToPointerPolicyAndOverlayOptions();
    testPopupEscapeCloseFollowsClosePolicy();
    testPopupAdvancesContentAnimationsOnlyWhileOpen();
    testPopupMouseFocusHandoffDelegatesKeyboardAndRestoresChildFocus();
    testLogViewSelectionAndCopy();
    testSelectableLabelDragSelectAndCopy();

    if (failures != 0) {
        std::cerr << failures << " control behavior test(s) failed.\n";
        return 1;
    }

    std::cout << "Control behavior tests passed.\n";
    return 0;
}
