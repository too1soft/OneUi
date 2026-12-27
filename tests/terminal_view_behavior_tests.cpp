#include "oneui/error.h"
#include "../src/internal/animation_wake.h"
#include <stdexcept>
#include "oneui/controls/terminal_view.h"
#include "support/platform_keys.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

int failures = 0;

class RecordingCanvas final : public oneui::Canvas {
public:
    struct FillCall {
        oneui::Rect rect;
        oneui::Color color;
    };

    struct TextCall {
        std::wstring text;
        oneui::Rect rect;
        oneui::Color color;
        int weight = 400;
        oneui::TextFontFamily family = oneui::TextFontFamily::Default;
    };

    struct LineCall {
        oneui::Point from;
        oneui::Point to;
        oneui::Color color;
        float width = 1.0f;
    };

    void save() override {}
    void restore() override {}
    void clipRect(oneui::Rect) override {}
    std::optional<oneui::Rect> clipBounds() const override { return clipOverride; }
    void clear(oneui::Color) override {}
    void fillRect(oneui::Rect rect, oneui::Color color, float = 0.0f) override {
        ++fillCount;
        fills.push_back(FillCall{rect, color});
    }
    void strokeRect(oneui::Rect, oneui::Color, float, float = 1.0f) override { ++strokeCount; }
    int strokeCount = 0;
    void fillEllipse(oneui::Rect, oneui::Color) override {}
    void strokeEllipse(oneui::Rect, oneui::Color, float = 1.0f) override {}
    void drawLine(
        oneui::Point from,
        oneui::Point to,
        oneui::Color color,
        float width = 1.0f) override {
        ++lineCount;
        lines.push_back(LineCall{from, to, color, width});
    }
    void drawText(const std::wstring& text, oneui::Rect rect, oneui::Color color, float, oneui::TextAlign = oneui::TextAlign::Center) override {
        texts.push_back(TextCall{text, rect, color});
    }
    void drawTextStyled(const std::wstring& text, oneui::Rect rect, oneui::Color color, float, oneui::TextAlign = oneui::TextAlign::Center, int weight = 400) override {
        texts.push_back(TextCall{text, rect, color, weight});
    }
    void drawTextStyledWithFont(
        const std::wstring& text,
        oneui::Rect rect,
        oneui::Color color,
        float,
        oneui::TextAlign,
        oneui::TextFontFamily family,
        int weight = 400) override {
        texts.push_back(TextCall{text, rect, color, weight, family});
    }
    float measureTextWidth(const std::wstring&, float size, int = 400) const override { return size * 0.60f; }
    float measureTextWidthWithFont(
        const std::wstring&,
        float size,
        oneui::TextFontFamily family,
        int = 400) const override {
        lastMeasuredFamily = family;
        return size * 0.60f;
    }

    struct PathCall {
        oneui::CanvasPath path;
        oneui::Rect bounds;
        oneui::Color color;
    };

    void fillPathLinearGradient(
        const oneui::CanvasPath& path,
        oneui::Rect bounds,
        oneui::Color start,
        oneui::Color,
        float = 90.0f) override {
        filledPaths.push_back(PathCall{path, bounds, start});
    }

    int fillCount = 0;
    int lineCount = 0;
    std::optional<oneui::Rect> clipOverride;
    std::vector<FillCall> fills;
    std::vector<LineCall> lines;
    std::vector<PathCall> filledPaths;
    mutable oneui::TextFontFamily lastMeasuredFamily = oneui::TextFontFamily::Default;
    std::vector<TextCall> texts;
};

void expectEqual(const char* name, int actual, int expected) {
    if (actual != expected) {
        std::cerr << name << ": expected " << expected << ", got " << actual << '\n';
        ++failures;
    }
}

void expectNear(const char* name, float actual, float expected) {
    if (std::fabs(actual - expected) > 0.001f) {
        std::cerr << name << ": expected " << expected << ", got " << actual << '\n';
        ++failures;
    }
}

bool sameColor(oneui::Color left, oneui::Color right) {
    return left.r == right.r && left.g == right.g && left.b == right.b && left.a == right.a;
}

void testGridCopiesCellsAndCursor() {
    oneui::TerminalView terminal;
    terminal.setGrid(2, 3, {
        oneui::TerminalCell{L"A", {255, 0, 0, 255}, {0, 0, 0, 255}, oneui::TerminalCellBold},
        oneui::TerminalCell{L"中", {0, 255, 0, 255}, {0, 0, 0, 255}, oneui::TerminalCellWide},
        oneui::TerminalCell{L"", {0, 255, 0, 255}, {0, 0, 0, 255}, oneui::TerminalCellWideContinuation},
    });
    terminal.setCursor(oneui::TerminalCursor{1, 2, true});

    expectNear("terminal columns", terminal.gridSize().width, 3.0f);
    expectNear("terminal rows", terminal.gridSize().height, 2.0f);
    expectEqual("terminal fills omitted cells", static_cast<int>(terminal.cellCount()), 6);
    expectEqual("terminal first text", terminal.cellAt(0, 0)->text == L"A" ? 1 : 0, 1);
    expectEqual("terminal omitted cell is blank", terminal.cellAt(1, 2)->text.empty() ? 1 : 0, 1);
    expectEqual("terminal cursor visible", terminal.cursorState().visible ? 1 : 0, 1);
}

void testGridUpdatesOnlyRequestedCells() {
    oneui::TerminalView terminal;
    terminal.setGrid(1, 4, {
        oneui::TerminalCell{L"A"},
        oneui::TerminalCell{L"B"},
        oneui::TerminalCell{L"C"},
        oneui::TerminalCell{L"D"},
    });

    terminal.updateCells(1, {
        oneui::TerminalCell{L"X"},
        oneui::TerminalCell{L"Y"},
    });

    expectEqual("terminal partial update keeps prefix", terminal.cellAt(0, 0)->text == L"A" ? 1 : 0, 1);
    expectEqual("terminal partial update first cell", terminal.cellAt(0, 1)->text == L"X" ? 1 : 0, 1);
    expectEqual("terminal partial update second cell", terminal.cellAt(0, 2)->text == L"Y" ? 1 : 0, 1);
    expectEqual("terminal partial update keeps suffix", terminal.cellAt(0, 3)->text == L"D" ? 1 : 0, 1);

    terminal.updateCells(3, {
        oneui::TerminalCell{L"Z"},
        oneui::TerminalCell{L"ignored"},
    });
    expectEqual("terminal partial update clamps to grid", terminal.cellAt(0, 3)->text == L"Z" ? 1 : 0, 1);
    expectEqual("terminal partial update keeps cell count", static_cast<int>(terminal.cellCount()), 4);
}

void testPaintHonorsWideCellsStylesAndCursor() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{5.0f, 8.0f, 300.0f, 160.0f});
    terminal.setFontSize(20.0f);
    terminal.setGrid(1, 3, {
        oneui::TerminalCell{L"A", {250, 250, 250, 255}, {20, 24, 36, 255}, oneui::TerminalCellBold | oneui::TerminalCellUnderline},
        oneui::TerminalCell{L"中", {240, 200, 80, 255}, {20, 24, 36, 255}, oneui::TerminalCellWide},
        oneui::TerminalCell{L"", {240, 200, 80, 255}, {20, 24, 36, 255}, oneui::TerminalCellWideContinuation},
    });
    terminal.setCursor(oneui::TerminalCursor{0, 1, true});
    terminal.onFocusChanged(true);
    oneui::TerminalViewport viewport{};
    int viewportChanges = 0;
    terminal.setOnViewportChanged([&](oneui::TerminalViewport value) {
        viewport = value;
        ++viewportChanges;
    });

    RecordingCanvas canvas;
    terminal.paint(canvas);

    expectEqual("terminal paints one glyph per non-continuation cell", static_cast<int>(canvas.texts.size()), 2);
    expectEqual("terminal bold weight", canvas.texts.front().weight, 700);
    expectEqual(
        "terminal uses monospace font",
        canvas.texts.front().family == oneui::TextFontFamily::Monospace ? 1 : 0,
        1);
    expectEqual(
        "terminal measures monospace font",
        canvas.lastMeasuredFamily == oneui::TextFontFamily::Monospace ? 1 : 0,
        1);
    expectNear("terminal wide glyph width", canvas.texts.back().rect.width, 24.0f);
    expectEqual("terminal underline painted", canvas.lineCount, 1);
    expectEqual("terminal paints background and cursor", canvas.fillCount >= 2 ? 1 : 0, 1);
    expectEqual("terminal reports viewport once", viewportChanges, 1);
    expectEqual("terminal viewport columns", viewport.columns, 25);
    expectEqual("terminal viewport rows", viewport.rows, 6);

    terminal.paint(canvas);
    expectEqual("terminal suppresses duplicate viewport", viewportChanges, 1);
}

