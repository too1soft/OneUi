#pragma once

#include "oneui/canvas.h"
#include "oneui/clipboard.h"
#include "oneui/export.h"
#include "oneui/reactive.h"
#include "oneui/widget.h"

#include <memory>
#include <string>
#include <vector>

namespace oneui {

class ONEUI_API Label final : public Widget {
public:
    explicit Label(std::wstring text = {});

    void setText(std::wstring text);
    /// Replaces the text and its non-overlapping inline style ranges as one
    /// invalidation, preventing streaming producers from exposing stale spans.
    void setRichText(std::wstring text, std::vector<TextStyleSpan> spans);
    const std::wstring& text() const;
    const std::vector<TextStyleSpan>& textSpans() const { return textSpans_; }
    void bindText(State<std::wstring>& state);
    void setColor(Color color);
    /// Optional leading status dot, in logical pixels. Zero disables it.
    /// Its color follows the leading text span, or the label foreground.
    void setStatusIndicator(float diameter, float gap);
    void setFontSize(float size);
    void setFontWeight(int weight);
    void setLetterSpacing(float spacing);
    void setTabularNumbers(bool enabled);
    void setAlign(TextAlign align);
    TextAlign textAlign() const { return align_; }
    float fontSize() const { return fontSize_; }
    int fontWeight() const { return fontWeight_; }
    /// Intrinsic text dimensions before clipping/ellipsis, using the same
    /// family, spans, weight and DPI as paint(). Intended for layout audits.
    Size naturalTextSize() const;
    Size naturalSize() const override;
    Size measure(Size available) const override;
    void setTextOptions(TextOptions options);
    const TextOptions& textOptions() const { return textOptions_; }
    /// Enables width-aware multi-line layout. Disabled by default so existing
    /// labels retain their single-line ellipsis behavior.
    void setTextWrapping(bool enabled);
    bool textWrapping() const;
    /// Limits wrapped output to a fixed number of lines. Zero means the
    /// current frame height is the only limit.
    void setMaxLines(int lines);
    int maxLines() const;
    /// Sets the wrapped line box height. Non-positive values use 1.4x the
    /// current font size.
    void setLineHeight(float height);
    float lineHeight() const;

    /// CSS box of a declarative `Text`: padding insets the text; background,
    /// border and radius are painted behind it. The defaults paint nothing, so
    /// labels without a box keep their exact size and look.
    void setPadding(Insets padding);
    Insets padding() const { return padding_; }
    void setBoxStyle(Color background, Color border, float borderWidth, float radius);

    /// Enables direct mouse drag selection, double-click word selection, and
    /// Ctrl/Cmd+C clipboard copy on rendered text without changing layout.
    void setSelectable(bool enabled);
    bool selectable() const { return selectable_; }
    void setClipboard(std::shared_ptr<Clipboard> clipboard);
    std::wstring selectedText() const;
    bool hasSelection() const { return selectionAnchor_ != selectionFocus_; }
    void selectAll();
    void clearSelection();

    void paint(Canvas& canvas) override;
    bool onMouseDown(const MouseEvent& event) override;
    bool onMouseMove(const MouseEvent& event) override;
    bool onMouseUp(const MouseEvent& event) override;
    bool onKeyDown(const KeyEvent& event) override;
    bool onFocusChanged(bool focused) override;
    bool isFocusable() const override;
    CursorKind cursor(Point point) const override;
    CommandResult queryBuiltinCommand(const std::string& id) const override;
    CommandResult executeBuiltinCommand(const std::string& id) override;
    CommandResult dispatchBuiltinCommandKey(const KeyEvent& event, const std::string& logicalKey) override;

private:
    Insets padding_;
    Color boxBackground_{0, 0, 0, 0};
    Color boxBorder_{0, 0, 0, 0};
    float boxBorderWidth_ = 0.0f;
    float boxRadius_ = 0.0f;
    std::wstring text_;
    Binding<std::wstring> textBinding_;
    Color color_{25, 28, 33};
    float indicatorDiameter_ = 0.0f;
    float indicatorGap_ = 0.0f;
    float fontSize_ = 13.0f;
    int fontWeight_ = 400;
    TextAlign align_ = TextAlign::Left;
    bool textWrapping_ = false;
    int maxLines_ = 0;
    float lineHeight_ = 0.0f;
    TextOptions textOptions_;
    std::vector<TextStyleSpan> textSpans_;
    bool selectable_ = false;
    bool selecting_ = false;
    std::size_t selectionAnchor_ = 0;
    std::size_t selectionFocus_ = 0;
    std::shared_ptr<Clipboard> clipboard_;
};

} // namespace oneui
