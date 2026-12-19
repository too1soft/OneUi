#include "../src/platform/linux/wheel_linux.h"
#include "internal/input_layout.h"
#include "oneui/controls/form_field.h"
#include "oneui/controls/popup.h"
#include "oneui/controls/terminal_view.h"
#include "oneui/controls/text_field.h"
#include "oneui/view.h"
#include <iostream>

using namespace oneui;
namespace {
int failures = 0;
void check(bool ok, const char* name) {
    std::cout << (ok ? "PASS " : "FAIL ") << name << '\n';
    if (!ok) ++failures;
}
bool same(Rect a, Rect b) {
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}
struct Target final : Widget {
    int clicks = 0;
    void paint(Canvas&) override {}
    bool onMouseDown(const MouseEvent&) override { return true; }
    bool onMouseUp(const MouseEvent&) override { ++clicks; return true; }
};
struct MenuBody final : View {
    int layouts = 0;
    float rowHeight = 32;
    std::shared_ptr<Target> first = std::make_shared<Target>(), second = std::make_shared<Target>();
    MenuBody() { add(first); add(second); setPreferredSize({200, 64}); }
    void resizeRows(float height) { rowHeight = height; setPreferredSize({200, height * 2}); }
    void layoutChildren() override {
        ++layouts;
        const auto r = frame();
        first->setFrame({r.x, r.y, r.width, rowHeight});
        second->setFrame({r.x, r.y + rowHeight, r.width, rowHeight});
    }
};
struct Anchor final : View {
    int layouts = 0;
    Anchor() { setPreferredSize({120, 35}); }
    void layoutChildren() override { ++layouts; }
};
auto openPopup(const std::shared_ptr<Widget>& content) {
    auto popup = std::make_shared<Popup>();
    popup->setAnchorRect(Rect{40, 20, 100, 30});
    popup->setViewport(Rect{0, 0, 640, 480});
    popup->setContent(content);
    popup->setOpen(true);
    return popup;
}
void click(Popup& popup, Point point) {
    popup.onMouseDown(MouseEvent{point});
    popup.onMouseUp(MouseEvent{point});
}
void deepMenuGeometry() {
    auto menu = std::make_shared<MenuBody>();
    auto popup = openPopup(menu);
    internal::InputLayoutSnapshot snapshot;
    snapshot.prepare(popup, {0, 0, 640, 480});
    const auto r = menu->frame();
    click(*popup, {r.x + 10, r.y + 48});
    check(r.width > 0 && menu->second->clicks == 1 && menu->first->clicks == 0,
        "first unpainted deep popup click reaches the intended menu item");

    // Start from valid old geometry, as a previously presented popup would.
    popup->setOpen(true);
    menu->setFrame(popup->resolvedContentRect().inset(popup->resolvedStyle().padding));
    menu->layoutSubtree();
    menu->resizeRows(64);
    snapshot.prepare(popup, {0, 0, 640, 480});
    const auto changed = menu->frame();
    const int before = menu->second->clicks;
    click(*popup, {changed.x + 10, changed.y + 96});
    check(menu->second->clicks == before + 1,
        "popup content mutation updates deep hit geometry before the next paint");

    popup->setOpen(false);
    const int layouts = menu->layouts;
    const Rect closed = menu->frame();
    menu->resizeRows(80);
    snapshot.prepare(popup, {0, 0, 640, 480});
    const Point contentPoint{closed.x + 10, closed.y + 96};
    const int clicks = menu->second->clicks;
    click(*popup, contentPoint);
    check(menu->layouts == layouts && same(menu->frame(), closed) &&
        menu->second->clicks == clicks && !popup->hitTest(contentPoint),
        "closed popup content is neither laid out nor hit");
}
void ownedAnchorGeometryAndReplacement() {
    auto anchor = std::make_shared<MenuBody>();
    auto popup = std::make_shared<Popup>();
    popup->setAnchor(anchor);
    internal::InputLayoutSnapshot snapshot;
    snapshot.prepare(popup, {0, 0, 640, 480});
    click(*popup, {10, 48});
    check(anchor->second->clicks == 1,
        "closed popup still lays out and routes its own deep anchor");
    auto replacement = std::make_shared<MenuBody>();
    anchor->setOnSizeChanged([&](Size) { popup->setAnchor(replacement); });
    snapshot.prepare(popup, {0, 0, 100, 80});
    click(*popup, {10, 48});
    check(popup->anchor() == replacement && replacement->second->clicks == 1,
        "owned anchor replacement during layout recovers before pointer routing");
}
void foreignAnchorIsNotAdopted() {
    struct Page final : View {
        void layoutChildren() override {
            children()[0]->setFrame({300, 40, 120, 35});
            children()[1]->setFrame({0, 0, 0, 0});
        }
    };
    for (const bool attachPageFirst : {false, true}) {
        auto page = std::make_shared<Page>();
        auto anchor = std::make_shared<Anchor>();
        auto popup = openPopup(std::make_shared<MenuBody>());
        if (attachPageFirst) page->add(anchor);
        popup->setAnchor(anchor);
        if (!attachPageFirst) page->add(anchor);
        page->add(popup);
        popup->clearAnchorRect();
        internal::InputLayoutSnapshot snapshot;
        snapshot.prepare(page, {0, 0, 640, 480});
        const Rect expected{300, 40, 120, 35};
        check(same(anchor->frame(), expected) && anchor->layouts == 1 &&
            popup->resolvedContentRect().x >= expected.x,
            "popup references a foreign page anchor without moving or traversing it twice");
        popup->setAnchorRect(Rect{500, 250, 1, 1});
        click(*popup, {510, 290});
        check(same(anchor->frame(), expected),
            "popup pointer routing also preserves foreign anchor geometry");
    }
}
void sizeObserverCanReplaceAndCloseContent() {
    auto oldBody = std::make_shared<MenuBody>(), replacement = std::make_shared<MenuBody>();
    auto popup = openPopup(oldBody);
    int changes = 0;
    oldBody->setOnSizeChanged([&](Size) {
        ++changes;
        popup->setContent(replacement);
        popup->setOpen(false);
    });
    internal::InputLayoutSnapshot snapshot;
    check(snapshot.prepare(popup, {0, 0, 640, 480}) && changes == 1 &&
        popup->content() == replacement && replacement->layouts == 0,
        "popup size observer can replace and close owned content safely");
    popup->setOpen(true);
    snapshot.prepare(popup, {0, 0, 640, 480});
    const auto r = replacement->frame();
    click(*popup, {r.x + 10, r.y + 48});
    check(replacement->second->clicks == 1,
        "replacement popup content recovers on reopening without paint");
}
void popupAndFormFieldForwardImeComposition() {
    // Case 1: direct TextField inside Popup (matches New Group & Terminal search popups).
    {
        auto field = std::make_shared<TextField>();
        field->setPreferredSize({180, 32});
        auto container = std::make_shared<View>();
        container->add(field);
        container->setPreferredSize({220, 60});
        auto popup = openPopup(container);
        popup->setCloseOnEscape(true);
        internal::InputLayoutSnapshot snapshot;
        snapshot.prepare(popup, {0, 0, 640, 480});
        field->setFrame({container->frame().x, container->frame().y, 180, 32});
        popup->onFocusChanged(true);
        check(popup->requestFocus(field.get(), true), "popup focuses direct TextField");
        const auto state = popup->textInputState();
        check(state.editable && state.identity == field.get(),
            "popup forwards textInputState for native IME");
        popup->setTextComposition(L"zhongwen", 8);
        check(popup->hasTextComposition(), "popup reports active IME preedit composition");
        KeyEvent esc{};
        esc.key = Key::Escape;
        esc.pressed = true;
        popup->onKeyDown(esc);
        check(popup->isOpen(), "Escape during active IME preedit does not close popup");
        check(popup->onTextCommitted(L"中文分组"), "popup forwards committed CJK text");
        popup->setTextComposition({}, 0);
        check(!popup->hasTextComposition() && field->text() == L"中文分组",
            "committed Chinese text lands in direct TextField inside Popup");
    }
    // Case 2: TextField wrapped in FormField inside Popup.
    {
        auto field = std::make_shared<TextField>();
        field->setPreferredSize({180, 32});
        auto formField = std::make_shared<FormField>();
        formField->setLabel(L"名称");
        formField->setChild(field);
        formField->setPreferredSize({200, 64});
        auto container = std::make_shared<View>();
        container->add(formField);
        container->setPreferredSize({220, 80});
        auto popup = openPopup(container);
        internal::InputLayoutSnapshot snapshot;
        snapshot.prepare(popup, {0, 0, 640, 480});
        formField->setFrame(container->frame());
        field->setFrame({container->frame().x, container->frame().y + 24, 180, 32});
        popup->onFocusChanged(true);
        check(popup->requestFocus(formField.get(), true), "popup focuses FormField wrapper");
        const auto state = popup->textInputState();
        check(state.editable && state.identity == field.get(),
            "popup + formField forward textInputState for native IME");
        popup->setTextComposition(L"sou", 3);
        check(popup->hasTextComposition() && formField->hasTextComposition(),
            "popup + formField report active IME preedit composition");
        check(popup->onTextCommitted(L"搜索"), "popup + formField forward committed CJK text");
        popup->setTextComposition({}, 0);
        check(!popup->hasTextComposition() && field->text() == L"搜索",
            "committed Chinese text lands in TextField inside Popup + FormField");
    }
}
void linuxMouseWheelNormalizesToSingleLogicalStep() {
    using namespace platform::linux_wheel;
    check(isWheelButton(4) && isWheelButton(5) && isWheelButton(6) && isWheelButton(7) &&
              !isWheelButton(1) && !isWheelButton(3),
          "X11 recognizes buttons 4..7 as wheel buttons without eating clicks");
    check(x11VerticalWheelSteps(4) == 1.0f && x11VerticalWheelSteps(5) == -1.0f &&
              x11VerticalWheelSteps(6) == 0.0f && x11VerticalWheelSteps(7) == 0.0f,
          "X11 vertical wheel normalizes to +-1.0 logical notch instead of +-40");

    WaylandWheelAccumulator wayland{};
    wayland.addDiscreteY(1);
    wayland.addAxisY(15.0);
    check(wayland.consumeFrameSteps() == -1.0f,
          "Wayland discrete physical wheel notch normalizes to -1.0 step regardless of 15px axis");
    wayland.addAxisY(-40.0);
    check(wayland.consumeFrameSteps() == 1.0f,
          "Wayland continuous touchpad 40 surface points normalize to +1.0 step");
    check(waylandLegacyAxisSteps(15.0) == -1.0f,
          "Wayland legacy pre-v5 axis normalizes 15 surface units to -1.0 step");

    TerminalView terminal;
    terminal.setFrame({0, 0, 320, 200});
    int scrolledRows = 0;
    terminal.setOnScroll([&](int rows) { scrolledRows += rows; });
    MouseWheelEvent upNotch{{20, 20}, x11VerticalWheelSteps(4)};
    terminal.onMouseWheel(upNotch);
    check(scrolledRows == 3,
          "TerminalView scrolls 3 rows per Linux wheel notch (matching Win32/macOS)");
}
} // namespace
int main() {
    deepMenuGeometry();
    ownedAnchorGeometryAndReplacement();
    foreignAnchorIsNotAdopted();
    sizeObserverCanReplaceAndCloseContent();
    popupAndFormFieldForwardImeComposition();
    linuxMouseWheelNormalizesToSingleLogicalStep();
    return failures ? 1 : 0;
}