void testViewportIgnoresTransientCollapsedLayout() {
    oneui::TerminalView terminal;
    terminal.setFontSize(20.0f);
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 300.0f, 160.0f});
    terminal.setGrid(1, 1, {oneui::TerminalCell{L"A"}});

    std::vector<oneui::TerminalViewport> changes;
    terminal.setOnViewportChanged(
        [&changes](oneui::TerminalViewport viewport) { changes.push_back(viewport); });

    RecordingCanvas canvas;
    terminal.paint(canvas);
    expectEqual("terminal reports initial stable viewport", static_cast<int>(changes.size()), 1);
    const auto stable = changes.back();
    expectEqual("terminal initial viewport is wider than one cell", stable.columns > 1 ? 1 : 0, 1);
    expectEqual("terminal initial viewport is taller than one cell", stable.rows > 1 ? 1 : 0, 1);

    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 0.0f, 0.0f});
    terminal.paint(canvas);
    expectEqual(
        "terminal ignores zero-sized transitional layout",
        static_cast<int>(changes.size()),
        1);

    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 4.0f, 4.0f});
    terminal.paint(canvas);
    expectEqual(
        "terminal ignores layout smaller than one complete cell",
        static_cast<int>(changes.size()),
        1);

    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 120.0f});
    terminal.paint(canvas);
    expectEqual("terminal reports the next stable viewport", static_cast<int>(changes.size()), 2);
    expectEqual(
        "terminal restored viewport differs from the initial viewport",
        changes.back().columns != stable.columns || changes.back().rows != stable.rows ? 1 : 0,
        1);
}

void testPaintBatchesCompatibleAsciiCellsIntoRuns() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 300.0f, 80.0f});
    terminal.setFontSize(20.0f);
    const oneui::Color first{220, 226, 240, 255};
    const oneui::Color second{80, 180, 255, 255};
    const oneui::Color background{20, 24, 36, 255};
    terminal.setGrid(1, 6, {
        oneui::TerminalCell{L"A", first, background},
        oneui::TerminalCell{L"B", first, background},
        oneui::TerminalCell{L"C", first, background},
        oneui::TerminalCell{L"D", second, background},
        oneui::TerminalCell{L"E", second, background},
        oneui::TerminalCell{L"F", second, background},
    });
    terminal.setCursor(oneui::TerminalCursor{0, 0, false});

    RecordingCanvas canvas;
    terminal.paint(canvas);

    expectEqual("terminal batches ASCII cells by paint style", static_cast<int>(canvas.texts.size()), 2);
    expectEqual("terminal first ASCII run keeps text", canvas.texts.front().text == L"ABC" ? 1 : 0, 1);
    expectEqual("terminal second ASCII run keeps text", canvas.texts.back().text == L"DEF" ? 1 : 0, 1);
    expectNear("terminal ASCII run spans whole cell range", canvas.texts.front().rect.width, 36.0f);
}

void testLineNumbersAndLetterSpacingShareTerminalGeometry() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{10.0f, 20.0f, 300.0f, 80.0f});
    terminal.setFontSize(20.0f);
    terminal.setLetterSpacing(2.0f);
    terminal.setLineNumbersVisible(true);
    terminal.setFirstVisibleLineNumber(98);
    terminal.setGrid(2, 3, {
        oneui::TerminalCell{L"A"},
        oneui::TerminalCell{L"B"},
        oneui::TerminalCell{L"C"},
        oneui::TerminalCell{L"D"},
        oneui::TerminalCell{L"E"},
        oneui::TerminalCell{L"F"},
    });
    terminal.setCursor(oneui::TerminalCursor{0, 2, true});
    oneui::TerminalViewport viewport{};
    terminal.setOnViewportChanged([&](oneui::TerminalViewport value) { viewport = value; });

    RecordingCanvas canvas;
    terminal.paint(canvas);

    const auto line98 = std::find_if(
        canvas.texts.begin(), canvas.texts.end(),
        [](const RecordingCanvas::TextCall& call) { return call.text == L"98"; });
    const auto glyphA = std::find_if(
        canvas.texts.begin(), canvas.texts.end(),
        [](const RecordingCanvas::TextCall& call) { return call.text == L"A"; });
    const auto glyphB = std::find_if(
        canvas.texts.begin(), canvas.texts.end(),
        [](const RecordingCanvas::TextCall& call) { return call.text == L"B"; });
    expectEqual("terminal paints first physical line number", line98 != canvas.texts.end(), 1);
    expectEqual("terminal paints cells after the gutter", glyphA != canvas.texts.end(), 1);
    expectEqual("terminal paints spaced cells independently", glyphB != canvas.texts.end(), 1);
    if (line98 != canvas.texts.end() && glyphA != canvas.texts.end() && glyphB != canvas.texts.end()) {
        expectEqual("terminal gutter precedes content", glyphA->rect.x > line98->rect.x, 1);
        expectNear("terminal letter spacing advances the next cell", glyphB->rect.x - glyphA->rect.x, 14.0f);
    }
    expectEqual("terminal gutter reduces reported columns", viewport.columns, 17);

    const oneui::Rect caret = terminal.textInputCaretRect();
    expectNear("terminal caret includes line-number gutter", caret.x, 90.0f);

    oneui::TerminalPointerEvent pointer{};
    terminal.setOnPointer([&](const oneui::TerminalPointerEvent& event) { pointer = event; });
    terminal.setMouseReporting(true);
    terminal.onMouseDown(oneui::MouseEvent{{glyphB->rect.x + 2.0f, 24.0f}, oneui::MouseButton::Left});
    expectEqual("terminal pointer columns share gutter geometry", pointer.column, 1);
}

void testPaintsExtendedDecorationsWithoutExposingConcealedText() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 180.0f, 40.0f});
    terminal.setFontSize(20.0f);
    terminal.setCursor(oneui::TerminalCursor{0, 0, false});

    oneui::TerminalCell doubleUnderline{L"A"};
    doubleUnderline.underlineStyle = oneui::TerminalUnderlineStyle::Double;
    doubleUnderline.underlineColor = oneui::Color{12, 34, 56, 255};
    doubleUnderline.underlineColorSet = true;
    oneui::TerminalCell curlyUnderline{L"B"};
    curlyUnderline.underlineStyle = oneui::TerminalUnderlineStyle::Curly;
    oneui::TerminalCell dottedStrike{L"C"};
    dottedStrike.underlineStyle = oneui::TerminalUnderlineStyle::Dotted;
    dottedStrike.style = oneui::TerminalCellStrikethrough;
    oneui::TerminalCell dashedOverline{L"D"};
    dashedOverline.underlineStyle = oneui::TerminalUnderlineStyle::Dashed;
    dashedOverline.style = oneui::TerminalCellOverline;
    oneui::TerminalCell concealed{L"E"};
    concealed.style = oneui::TerminalCellConceal;
    terminal.setGrid(
        1,
        5,
        {doubleUnderline, curlyUnderline, dottedStrike, dashedOverline, concealed});

    RecordingCanvas canvas;
    terminal.paint(canvas);
    expectEqual("terminal conceal suppresses only the glyph", static_cast<int>(canvas.texts.size()), 4);
    expectEqual("terminal extended decorations emit native strokes", canvas.lineCount > 8 ? 1 : 0, 1);
    const bool usesExplicitUnderlineColor = std::any_of(
        canvas.lines.begin(),
        canvas.lines.end(),
        [](const RecordingCanvas::LineCall& call) {
            return sameColor(call.color, oneui::Color{12, 34, 56, 255});
        });
    expectEqual("terminal underline keeps its explicit color", usesExplicitUnderlineColor ? 1 : 0, 1);

    terminal.selectAll();
    expectEqual("terminal conceal remains copyable", terminal.selectedText() == L"ABCDE" ? 1 : 0, 1);
}

void testTextBlinkUsesTheSharedAnimationScheduler() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 40.0f});
    terminal.setFontSize(20.0f);
    terminal.setCursor(oneui::TerminalCursor{0, 0, false});
    oneui::TerminalCell slowBlink{L"S"};
    slowBlink.style = oneui::TerminalCellBlinkSlow;
    oneui::TerminalCell rapidBlink{L"R"};
    rapidBlink.style = oneui::TerminalCellBlinkRapid;
    terminal.setGrid(1, 2, {slowBlink, rapidBlink});

    int animationSchedules = 0;
    terminal.setAnimationScheduler([&] { ++animationSchedules; });
    expectEqual("terminal blink schedules native animation", animationSchedules, 1);
    expectEqual("terminal blink keeps animation alive", terminal.tickAnimations(1000.0) ? 1 : 0, 1);
    {
        oneui::internal::AnimationWakeScope wake;
        expectEqual("terminal can sleep between cell blinks", terminal.tickAnimations(1000.0), 0);
        expectEqual("terminal chooses the earliest cell change", static_cast<int>(wake.dueMs()), 1250);
    }

    RecordingCanvas visibleCanvas;
    terminal.paint(visibleCanvas);
    expectEqual("terminal blink starts visible", static_cast<int>(visibleCanvas.texts.size()), 1);
    expectEqual(
        "terminal visible blink cells remain batchable",
        visibleCanvas.texts.front().text == L"SR" ? 1 : 0,
        1);

    terminal.tickAnimations(1600.0);
    RecordingCanvas slowHiddenCanvas;
    terminal.paint(slowHiddenCanvas);
    expectEqual("terminal slow blink hides independently", static_cast<int>(slowHiddenCanvas.texts.size()), 1);

    terminal.tickAnimations(1800.0);
    RecordingCanvas bothHiddenCanvas;
    terminal.paint(bothHiddenCanvas);
    expectEqual("terminal rapid blink uses its own phase", static_cast<int>(bothHiddenCanvas.texts.size()), 0);
}

void testPaintVisitsOnlyCellsInsideTheDirtyClip() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 80.0f});
    terminal.setFontSize(10.0f);
    terminal.setGrid(3, 6, {
        oneui::TerminalCell{L"a"}, oneui::TerminalCell{L"b"}, oneui::TerminalCell{L"c"},
        oneui::TerminalCell{L"d"}, oneui::TerminalCell{L"e"}, oneui::TerminalCell{L"f"},
        oneui::TerminalCell{L"g"}, oneui::TerminalCell{L"h"}, oneui::TerminalCell{L"i"},
        oneui::TerminalCell{L"j"}, oneui::TerminalCell{L"k"}, oneui::TerminalCell{L"l"},
        oneui::TerminalCell{L"m"}, oneui::TerminalCell{L"n"}, oneui::TerminalCell{L"o"},
        oneui::TerminalCell{L"p"}, oneui::TerminalCell{L"q"}, oneui::TerminalCell{L"r"},
    });
    terminal.setCursor(oneui::TerminalCursor{0, 0, false});

    RecordingCanvas canvas;
    canvas.clipOverride = oneui::Rect{12.0f, 13.0f, 6.0f, 13.0f};
    terminal.paint(canvas);

    expectEqual("terminal dirty clip paints one text run", static_cast<int>(canvas.texts.size()), 1);
    expectEqual("terminal dirty clip visits the intersecting cell", canvas.texts.front().text == L"i" ? 1 : 0, 1);
    expectNear("terminal dirty clip clears only damaged width", canvas.fills.front().rect.width, 6.0f);
    expectNear("terminal dirty clip clears only damaged height", canvas.fills.front().rect.height, 13.0f);
}

void testLineHeightAndCursorStylesAreNativeMetrics() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 120.0f});
    terminal.setFontSize(20.0f);
    terminal.setLineHeight(1.5f);
    terminal.setGrid(3, 4, {
        oneui::TerminalCell{L"A"},
    });
    terminal.setCursor(oneui::TerminalCursor{1, 1, true});

    oneui::TerminalViewport viewport{};
    terminal.setOnViewportChanged([&](oneui::TerminalViewport value) { viewport = value; });
    RecordingCanvas inactiveCanvas;
    terminal.paint(inactiveCanvas);
    expectEqual("inactive terminal uses an outline cursor", inactiveCanvas.strokeCount, 1);
    terminal.onFocusChanged(true);
    RecordingCanvas blockCanvas;
    terminal.paint(blockCanvas);
    expectEqual("focused terminal does not draw an outline cursor", blockCanvas.strokeCount, 0);
    expectNear("terminal configurable line height updates caret", terminal.textInputCaretRect().height, 30.0f);
    expectEqual("terminal configurable line height updates viewport", viewport.rows, 4);
    expectEqual("terminal block cursor fills its cell", blockCanvas.fillCount >= 2 ? 1 : 0, 1);

    terminal.setCursorStyle(oneui::TerminalCursorStyle::Bar);
    RecordingCanvas barCanvas;
    terminal.paint(barCanvas);
    expectEqual("terminal bar cursor uses a native stroke", barCanvas.lineCount, 1);

    terminal.setCursorStyle(oneui::TerminalCursorStyle::Underline);
    RecordingCanvas underlineCanvas;
    terminal.paint(underlineCanvas);
    expectEqual("terminal underline cursor uses a native stroke", underlineCanvas.lineCount, 1);

    int animationSchedules = 0;
    terminal.onFocusChanged(true);
    terminal.setAnimationScheduler([&] { ++animationSchedules; });
    expectEqual("terminal focused blinking cursor schedules frames", animationSchedules, 1);
    expectEqual("terminal blinking cursor keeps animation alive", terminal.tickAnimations(0.0) ? 1 : 0, 1);
}

void testTerminalUpdatesInvalidateOnlyDirtyCells() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{10.0f, 20.0f, 120.0f, 90.0f});
    terminal.setFontSize(20.0f);
    terminal.setGrid(3, 4, {});
    terminal.setCursor(oneui::TerminalCursor{0, 0, true});
    RecordingCanvas canvas;
    terminal.paint(canvas);

    int fullInvalidations = 0;
    std::vector<oneui::Rect> dirtyRects;
    terminal.setInvalidator([&] { ++fullInvalidations; });
    terminal.setRectInvalidator([&](oneui::Rect rect) { dirtyRects.push_back(rect); });
    const auto originalMeasure = terminal.measureRevision();

    terminal.updateCells(5, {
        oneui::TerminalCell{L"X"},
        oneui::TerminalCell{L"Y"},
    });
    expectEqual("terminal cell update avoids full invalidation", fullInvalidations, 0);
    expectEqual("terminal cell update emits one dirty rectangle", static_cast<int>(dirtyRects.size()), 1);
    if (!dirtyRects.empty()) {
        expectNear("terminal dirty rectangle starts at changed column", dirtyRects.front().x, 22.0f);
        expectNear("terminal dirty rectangle spans changed cells", dirtyRects.front().width, 24.0f);
        expectNear("terminal dirty rectangle starts at changed row", dirtyRects.front().y, 46.0f);
    }

    dirtyRects.clear();
    terminal.updateCells(5, {
        oneui::TerminalCell{L"X"},
        oneui::TerminalCell{L"Y"},
    });
    expectEqual("terminal unchanged cells skip invalidation", static_cast<int>(dirtyRects.size()), 0);

    dirtyRects.clear();
    terminal.setCursor(oneui::TerminalCursor{2, 3, true});
    expectEqual("terminal cursor movement invalidates old and new cells", static_cast<int>(dirtyRects.size()), 2);
    expectEqual("terminal cursor movement avoids full invalidation", fullInvalidations, 0);
    terminal.setScrollback(100, 0);
    expectEqual("terminal output, cursor and scrollbar do not invalidate layout",
        terminal.measureRevision() == originalMeasure, true);
    terminal.setFontSize(22.0f);
    expectEqual("terminal font changes still invalidate layout",
        terminal.measureRevision() != originalMeasure, true);
}

void testSelectionInvalidatesOnlyItsChangedCells() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{10.0f, 20.0f, 180.0f, 40.0f});
    terminal.setFontSize(20.0f);
    terminal.setGrid(1, 10, {});
    terminal.setCursor(oneui::TerminalCursor{0, 0, false});
    RecordingCanvas canvas;
    terminal.paint(canvas);

    int fullInvalidations = 0;
    std::vector<oneui::Rect> dirtyRects;
    terminal.setInvalidator([&] { ++fullInvalidations; });
    terminal.setRectInvalidator([&](oneui::Rect rect) { dirtyRects.push_back(rect); });

    terminal.setSelection(0, 1, 0, 4);
    expectEqual("terminal selection avoids full invalidation", fullInvalidations, 0);
    expectEqual("terminal selection invalidates its initial range", static_cast<int>(dirtyRects.size()), 1);
    if (!dirtyRects.empty()) {
        expectNear("terminal selection starts at selected column", dirtyRects.front().x, 22.0f);
        expectNear("terminal selection spans selected columns", dirtyRects.front().width, 36.0f);
    }

    dirtyRects.clear();
    terminal.setSelection(0, 1, 0, 6);
    expectEqual("terminal selection extension invalidates one edge", static_cast<int>(dirtyRects.size()), 1);
    if (!dirtyRects.empty()) {
        expectNear("terminal selection extension starts at old edge", dirtyRects.front().x, 58.0f);
        expectNear("terminal selection extension spans only new cells", dirtyRects.front().width, 24.0f);
    }

    dirtyRects.clear();
    terminal.clearSelection();
    expectEqual("terminal selection clear avoids full invalidation", fullInvalidations, 0);
    expectEqual("terminal selection clear repaints old range", static_cast<int>(dirtyRects.size()), 1);
}

void testTextAndRawKeyCallbacksStaySeparate() {
    oneui::TerminalView terminal;
    std::wstring typed;
    std::vector<oneui::KeyEvent> keys;
    terminal.setOnTextInput([&](const std::wstring& text) { typed += text; });
    terminal.setOnRawKey([&](const oneui::KeyEvent& event) { keys.push_back(event); });

    oneui::KeyEvent down;
    down.virtualKey = 0x0D;
    down.pressed = true;
    terminal.onKeyDown(down);
    terminal.onKeyUp(down);
    terminal.onTextInput(L'你');

    expectEqual("terminal text callback", typed == L"你" ? 1 : 0, 1);
    expectEqual("terminal raw key callbacks", static_cast<int>(keys.size()), 2);
    expectEqual("terminal key up marked released", keys.back().pressed ? 1 : 0, 0);
}

void testCommittedUnicodeAndImeCaretStayCellAligned() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{5.0f, 8.0f, 300.0f, 160.0f});
    terminal.setFontSize(20.0f);
    terminal.setGrid(2, 3, {});
    terminal.setCursor(oneui::TerminalCursor{1, 2, true});

    std::wstring typed;
    terminal.setOnTextInput([&](const std::wstring& text) { typed = text; });
    const std::wstring nonBmp{static_cast<wchar_t>(0xD83D), static_cast<wchar_t>(0xDE80)};
    expectEqual("terminal accepts committed Unicode text", terminal.onTextInputText(nonBmp) ? 1 : 0, 1);
    expectEqual("terminal preserves surrogate pair in one callback", typed == nonBmp ? 1 : 0, 1);

    RecordingCanvas canvas;
    terminal.paint(canvas);
    const oneui::Rect caret = terminal.textInputCaretRect();
    expectNear("terminal IME caret x follows cursor column", caret.x, 29.0f);
    expectNear("terminal IME caret y follows cursor row", caret.y, 34.0f);
    expectNear("terminal IME caret width matches cell", caret.width, 12.0f);
    expectNear("terminal IME caret height matches cell", caret.height, 26.0f);
}

void testEmojiClustersWideCellsAndSelectionStayAligned() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 40.0f});
    terminal.setFontSize(20.0f);
    const std::wstring technologist = L"\U0001F469\u200D\U0001F4BB";
    const std::wstring combining = L"e\u0301";
    const std::wstring emojiPresentation = L"\u2708\uFE0F";
    terminal.setGrid(1, 6, {
        oneui::TerminalCell{
            technologist,
            {220, 226, 240, 255},
            {20, 24, 36, 255},
            oneui::TerminalCellWide,
        },
        oneui::TerminalCell{
            L"",
            {220, 226, 240, 255},
            {20, 24, 36, 255},
            oneui::TerminalCellWideContinuation,
        },
        oneui::TerminalCell{combining},
        oneui::TerminalCell{
            emojiPresentation,
            {220, 226, 240, 255},
            {20, 24, 36, 255},
            oneui::TerminalCellWide,
        },
        oneui::TerminalCell{
            L"",
            {220, 226, 240, 255},
            {20, 24, 36, 255},
            oneui::TerminalCellWideContinuation,
        },
        oneui::TerminalCell{L"A"},
    });
    terminal.setCursor(oneui::TerminalCursor{0, 5, true});

    RecordingCanvas canvas;
    terminal.paint(canvas);
    expectEqual("terminal paints each Emoji cluster once", static_cast<int>(canvas.texts.size()), 4);
    expectEqual("terminal keeps ZWJ Emoji text", canvas.texts[0].text == technologist ? 1 : 0, 1);
    expectNear("terminal ZWJ Emoji spans two cells", canvas.texts[0].rect.width, 24.0f);
    expectEqual("terminal keeps combining text in one cell", canvas.texts[1].text == combining ? 1 : 0, 1);
    expectEqual(
        "terminal keeps Emoji presentation selector",
        canvas.texts[2].text == emojiPresentation ? 1 : 0,
        1);
    expectNear("terminal Emoji presentation spans two cells", canvas.texts[2].rect.width, 24.0f);

    terminal.selectAll();
    expectEqual(
        "terminal Emoji selection skips continuation cells",
        terminal.selectedText() == technologist + combining + emojiPresentation + L"A" ? 1 : 0,
        1);
}

void testFontSizeMatrixKeepsViewportCaretAndWideCellsAligned() {
    for (float fontSize : {9.0f, 13.0f, 18.0f, 28.0f}) {
        oneui::TerminalView terminal;
        terminal.setFrame(oneui::Rect{11.0f, 17.0f, 720.0f, 360.0f});
        terminal.setFontSize(fontSize);
        terminal.setLineHeight(1.30f);
        std::vector<oneui::TerminalCell> cells(4 * 20);
        cells[0] = oneui::TerminalCell{
            L"中",
            {220, 226, 240, 255},
            {20, 24, 36, 255},
            oneui::TerminalCellWide,
        };
        cells[1] = oneui::TerminalCell{
            L"",
            {220, 226, 240, 255},
            {20, 24, 36, 255},
            oneui::TerminalCellWideContinuation,
        };
        terminal.setGrid(4, 20, std::move(cells));
        terminal.setCursor(oneui::TerminalCursor{2, 7, true});
        oneui::TerminalViewport viewport{};
        terminal.setOnViewportChanged([&](oneui::TerminalViewport value) { viewport = value; });

        RecordingCanvas canvas;
        terminal.paint(canvas);
        const float cellWidth = fontSize * 0.60f;
        const float cellHeight = std::max(fontSize * 1.30f, fontSize + 2.0f);
        const oneui::Rect caret = terminal.textInputCaretRect();
        expectNear("terminal zoom caret x", caret.x, 11.0f + cellWidth * 7.0f);
        expectNear("terminal zoom caret y", caret.y, 17.0f + cellHeight * 2.0f);
        expectNear("terminal zoom caret width", caret.width, cellWidth);
        expectNear("terminal zoom caret height", caret.height, cellHeight);
        expectEqual(
            "terminal zoom viewport columns",
            viewport.columns,
            static_cast<int>(std::floor(720.0f / cellWidth)));
        expectEqual(
            "terminal zoom viewport rows",
            viewport.rows,
            static_cast<int>(std::floor(360.0f / cellHeight)));
        expectNear("terminal zoom keeps wide cell geometry", canvas.texts.front().rect.width, cellWidth * 2.0f);

        terminal.setSelection(0, 0, 0, 2);
        expectEqual("terminal zoom keeps wide selection", terminal.selectedText() == L"中" ? 1 : 0, 1);
    }
}

void testLargeGridPaintingRemainsBoundedByTheDirtyClip() {
    constexpr std::uint16_t rows = 2'000;
    constexpr std::uint16_t columns = 120;
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 960.0f, 640.0f});
    terminal.setFontSize(13.0f);
    std::vector<oneui::TerminalCell> cells(static_cast<std::size_t>(rows) * columns);
    const std::size_t target = static_cast<std::size_t>(2) * columns + 8;
    cells[target] = oneui::TerminalCell{L"X"};
    terminal.setGrid(rows, columns, std::move(cells));
    terminal.setCursor(oneui::TerminalCursor{0, 0, false});

    RecordingCanvas canvas;
    const float cellWidth = 13.0f * 0.60f;
    const float cellHeight = 13.0f * 1.30f;
    canvas.clipOverride = oneui::Rect{
        cellWidth * 8.0f,
        cellHeight * 2.0f,
        cellWidth,
        cellHeight,
    };
    terminal.paint(canvas);
    expectEqual("terminal large grid paints only clipped text", static_cast<int>(canvas.texts.size()), 1);
    expectEqual("terminal large grid clipped glyph", canvas.texts.front().text == L"X" ? 1 : 0, 1);
    expectEqual("terminal large grid keeps requested cells", static_cast<int>(terminal.cellCount()), rows * columns);
}

void testStyleBoxControlsTerminalVisualTokens() {
    oneui::TerminalView terminal;
    oneui::StyleBox style;
    style.background.color = oneui::Color{11, 17, 29, 255};
    style.foreground = oneui::Color{209, 216, 235, 255};
    style.caretColor = oneui::Color{132, 145, 255, 255};
    style.selectionColor = oneui::Color{63, 69, 112, 255};
    style.fontSize = 17.0f;
    terminal.setStyleBox(style);
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 80.0f, 30.0f});
    terminal.setGrid(1, 1, {oneui::TerminalCell{L"A"}});
    terminal.setCursor(oneui::TerminalCursor{0, 0, false});
    terminal.setSelection(0, 0, 0, 1);

    RecordingCanvas canvas;
    terminal.paint(canvas);
    expectNear("terminal style box font size", terminal.fontSize(), 17.0f);
    expectEqual(
        "terminal style box paints background",
        !canvas.fills.empty() && sameColor(canvas.fills.front().color, *style.background.color) ? 1 : 0,
        1);
    expectEqual(
        "terminal style box paints selection",
        canvas.fills.size() >= 2 && sameColor(canvas.fills[1].color, *style.selectionColor) ? 1 : 0,
        1);
}

void testClipboardFailureKeepsTerminalSelectionAndDoesNotSendInput() {
    struct FailingClipboard final : oneui::Clipboard {
        void setText(std::wstring) override { throw std::runtime_error("clipboard is busy"); }
        std::wstring text() const override { throw 7; }
    };
    oneui::TerminalView terminal;
    terminal.setGrid(1, 2, {oneui::TerminalCell{L"A"}, oneui::TerminalCell{L"B"}});
    terminal.selectAll();
    terminal.setClipboard(std::make_shared<FailingClipboard>());
    int sent = 0;
    terminal.setOnPaste([&](const std::wstring&) { ++sent; });
    oneui::clearError();
    expectEqual("clipboard copy fails", terminal.copySelectionToClipboard(), 0);
    expectEqual("clipboard copy is inspectable", static_cast<int>(oneui::lastErrorCode()), static_cast<int>(oneui::ErrorCode::OperationFailed));
    expectEqual("clipboard copy retains selection", terminal.hasSelection(), 1);
    oneui::clearError();
    expectEqual("clipboard paste fails", terminal.pasteFromClipboard(), 0);
    expectEqual("nonstandard clipboard failure classified", static_cast<int>(oneui::lastErrorCode()), static_cast<int>(oneui::ErrorCode::UnknownException));
    expectEqual("clipboard paste does not send input", sent, 0);
    expectEqual("clipboard paste retains selection", terminal.hasSelection(), 1);
    oneui::clearError();
}

void testSelectionCopyPasteAndTerminalShortcuts() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 80.0f});
    terminal.setFontSize(20.0f);
    terminal.setGrid(2, 5, {
        oneui::TerminalCell{L"A"},
        oneui::TerminalCell{
            L"中",
            {220, 226, 240, 255},
            {20, 24, 36, 255},
            oneui::TerminalCellWide,
        },
        oneui::TerminalCell{
            L"",
            {220, 226, 240, 255},
            {20, 24, 36, 255},
            oneui::TerminalCellWideContinuation,
        },
        oneui::TerminalCell{},
        oneui::TerminalCell{},
        oneui::TerminalCell{L"B"},
        oneui::TerminalCell{L"C"},
        oneui::TerminalCell{},
        oneui::TerminalCell{},
        oneui::TerminalCell{},
    });
    auto clipboard = std::make_shared<oneui::MemoryClipboard>();
    terminal.setClipboard(clipboard);
    std::wstring pasted;
    int rawKeyCount = 0;
    terminal.setOnPaste([&](const std::wstring& text) { pasted = text; });
    terminal.setOnRawKey([&](const oneui::KeyEvent&) { ++rawKeyCount; });

    RecordingCanvas canvas;
    terminal.paint(canvas);
    terminal.onMouseDown(oneui::MouseEvent{{0.0f, 8.0f}, oneui::MouseButton::Left});
    terminal.onMouseMove(oneui::MouseEvent{{36.0f, 8.0f}, oneui::MouseButton::Left});
    terminal.onMouseUp(oneui::MouseEvent{{36.0f, 8.0f}, oneui::MouseButton::Left});
    expectEqual("terminal drag creates selection", terminal.hasSelection() ? 1 : 0, 1);
    expectEqual("terminal selection skips wide continuation", terminal.selectedText() == L"A中" ? 1 : 0, 1);

    auto copy = oneui::test::terminalClipboardKey(oneui::Key::C);
    terminal.onKeyDown(copy);
    expectEqual("terminal copy shortcut writes clipboard", clipboard->text() == L"A中" ? 1 : 0, 1);
    expectEqual("terminal copy shortcut is not forwarded", rawKeyCount, 0);

    oneui::KeyEvent interrupt;
    interrupt.key = oneui::Key::C;
    interrupt.control = true;
    terminal.onKeyDown(interrupt);
    expectEqual("terminal ctrl-c remains a raw terminal key", rawKeyCount, 1);

    clipboard->setText(L"echo 你好");
    auto paste = oneui::test::terminalClipboardKey(oneui::Key::V);
    terminal.onKeyDown(paste);
    expectEqual("terminal paste uses dedicated callback", pasted == L"echo 你好" ? 1 : 0, 1);
    expectEqual("terminal paste shortcut is not forwarded", rawKeyCount, 1);
    expectEqual("terminal paste clears the previous selection", terminal.hasSelection() ? 1 : 0, 0);

    terminal.selectAll();
    expectEqual("terminal select all trims blank cell padding", terminal.selectedText() == L"A中\r\nBC" ? 1 : 0, 1);
    terminal.setGrid(3, 5, {});
    expectEqual("terminal resize clears stale selection", terminal.hasSelection() ? 1 : 0, 0);
}

void testInputClearsSelectionWithoutBreakingModifierShortcuts() {
    oneui::TerminalView terminal;
    terminal.setGrid(1, 4, {
        oneui::TerminalCell{L"t"}, oneui::TerminalCell{L"e"},
        oneui::TerminalCell{L"s"}, oneui::TerminalCell{L"t"},
    });
    auto clipboard = std::make_shared<oneui::MemoryClipboard>();
    terminal.setClipboard(clipboard);
    terminal.selectAll();

    oneui::KeyEvent control;
    control.virtualKey = 0x11;
    control.control = true;
    terminal.onKeyDown(control);
    expectEqual("terminal modifier keeps selection available for copy", terminal.hasSelection() ? 1 : 0, 1);

    auto copy = oneui::test::terminalClipboardKey(oneui::Key::C);
    copy.virtualKey = 0x43;
    terminal.onKeyDown(copy);
    expectEqual("terminal modifier sequence still copies selection", clipboard->text() == L"test" ? 1 : 0, 1);

    expectEqual("terminal committed input is handled", terminal.onTextInputText(L"x") ? 1 : 0, 1);
    expectEqual("terminal committed input clears selection", terminal.hasSelection() ? 1 : 0, 0);
}

void testWrappedWordSelection() {
    for (const float y : {8.0f, 33.0f, 57.0f}) {
        oneui::TerminalView terminal;
        terminal.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 120.0f});
        terminal.setFontSize(20.0f);
        std::vector<oneui::TerminalCell> cells;
        for (wchar_t ch : std::wstring(L"foo_bar_nameSTOP")) {
            cells.push_back(oneui::TerminalCell{std::wstring(1, ch)});
        }
        cells[3].style |= oneui::TerminalCellSoftWrap;
        cells[7].style |= oneui::TerminalCellSoftWrap;
        terminal.setGrid(4, 4, std::move(cells));
        RecordingCanvas canvas;
        terminal.paint(canvas);
        const oneui::MouseEvent click{{8.0f, y}, oneui::MouseButton::Left};
        terminal.onMouseDown(click);
        terminal.onMouseUp(click);
        terminal.onMouseDown(click);
        terminal.onMouseUp(click);
        expectEqual("word follows soft wraps only", terminal.selectedText() == L"foo_bar_name" ? 1 : 0, 1);
    }
}

void testDoubleClickWordTripleClickLineAndCopyOnSelect() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 80.0f});
    terminal.setFontSize(20.0f);
    const std::wstring text = L"echo foo-bar";
    std::vector<oneui::TerminalCell> cells;
    for (wchar_t character : text) {
        cells.push_back(oneui::TerminalCell{std::wstring(1, character)});
    }
    const auto columns = static_cast<std::uint16_t>(cells.size());
    terminal.setGrid(1, columns, std::move(cells));
    auto clipboard = std::make_shared<oneui::MemoryClipboard>();
    terminal.setClipboard(clipboard);
    terminal.setCopyOnSelect(true);
    RecordingCanvas canvas;
    terminal.paint(canvas);

    const oneui::MouseEvent wordClick{{74.0f, 8.0f}, oneui::MouseButton::Left};
    terminal.onMouseDown(wordClick);
    terminal.onMouseUp(wordClick);
    terminal.onMouseDown(wordClick);
    terminal.onMouseUp(wordClick);
    expectEqual("terminal double click selects space-delimited token including hyphen", terminal.selectedText() == L"foo-bar" ? 1 : 0, 1);
    expectEqual("terminal copy-on-select copies completed token", clipboard->text() == L"foo-bar" ? 1 : 0, 1);

    terminal.onMouseDown(wordClick);
    terminal.onMouseUp(wordClick);
    expectEqual("terminal triple click selects the visible line", terminal.selectedText() == text ? 1 : 0, 1);
    expectEqual("terminal copy-on-select copies completed line", clipboard->text() == text ? 1 : 0, 1);

    // Container image references with `/`, `.`, `:`, and `-` select as one token.
    oneui::TerminalView dockerTerminal;
    dockerTerminal.setFrame(oneui::Rect{0.0f, 0.0f, 640.0f, 80.0f});
    dockerTerminal.setFontSize(20.0f);
    const std::wstring dockerLine = L"pull ghcr.io/org/app-name:v1.2.3 (ok)";
    std::vector<oneui::TerminalCell> dockerCells;
    for (wchar_t ch : dockerLine) {
        dockerCells.push_back(oneui::TerminalCell{std::wstring(1, ch)});
    }
    const auto dockerColumns = static_cast<std::uint16_t>(dockerCells.size());
    dockerTerminal.setGrid(1, dockerColumns, std::move(dockerCells));
    dockerTerminal.paint(canvas);
    const oneui::MouseEvent imageClick{{180.0f, 8.0f}, oneui::MouseButton::Left};
    dockerTerminal.onMouseDown(imageClick);
    dockerTerminal.onMouseUp(imageClick);
    dockerTerminal.onMouseDown(imageClick);
    dockerTerminal.onMouseUp(imageClick);
    expectEqual(
        "terminal double click selects full docker image reference",
        dockerTerminal.selectedText() == L"ghcr.io/org/app-name:v1.2.3" ? 1 : 0,
        1);

    // Key=Value assignments split at `=` so double-clicking an IP or path after `=` selects only the value.
    oneui::TerminalView envTerminal;
    envTerminal.setFrame(oneui::Rect{0.0f, 0.0f, 640.0f, 80.0f});
    envTerminal.setFontSize(20.0f);
    const std::wstring envLine = L"HOST=192.168.1.1";
    std::vector<oneui::TerminalCell> envCells;
    for (wchar_t ch : envLine) {
        envCells.push_back(oneui::TerminalCell{std::wstring(1, ch)});
    }
    const auto envColumns = static_cast<std::uint16_t>(envCells.size());
    envTerminal.setGrid(1, envColumns, std::move(envCells));
    envTerminal.paint(canvas);
    const oneui::MouseEvent ipClick{{100.0f, 8.0f}, oneui::MouseButton::Left};
    envTerminal.onMouseDown(ipClick);
    envTerminal.onMouseUp(ipClick);
    envTerminal.onMouseDown(ipClick);
    envTerminal.onMouseUp(ipClick);
    expectEqual(
        "terminal double click splits key=value assignment on equals",
        envTerminal.selectedText() == L"192.168.1.1" ? 1 : 0,
        1);

    // Triple-click on a soft-wrapped logical line selects across all wrapped visual rows.
    oneui::TerminalView wrappedLineTerminal;
    wrappedLineTerminal.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 120.0f});
    wrappedLineTerminal.setFontSize(20.0f);
    std::vector<oneui::TerminalCell> wrappedCells;
    for (wchar_t ch : std::wstring(L"abcdefghijkl")) {
        wrappedCells.push_back(oneui::TerminalCell{std::wstring(1, ch)});
    }
    wrappedCells[3].style |= oneui::TerminalCellSoftWrap;
    wrappedCells[7].style |= oneui::TerminalCellSoftWrap;
    wrappedLineTerminal.setGrid(3, 4, std::move(wrappedCells));
    wrappedLineTerminal.paint(canvas);
    const oneui::MouseEvent middleRowClick{{16.0f, 34.0f}, oneui::MouseButton::Left};
    for (int i = 0; i < 3; ++i) {
        wrappedLineTerminal.onMouseDown(middleRowClick);
        wrappedLineTerminal.onMouseUp(middleRowClick);
    }
    expectEqual(
        "terminal triple click selects full soft-wrapped logical line",
        wrappedLineTerminal.selectedText() == L"abcdefghijkl" ? 1 : 0,
        1);
}

void testPowerlineSeparatorsPaintSeamlessVectorGeometry() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 60.0f});
    terminal.setFontSize(15.0f);
    terminal.setCursor(oneui::TerminalCursor{0, 0, false});

    const oneui::Color blue{30, 90, 200, 255};
    const oneui::Color teal{20, 140, 130, 255};
    oneui::TerminalCell blockCell{L"A"};
    blockCell.background = blue;
    oneui::TerminalCell sepCell{std::wstring(1, static_cast<wchar_t>(0xE0B0))};
    sepCell.foreground = blue;
    sepCell.background = teal;
    oneui::TerminalCell spaceCell{L" "};
    spaceCell.background = teal;

    terminal.setGrid(1, 3, {blockCell, sepCell, spaceCell});
    RecordingCanvas canvas;
    terminal.paint(canvas);

    expectEqual("powerline separator emits procedural filled path", static_cast<int>(canvas.filledPaths.size()), 1);
    if (!canvas.filledPaths.empty()) {
        expectEqual(
            "powerline separator joins left block without vertical seam",
            canvas.filledPaths.front().color.r == blue.r &&
                canvas.filledPaths.front().color.g == blue.g &&
                canvas.filledPaths.front().color.b == blue.b
                ? 1
                : 0,
            1);
        const bool overlapsLeftEdge =
            !canvas.filledPaths.front().path.commands.empty() &&
            canvas.filledPaths.front().path.commands.front().first.x < std::round(9.0f);
        expectEqual("powerline triangle extends slightly into matching left block", overlapsLeftEdge ? 1 : 0, 1);
    }
    const bool drewFontSeparator = std::any_of(
        canvas.texts.begin(),
        canvas.texts.end(),
        [](const RecordingCanvas::TextCall& call) {
            return call.text.find(static_cast<wchar_t>(0xE0B0)) != std::wstring::npos;
        });
    expectEqual("powerline separator bypasses antialiased font glyph", drewFontSeparator ? 1 : 0, 0);
}

void testAuxiliaryButtonPoliciesRespectRemoteMouseOwnership() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 240.0f, 80.0f});
    terminal.setFontSize(20.0f);
    terminal.setGrid(1, 4, {
        oneui::TerminalCell{L"e"},
        oneui::TerminalCell{L"c"},
        oneui::TerminalCell{L"h"},
        oneui::TerminalCell{L"o"},
    });
    auto clipboard = std::make_shared<oneui::MemoryClipboard>();
    terminal.setClipboard(clipboard);
    terminal.selectAll();
    terminal.setRightButtonAction(oneui::TerminalAuxiliaryButtonAction::Copy);
    terminal.onMouseDown(oneui::MouseEvent{{6.0f, 8.0f}, oneui::MouseButton::Right});
    expectEqual(
        "terminal right-button copy policy writes selection",
        clipboard->text() == L"echo" ? 1 : 0,
        1);

    std::wstring pasted;
    clipboard->setText(L"pwd");
    terminal.setOnPaste([&](const std::wstring& text) { pasted = text; });
    terminal.setMiddleButtonAction(oneui::TerminalAuxiliaryButtonAction::Paste);
    terminal.onMouseDown(oneui::MouseEvent{{6.0f, 8.0f}, oneui::MouseButton::Middle});
    expectEqual("terminal middle-button paste policy emits clipboard", pasted == L"pwd" ? 1 : 0, 1);

    std::vector<oneui::TerminalPointerEvent> pointers;
    terminal.setOnPointer([&](const oneui::TerminalPointerEvent& event) {
        pointers.push_back(event);
    });
    terminal.setMouseReporting(true);
    terminal.onMouseDown(oneui::MouseEvent{{6.0f, 8.0f}, oneui::MouseButton::Middle});
    expectEqual("terminal remote mouse reporting owns middle button", static_cast<int>(pointers.size()), 1);
    expectEqual("terminal remote mouse bypass does not paste", pasted == L"pwd" ? 1 : 0, 1);

    oneui::MouseEvent shifted{{6.0f, 8.0f}, oneui::MouseButton::Middle};
    shifted.shift = true;
    clipboard->setText(L"whoami");
    terminal.onMouseDown(shifted);
    expectEqual("terminal shift restores local middle policy", pasted == L"whoami" ? 1 : 0, 1);
    expectEqual("terminal shift bypass is not reported remotely", static_cast<int>(pointers.size()), 1);

    terminal.setRightButtonAction(oneui::TerminalAuxiliaryButtonAction::Paste);
    clipboard->setText(L"vim-paste");
    terminal.onMouseDown(oneui::MouseEvent{{6.0f, 8.0f}, oneui::MouseButton::Right});
    expectEqual("terminal right-button paste wins over remote mouse reporting", pasted == L"vim-paste" ? 1 : 0, 1);
    expectEqual("terminal right-button paste does not leak to remote mouse reporting", static_cast<int>(pointers.size()), 1);

    oneui::MouseEvent shiftedRight{{6.0f, 8.0f}, oneui::MouseButton::Right};
    shiftedRight.shift = true;
    terminal.onMouseDown(shiftedRight);
    terminal.onMouseMove(shiftedRight);
    terminal.onMouseUp(shiftedRight);
    expectEqual("terminal shift right-click forwards press, move and release to remote mouse reporting", static_cast<int>(pointers.size()), 4);
    expectEqual("terminal shift right-click preserves shift modifier on press for host routing", pointers[1].shift ? 1 : 0, 1);
    expectEqual("terminal shift right-click preserves shift modifier on move", pointers[2].shift ? 1 : 0, 1);
    expectEqual("terminal shift right-click preserves shift modifier on release", pointers[3].shift ? 1 : 0, 1);

    terminal.setRightButtonAction(oneui::TerminalAuxiliaryButtonAction::Callback);
    pointers.clear();
    terminal.onMouseDown(oneui::MouseEvent{{6.0f, 8.0f}, oneui::MouseButton::Right});
    expectEqual("callback right-click without shift reports shift=false", static_cast<int>(pointers.size()), 1);
    expectEqual("callback right-click shift flag false", pointers[0].shift ? 1 : 0, 0);
    terminal.onMouseDown(shiftedRight);
    terminal.onMouseUp(shiftedRight);
    expectEqual("callback shift+right-click reports paired press and release", static_cast<int>(pointers.size()), 3);
    expectEqual("callback shift+right-click press keeps shift=true", pointers[1].shift ? 1 : 0, 1);
    expectEqual("callback shift+right-click release keeps shift=true", pointers[2].shift ? 1 : 0, 1);
}

void testProgrammaticSelectionUsesHalfOpenCellRanges() {
    oneui::TerminalView terminal;
    terminal.setGrid(2, 6, {
        oneui::TerminalCell{L"a"}, oneui::TerminalCell{L"l"}, oneui::TerminalCell{L"p"},
        oneui::TerminalCell{L"h"}, oneui::TerminalCell{L"a"}, oneui::TerminalCell{},
        oneui::TerminalCell{L"b"}, oneui::TerminalCell{L"e"}, oneui::TerminalCell{L"t"},
        oneui::TerminalCell{L"a"}, oneui::TerminalCell{}, oneui::TerminalCell{},
    });

    terminal.setSelection(0, 1, 0, 4);
    expectEqual("terminal programmatic selection is half open", terminal.selectedText() == L"lph" ? 1 : 0, 1);
    terminal.setSelection(1, 0, 1, 4);
    expectEqual("terminal programmatic selection changes rows", terminal.selectedText() == L"beta" ? 1 : 0, 1);
    terminal.setSelection(9, 9, 9, 9);
    expectEqual("terminal programmatic selection clamps safely", terminal.hasSelection() ? 1 : 0, 0);
}

void testScrollbackThumbRoutesDragWithoutRemotePointerInput() {
    oneui::TerminalView terminal;
    terminal.setFrame({10, 20, 240, 100});
    terminal.setGrid(10, 20, {});
    terminal.setScrollback(90, 0);
    auto thumb = terminal.scrollbackThumbRect();
    expectEqual("scrollbar minimum thumb height", static_cast<int>(thumb.height), 20);
    expectEqual("live thumb is at bottom", static_cast<int>(thumb.y), 100);
    int moved = 0, remote = 0;
    terminal.setOnScroll([&](int rows) { moved += rows; });
    terminal.setMouseReporting(true);
    terminal.setOnPointer([&](const oneui::TerminalPointerEvent&) { ++remote; });
    terminal.onMouseDown({{245, 110}, oneui::MouseButton::Left});
    terminal.onMouseMove({{245, 30}, oneui::MouseButton::Left});
    expectEqual("drag reaches oldest history", moved, 90);
    terminal.setScrollback(90, 0); // A previously queued live frame arrives during drag.
    terminal.onMouseMove({{245, 30}, oneui::MouseButton::Left});
    expectEqual("repeated pointer does not repeat delta", moved, 90);
    terminal.onMouseUp({{245, 110}, oneui::MouseButton::Left});
    expectEqual("drag reaches live output", moved, 0);
    expectEqual("scrollbar input never reaches remote application", remote, 0);
    terminal.setScrollback(0, 0);
    expectEqual("alternate or empty history has no scrollbar", static_cast<int>(terminal.scrollbackThumbRect().height), 0);
}

void testWheelReportsWholeScrollbackRows() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{10.0f, 10.0f, 240.0f, 80.0f});
    terminal.setScrollRowsPerWheel(4.0f);
    int scrolledRows = 0;
    terminal.setOnScroll([&](int rows) { scrolledRows += rows; });

    expectEqual(
        "terminal wheel outside bounds is ignored",
        terminal.onMouseWheel(oneui::MouseWheelEvent{{0.0f, 0.0f}, 1.0f}) ? 1 : 0,
        0);
    expectEqual(
        "terminal wheel inside bounds is handled",
        terminal.onMouseWheel(oneui::MouseWheelEvent{{20.0f, 20.0f}, 1.0f}) ? 1 : 0,
        1);
    expectEqual("terminal wheel reports configured rows", scrolledRows, 4);
    terminal.onMouseWheel(oneui::MouseWheelEvent{{20.0f, 20.0f}, -0.5f});
    expectEqual("terminal wheel preserves direction", scrolledRows, 2);
}

void testMouseReportingPreservesApplicationInputAndShiftSelection() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{10.0f, 20.0f, 240.0f, 100.0f});
    terminal.setFontSize(20.0f);
    terminal.setGrid(3, 5, {});
    RecordingCanvas canvas;
    terminal.paint(canvas);

    std::vector<oneui::TerminalPointerEvent> pointers;
    int scrolledRows = 0;
    terminal.setOnPointer([&](const oneui::TerminalPointerEvent& event) {
        pointers.push_back(event);
    });
    terminal.setOnScroll([&](int rows) { scrolledRows += rows; });
    terminal.setMouseReporting(true);

    oneui::MouseEvent press{{35.0f, 50.0f}, oneui::MouseButton::Left};
    press.control = true;
    terminal.onMouseDown(press);
    terminal.onMouseMove(oneui::MouseEvent{{47.0f, 50.0f}, oneui::MouseButton::Left});
    oneui::MouseEvent release{{47.0f, 50.0f}, oneui::MouseButton::Left};
    release.shift = true;
    terminal.onMouseUp(release);

    expectEqual("terminal reports pointer press move and release", static_cast<int>(pointers.size()), 3);
    expectEqual("terminal pointer row is cell based", pointers.front().row, 1);
    expectEqual("terminal pointer column is cell based", pointers.front().column, 2);
    expectEqual("terminal pointer keeps modifiers", pointers.front().control ? 1 : 0, 1);
    expectEqual(
        "terminal release survives modifier changes",
        pointers.back().action == oneui::TerminalPointerAction::Release ? 1 : 0,
        1);

    terminal.onMouseWheel(oneui::MouseWheelEvent{{35.0f, 50.0f}, 1.0f});
    expectEqual("terminal reports application wheel", static_cast<int>(pointers.size()), 4);
    expectEqual("terminal application wheel does not scroll history", scrolledRows, 0);

    oneui::MouseEvent selectionStart{{10.0f, 20.0f}, oneui::MouseButton::Left};
    selectionStart.shift = true;
    terminal.onMouseDown(selectionStart);
    terminal.onMouseMove(oneui::MouseEvent{{34.0f, 20.0f}, oneui::MouseButton::Left});
    terminal.onMouseUp(oneui::MouseEvent{{34.0f, 20.0f}, oneui::MouseButton::Left});
    expectEqual("terminal shift drag keeps local selection", terminal.hasSelection() ? 1 : 0, 1);

    oneui::MouseWheelEvent historyWheel{{35.0f, 50.0f}, 1.0f};
    historyWheel.shift = true;
    terminal.onMouseWheel(historyWheel);
    expectEqual("terminal shift wheel scrolls local history", scrolledRows, 3);
}

void testOsc8HyperlinksUseExplicitCtrlClickActivation() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{0.0f, 0.0f, 120.0f, 40.0f});
    terminal.setFontSize(20.0f);
    oneui::TerminalCell first;
    first.text = L"A";
    first.hyperlinkId = 42;
    oneui::TerminalCell second;
    second.text = L"B";
    second.hyperlinkId = 84;
    terminal.setGrid(1, 3, {first, second, oneui::TerminalCell{L"C"}});

    RecordingCanvas initialCanvas;
    terminal.paint(initialCanvas);
    std::vector<std::uint32_t> activations;
    std::vector<oneui::TerminalPointerEvent> pointers;
    terminal.setOnHyperlink([&](std::uint32_t hyperlinkId) {
        activations.push_back(hyperlinkId);
    });
    terminal.setOnPointer([&](const oneui::TerminalPointerEvent& event) {
        pointers.push_back(event);
    });

    expectEqual(
        "terminal hyperlink uses pointer cursor",
        terminal.cursor({6.0f, 10.0f}) == oneui::CursorKind::Pointer ? 1 : 0,
        1);
    expectEqual(
        "terminal plain cell uses text input cursor",
        terminal.cursor({30.0f, 10.0f}) == oneui::CursorKind::Text ? 1 : 0,
        1);

    terminal.onMouseMove(oneui::MouseEvent{{6.0f, 10.0f}});
    RecordingCanvas hoveredCanvas;
    terminal.paint(hoveredCanvas);
    expectEqual("terminal hovered hyperlink is underlined", hoveredCanvas.lineCount > 0 ? 1 : 0, 1);

    terminal.onMouseDown(oneui::MouseEvent{{6.0f, 10.0f}, oneui::MouseButton::Left});
    terminal.onMouseUp(oneui::MouseEvent{{6.0f, 10.0f}, oneui::MouseButton::Left});
    expectEqual("terminal plain click does not activate hyperlink", static_cast<int>(activations.size()), 0);

    oneui::MouseEvent controlPress{{6.0f, 10.0f}, oneui::MouseButton::Left};
    controlPress.control = true;
    terminal.onMouseDown(controlPress);
    oneui::MouseEvent controlRelease{{6.0f, 10.0f}, oneui::MouseButton::Left};
    controlRelease.control = true;
    terminal.onMouseUp(controlRelease);
    expectEqual("terminal ctrl-click activates hyperlink", static_cast<int>(activations.size()), 1);
    expectEqual("terminal activates stable hyperlink id", activations.front(), 42);

    terminal.onMouseDown(controlPress);
    oneui::MouseEvent otherRelease{{18.0f, 10.0f}, oneui::MouseButton::Left};
    otherRelease.control = true;
    terminal.onMouseUp(otherRelease);
    expectEqual("terminal drag between links cancels activation", static_cast<int>(activations.size()), 1);

    terminal.setMouseReporting(true);
    terminal.onMouseDown(controlPress);
    terminal.onMouseUp(controlRelease);
    expectEqual("terminal ctrl-link overrides application mouse reporting", static_cast<int>(pointers.size()), 0);
    expectEqual("terminal ctrl-link still activates in mouse mode", static_cast<int>(activations.size()), 2);
}

void testFocusCallbackReportsRealFocusTransitions() {
    oneui::TerminalView terminal;
    std::vector<bool> changes;
    terminal.setOnFocusChanged([&changes](bool focused) { changes.push_back(focused); });

    terminal.onFocusChanged(true);
    terminal.onFocusChanged(true);
    terminal.onFocusChanged(false);

    expectEqual("terminal reports only changed focus states", static_cast<int>(changes.size()), 2);
    expectEqual("terminal focus callback reports focus", changes.front() ? 1 : 0, 1);
    expectEqual("terminal focus callback reports blur", changes.back() ? 1 : 0, 0);
}

void testVisualBellFadesOut() {
    oneui::TerminalView terminal;
    expectEqual("terminal starts without bell", terminal.bellFlashing() ? 1 : 0, 0);
    terminal.flashBell();
    expectEqual("bell tints at once", terminal.bellFlashing() ? 1 : 0, 1);
    // Times before the bell keep it at full strength and the animation alive.
    expectEqual("bell keeps animating", terminal.tickAnimations(0.0) ? 1 : 0, 1);
    expectEqual("bell still visible", terminal.bellFlashing() ? 1 : 0, 1);
    terminal.tickAnimations(1.0e15);
    expectEqual("bell fades out", terminal.bellFlashing() ? 1 : 0, 0);
}

void testDragSelectionScrollAcceleratesWithDistanceAndKeepsLines() {
    oneui::TerminalView terminal;
    terminal.setFrame(oneui::Rect{0.0f, 100.0f, 200.0f, 120.0f});
    terminal.setFontSize(14.0f);
    terminal.setLineHeight(1.30f);

    const std::uint16_t rows = 6;
    const std::uint16_t cols = 8;
    const std::uint64_t totalLines = 40;
    std::uint64_t scrollbackOffset = 30;
    const std::uint64_t historyRows = totalLines - rows;

    auto syncView = [&]() {
        const std::uint64_t top = historyRows - scrollbackOffset;
        std::vector<oneui::TerminalCell> cells(rows * cols);
        for (std::uint16_t r = 0; r < rows; ++r) {
            const std::wstring text = L"L" + std::to_wstring(top + r);
            for (std::size_t c = 0; c < text.size() && c < cols; ++c) {
                cells[r * cols + c].text = std::wstring(1, text[c]);
            }
        }
        terminal.setScrollback(historyRows, scrollbackOffset);
        terminal.setGrid(rows, cols, cells);
    };
    syncView();
    RecordingCanvas canvas;
    terminal.paint(canvas);

    std::vector<int> deltas;
    terminal.setOnScroll([&](int delta) {
        deltas.push_back(delta);
        const auto next = std::clamp<std::int64_t>(
            static_cast<std::int64_t>(scrollbackOffset) + delta,
            0,
            static_cast<std::int64_t>(historyRows));
        scrollbackOffset = static_cast<std::uint64_t>(next);
        syncView();
    });

    terminal.onMouseDown(oneui::MouseEvent{{1.0f, 102.0f}, oneui::MouseButton::Left});
    // Near bottom edge (5px overshoot): scrolls gently at 1 row per ~50ms tick.
    terminal.onMouseMove(oneui::MouseEvent{{1.0f, 225.0f}, oneui::MouseButton::Left});
    terminal.tickAnimations(1000.0);
    terminal.tickAnimations(1025.0);
    expectEqual("near edge respects slow interval", static_cast<int>(deltas.size()), 1);
    expectEqual("near edge scrolls 1 row downward", deltas.back(), -1);
    terminal.tickAnimations(1055.0);
    expectEqual("near edge advances after 50ms", static_cast<int>(deltas.size()), 2);
    expectEqual("near edge second step still 1 row", deltas.back(), -1);

    // Far past bottom edge (~145px overshoot): accelerates cadence (<25ms) and multi-row step (< rows).
    terminal.onMouseMove(oneui::MouseEvent{{10.0f, 365.0f}, oneui::MouseButton::Left});
    terminal.tickAnimations(1075.0);
    expectEqual("far edge triggers faster cadence", static_cast<int>(deltas.size()), 3);
    expectEqual("far edge accelerates beyond 1 row per tick", deltas.back() < -1 ? 1 : 0, 1);
    expectEqual("far edge caps step below viewport rows", deltas.back() > -static_cast<int>(rows) ? 1 : 0, 1);

    terminal.onMouseUp(oneui::MouseEvent{{10.0f, 365.0f}, oneui::MouseButton::Left});
    const auto copied = terminal.selectedText();
    expectEqual("selection preserved start line across accelerated drag", copied.find(L"L4\r\n") != std::wstring::npos ? 1 : 0, 1);
    expectEqual("selection kept intervening skipped line", copied.find(L"L11\r\n") != std::wstring::npos ? 1 : 0, 1);
}

} // namespace

int main() {
    testVisualBellFadesOut();
    testDragSelectionScrollAcceleratesWithDistanceAndKeepsLines();
    testGridCopiesCellsAndCursor();
    testGridUpdatesOnlyRequestedCells();
    testPaintHonorsWideCellsStylesAndCursor();
    testViewportIgnoresTransientCollapsedLayout();
    testPaintBatchesCompatibleAsciiCellsIntoRuns();
    testLineNumbersAndLetterSpacingShareTerminalGeometry();
    testPaintsExtendedDecorationsWithoutExposingConcealedText();
    testTextBlinkUsesTheSharedAnimationScheduler();
    testPaintVisitsOnlyCellsInsideTheDirtyClip();
    testLineHeightAndCursorStylesAreNativeMetrics();
    testTerminalUpdatesInvalidateOnlyDirtyCells();
    testSelectionInvalidatesOnlyItsChangedCells();
    testTextAndRawKeyCallbacksStaySeparate();
    testCommittedUnicodeAndImeCaretStayCellAligned();
    testEmojiClustersWideCellsAndSelectionStayAligned();
    testFontSizeMatrixKeepsViewportCaretAndWideCellsAligned();
    testLargeGridPaintingRemainsBoundedByTheDirtyClip();
    testStyleBoxControlsTerminalVisualTokens();
    testClipboardFailureKeepsTerminalSelectionAndDoesNotSendInput();
    testSelectionCopyPasteAndTerminalShortcuts();
    testInputClearsSelectionWithoutBreakingModifierShortcuts();
    testWrappedWordSelection();
    testDoubleClickWordTripleClickLineAndCopyOnSelect();
    testPowerlineSeparatorsPaintSeamlessVectorGeometry();
    testAuxiliaryButtonPoliciesRespectRemoteMouseOwnership();
    testProgrammaticSelectionUsesHalfOpenCellRanges();
    testWheelReportsWholeScrollbackRows();
    testScrollbackThumbRoutesDragWithoutRemotePointerInput();
    testMouseReportingPreservesApplicationInputAndShiftSelection();
    testOsc8HyperlinksUseExplicitCtrlClickActivation();
    testFocusCallbackReportsRealFocusTransitions();

    if (failures != 0) {
        std::cerr << failures << " terminal view behavior test(s) failed.\n";
        return 1;
    }
    return 0;
}
