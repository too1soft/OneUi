#include "oneui/controls/label.h"

#include <algorithm>
#include "text/text_layout.h"
#include "internal/unicode.h"
#include <cmath>
#include <cwctype>
#include <stdexcept>
#include <vector>
#include <utility>

namespace oneui {
Label::Label(std::wstring text) : text_(std::move(text)) {
    setPreferredSize(Size{0.0f, 22.0f});
}

void Label::setText(std::wstring text) {
    if (textBinding_.get(text_) == text && textSpans_.empty()) return;
    const auto alive = lifetimeToken();
    textBinding_.set(std::move(text), text_);
    if (alive.expired()) return;
    textSpans_.clear();
    selectionAnchor_ = 0;
    selectionFocus_ = 0;
    selecting_ = false;
    invalidate();
}

void Label::setRichText(std::wstring text, std::vector<TextStyleSpan> spans) {
    std::size_t previousEnd = 0;
    for (const auto& span : spans) {
        const bool validMetrics = std::isfinite(span.fontSize) && span.fontSize >= 0.0f &&
            span.fontWeight >= 0 && span.fontWeight <= 1000;
        const bool validRange = span.start < span.end && span.end <= text.size() &&
            span.start >= previousEnd && unicode::boundary(text, span.start) == span.start &&
            unicode::boundary(text, span.end) == span.end;
        if (!validMetrics || !validRange) {
            throw std::invalid_argument("Invalid OneUI rich label span");
        }
        previousEnd = span.end;
    }
    if (textBinding_.get(text_) == text && textSpans_ == spans) return;
    const auto alive = lifetimeToken();
    textBinding_.set(std::move(text), text_);
    if (alive.expired()) return;
    textSpans_ = std::move(spans);
    selectionAnchor_ = 0;
    selectionFocus_ = 0;
    selecting_ = false;
    invalidate();
}

const std::wstring& Label::text() const {
    return textBinding_.get(text_);
}

void Label::bindText(State<std::wstring>& state) {
    textSpans_.clear();
    textBinding_ = Binding<std::wstring>(state, [this] {
        invalidate();
    });
    invalidate();
}

void Label::setColor(Color color) {
    if (color_.r == color.r && color_.g == color.g && color_.b == color.b && color_.a == color.a)
        return;
    color_ = color;
    invalidatePaint();
}

void Label::setStatusIndicator(float diameter, float gap) {
    indicatorDiameter_ = std::isfinite(diameter) ? std::clamp(diameter, 0.0f, 64.0f) : 0.0f;
    indicatorGap_ = std::isfinite(gap) ? std::clamp(gap, 0.0f, 64.0f) : 0.0f;
    invalidate();
}

void Label::setFontSize(float size) {
    if (fontSize_ == size) return;
    fontSize_ = size;
    invalidate();
}

void Label::setFontWeight(int weight) {
    if (fontWeight_ == weight) return;
    fontWeight_ = weight;
    invalidate();
}

void Label::setLetterSpacing(float spacing) {
    if (!std::isfinite(spacing) || textOptions_.letterSpacing == spacing) return;
    textOptions_.letterSpacing = spacing;
    invalidate();
}

void Label::setTabularNumbers(bool enabled) {
    if (textOptions_.tabularNumbers == enabled) return;
    textOptions_.tabularNumbers = enabled;
    invalidate();
}

void Label::setAlign(TextAlign align) {
    align_ = align;
    invalidate();
}

void Label::setTextWrapping(bool enabled) {
    if (textWrapping_ == enabled) {
        return;
    }
    textWrapping_ = enabled;
    textOptions_.wrap = enabled ? TextWrapMode::WordWrap : TextWrapMode::NoWrap;
    invalidate();
}

bool Label::textWrapping() const {
    return textWrapping_;
}

void Label::setMaxLines(int lines) {
    const int next = std::max(0, lines);
    if (maxLines_ == next) {
        return;
    }
    maxLines_ = next;
    invalidate();
}

int Label::maxLines() const {
    return maxLines_;
}

void Label::setLineHeight(float height) {
    const float next = std::max(0.0f, height);
    if (lineHeight_ == next) {
        return;
    }
    lineHeight_ = next;
    invalidate();
}

float Label::lineHeight() const {
    return lineHeight_;
}

void Label::setTextOptions(TextOptions options) {
    if (options.locale.empty()) options.locale = "und";
    textOptions_ = std::move(options);
    textWrapping_ = textOptions_.wrap == TextWrapMode::WordWrap;
    invalidate();
}

Size Label::naturalTextSize() const {
    text::LayoutOptions options;
    options.text = textOptions_;
    options.text.wrap = TextWrapMode::NoWrap;
    options.family = textFontFamily();
    options.size = fontSize_;
    options.weight = fontWeight_;
    options.scale = textDpiScale();
    options.lineHeight = lineHeight_;
    options.spans = textSpans_;
    const auto layout = text::Layout::make(text(), options);
    const float inset = indicatorDiameter_ > 0 ? indicatorDiameter_ + indicatorGap_ : 0.0f;
    return {layout->width() + inset, std::max(layout->height(), indicatorDiameter_)};
}

Size Label::naturalSize() const {
    const auto text = naturalTextSize();
    return {text.width + padding_.left + padding_.right, text.height + padding_.top + padding_.bottom};
}

Size Label::measure(Size available) const {
    if (!textWrapping_) return naturalSize();
    const float horizontal = padding_.left + padding_.right;
    const float vertical = padding_.top + padding_.bottom;
    if (std::isfinite(available.width)) available.width = std::max(0.0f, available.width - horizontal);
    text::LayoutOptions options;
    options.text = textOptions_;
    options.family = textFontFamily();
    options.size = fontSize_; options.weight = fontWeight_;
    options.scale = textDpiScale(); options.spans = textSpans_;
    const float inset = indicatorDiameter_ > 0 ? indicatorDiameter_ + indicatorGap_ : 0.0f;
    options.width = std::isfinite(available.width) ? std::max(0.0f, available.width - inset) : 1000000.0f;
    options.lineHeight = lineHeight_ > 0 ? lineHeight_ : std::max(1.0f, fontSize_ * 1.4f);
    options.maxLines = maxLines_; options.ellipsis = maxLines_ > 0;
    const auto layout = text::Layout::make(text(), options);
    return {std::min(available.width, std::ceil(layout->width() + inset)) + horizontal,
            std::ceil(std::max({layout->height(), indicatorDiameter_,
                static_cast<float>(layout->lineCount()) * options.lineHeight})) + vertical};
}

void Label::setPadding(Insets padding) {
    const auto valid = [](float v) { return std::isfinite(v) ? std::max(0.0f, v) : 0.0f; };
    padding = Insets{valid(padding.top), valid(padding.right), valid(padding.bottom), valid(padding.left)};
    if (padding.top == padding_.top && padding.right == padding_.right &&
        padding.bottom == padding_.bottom && padding.left == padding_.left) return;
    padding_ = padding;
    invalidate();
}

void Label::setBoxStyle(Color background, Color border, float borderWidth, float radius) {
    boxBackground_ = background;
    boxBorder_ = border;
    boxBorderWidth_ = std::isfinite(borderWidth) ? std::max(0.0f, borderWidth) : 0.0f;
    boxRadius_ = std::isfinite(radius) ? std::max(0.0f, radius) : 0.0f;
    invalidate();
}

void Label::setSelectable(bool enabled) {
    if (selectable_ == enabled) return;
    selectable_ = enabled;
    if (selectable_) {
        setTabStop(false);
    } else {
        selecting_ = false;
        selectionAnchor_ = 0;
        selectionFocus_ = 0;
    }
    invalidatePaint();
}

void Label::setClipboard(std::shared_ptr<Clipboard> clipboard) {
    clipboard_ = std::move(clipboard);
}

std::wstring Label::selectedText() const {
    const auto& value = text();
    const std::size_t start = std::min(std::min(selectionAnchor_, selectionFocus_), value.size());
    const std::size_t end = std::min(std::max(selectionAnchor_, selectionFocus_), value.size());
    if (start >= end) return {};
    return value.substr(start, end - start);
}

void Label::selectAll() {
    if (!selectable_) return;
    const std::size_t len = text().size();
    if (selectionAnchor_ == 0 && selectionFocus_ == len) return;
    selectionAnchor_ = 0;
    selectionFocus_ = len;
    invalidatePaint();
}

void Label::clearSelection() {
    if (selectionAnchor_ == selectionFocus_) return;
    selectionAnchor_ = 0;
    selectionFocus_ = 0;
    invalidatePaint();
}

namespace {
struct ResolvedLabelLayout {
    Rect bounds;
    Rect area;
    float diameter = 0.0f;
    TextBlockStyle style;
    std::shared_ptr<text::Layout> layout;
};

bool resolveLabelLayout(
    const Rect& box,
    const Insets& padding,
    float indicatorDiameter,
    float indicatorGap,
    float fontSize,
    int fontWeight,
    float dpiScale,
    const std::wstring& fontFamily,
    TextAlign align,
    bool textWrapping,
    int maxLines,
    float lineHeight,
    const TextOptions& textOptions,
    const std::vector<TextStyleSpan>& spans,
    const std::wstring& value,
    bool needLayout,
    ResolvedLabelLayout& out) {
    if (box.width <= 0 || box.height <= 0 || fontSize <= 0) return false;
    out.bounds = Rect{
        box.x + padding.left,
        box.y + padding.top,
        box.width - padding.left - padding.right,
        box.height - padding.top - padding.bottom};
    if (out.bounds.width <= 0 || out.bounds.height <= 0) return false;
    out.diameter = std::min({indicatorDiameter, out.bounds.width, out.bounds.height});
    const float inset = out.diameter > 0 ? std::min(out.bounds.width, out.diameter + indicatorGap) : 0.0f;
    out.style.dpiScale = dpiScale;
    out.style.options = textOptions;
    out.style.fontSize = fontSize;
    out.style.fontWeight = fontWeight;
    out.style.fontFamily = fontFamily;
    out.style.align = align;
    out.style.lineHeight = lineHeight;
    out.style.ellipsis = true;
    out.style.spans = spans;
    if (textWrapping) {
        out.style.lineHeight = lineHeight > 0 ? lineHeight : std::max(1.0f, fontSize * 1.4f);
        const auto heightLimit = std::max(1, static_cast<int>(out.bounds.height / out.style.lineHeight));
        out.style.maxLines = maxLines > 0 ? std::min(maxLines, heightLimit) : heightLimit;
    } else {
        out.style.maxLines = 1;
    }
    out.area = out.bounds;
    out.area.x += inset;
    out.area.width -= inset;
    if (needLayout || !textWrapping) {
        text::LayoutOptions options;
        options.text = out.style.options;
        options.family = out.style.fontFamily;
        options.size = out.style.fontSize;
        options.weight = out.style.fontWeight;
        options.width = std::max(0.0f, out.area.width);
        options.lineHeight = textWrapping ? out.style.lineHeight : 0.0f;
        options.scale = out.style.dpiScale;
        options.align = out.style.align;
        options.maxLines = out.style.maxLines;
        options.ellipsis = out.style.ellipsis;
        options.spans = out.style.spans;
        out.layout = text::Layout::make(value, options);
        if (!textWrapping) {
            out.area.y += (out.bounds.height - out.layout->height()) / 2.0f;
        }
    }
    return true;
}
} // namespace

bool Label::isFocusable() const {
    return selectable_ && interactive();
}

CursorKind Label::cursor(Point point) const {
    if (selectable_ && interactive() && contains(point)) {
        return CursorKind::Text;
    }
    return Widget::cursor(point);
}

bool Label::onMouseDown(const MouseEvent& event) {
    if (!selectable_ || !interactive() || event.button != MouseButton::Left || !contains(event.position)) {
        return false;
    }
    const auto& value = text();
    ResolvedLabelLayout resolved;
    if (!resolveLabelLayout(
            frame(), padding_, indicatorDiameter_, indicatorGap_,
            fontSize_, fontWeight_, textDpiScale(), textFontFamily(), align_,
            textWrapping_, maxLines_, lineHeight_, textOptions_, textSpans_,
            value, true, resolved) || !resolved.layout) {
        return false;
    }
    const Point local{event.position.x - resolved.area.x, event.position.y - resolved.area.y};
    const std::size_t hit = std::min(resolved.layout->hitTest(local).offset, value.size());
    if (event.clickCount >= 3) {
        selectionAnchor_ = 0;
        selectionFocus_ = value.size();
        selecting_ = false;
    } else if (event.clickCount == 2) {
        const auto [wordStart, wordEnd] = resolved.layout->word(hit);
        selectionAnchor_ = std::min(wordStart, value.size());
        selectionFocus_ = std::min(wordEnd, value.size());
        selecting_ = false;
    } else if (event.shift) {
        selectionFocus_ = hit;
        selecting_ = true;
    } else {
        selectionAnchor_ = hit;
        selectionFocus_ = hit;
        selecting_ = true;
    }
    invalidatePaint();
    return true;
}

bool Label::onMouseMove(const MouseEvent& event) {
    if (!selectable_ || !selecting_ || !interactive()) {
        return false;
    }
    const auto& value = text();
    ResolvedLabelLayout resolved;
    if (!resolveLabelLayout(
            frame(), padding_, indicatorDiameter_, indicatorGap_,
            fontSize_, fontWeight_, textDpiScale(), textFontFamily(), align_,
            textWrapping_, maxLines_, lineHeight_, textOptions_, textSpans_,
            value, true, resolved) || !resolved.layout) {
        return false;
    }
    const Point local{event.position.x - resolved.area.x, event.position.y - resolved.area.y};
    const std::size_t hit = std::min(resolved.layout->hitTest(local).offset, value.size());
    if (hit != selectionFocus_) {
        selectionFocus_ = hit;
        invalidatePaint();
    }
    return true;
}

bool Label::onMouseUp(const MouseEvent& event) {
    if (!selecting_ || event.button != MouseButton::Left) {
        return false;
    }
    selecting_ = false;
    return true;
}

bool Label::onFocusChanged(bool focused) {
    const bool changed = Widget::onFocusChanged(focused);
    if (!focused) {
        selecting_ = false;
        clearSelection();
    }
    return changed;
}

CommandResult Label::queryBuiltinCommand(const std::string& id) const {
    if (!selectable_ || !interactive()) return CommandResult::NotFound;
    if (id == "edit.copy") {
        return (clipboard_ && hasSelection()) ? CommandResult::Enabled : CommandResult::Disabled;
    }
    if (id == "edit.select_all") {
        return !text().empty() ? CommandResult::Enabled : CommandResult::Disabled;
    }
    return CommandResult::NotFound;
}

CommandResult Label::executeBuiltinCommand(const std::string& id) {
    const auto state = queryBuiltinCommand(id);
    if (state != CommandResult::Enabled) return state;
    if (id == "edit.copy" && clipboard_) {
        clipboard_->setText(selectedText());
        return CommandResult::Executed;
    }
    if (id == "edit.select_all") {
        selectAll();
        return CommandResult::Executed;
    }
    return CommandResult::NotFound;
}

CommandResult Label::dispatchBuiltinCommandKey(const KeyEvent& event, const std::string& logicalKey) {
    if (!selectable_ || !event.pressed || !event.editShortcut() || event.alt || event.shift) {
        return CommandResult::NotFound;
    }
    if (platform::primaryUsesMeta ? event.control : event.meta()) return CommandResult::NotFound;
    auto key = logicalKey;
    for (auto& c : key) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    }
    if (key == "c" || (key.empty() && event.key == Key::C)) return executeBuiltinCommand("edit.copy");
    if (key == "a" || (key.empty() && event.key == Key::A)) return executeBuiltinCommand("edit.select_all");
    return CommandResult::NotFound;
}

bool Label::onKeyDown(const KeyEvent& event) {
    if (!selectable_ || !interactive() || !event.pressed) return false;
    if (event.key == Key::Escape && hasSelection()) {
        clearSelection();
        return true;
    }
    if (event.editShortcut() && !event.alt && !event.shift) {
        if (event.key == Key::C) {
            return executeBuiltinCommand("edit.copy") == CommandResult::Executed;
        }
        if (event.key == Key::A) {
            return executeBuiltinCommand("edit.select_all") == CommandResult::Executed;
        }
    }
    return false;
}

void Label::paint(Canvas& canvas) {
    const Rect box = frame();
    if (box.width <= 0 || box.height <= 0) return;
    if (boxBackground_.a > 0) canvas.fillRect(box, boxBackground_, boxRadius_);
    if (boxBorder_.a > 0 && boxBorderWidth_ > 0) {
        const float half = boxBorderWidth_ / 2;
        canvas.strokeRect({box.x + half, box.y + half, box.width - boxBorderWidth_, box.height - boxBorderWidth_},
                          boxBorder_, std::max(0.0f, boxRadius_ - half), boxBorderWidth_);
    }
    const auto& value = text();
    const bool drawSelection = selectable_ && hasSelection() && !value.empty();
    ResolvedLabelLayout resolved;
    if (!resolveLabelLayout(
            box, padding_, indicatorDiameter_, indicatorGap_,
            fontSize_, fontWeight_, textDpiScale(), textFontFamily(), align_,
            textWrapping_, maxLines_, lineHeight_, textOptions_, textSpans_,
            value, drawSelection, resolved)) {
        return;
    }
    canvas.save();
    canvas.clipRect(resolved.bounds);
    const Color foreground = disabled() ? Color{148, 163, 184} : color_;
    if (resolved.diameter > 0) {
        Color indicatorColor = foreground;
        if (!disabled() && !textSpans_.empty() && textSpans_.front().start == 0 && textSpans_.front().foreground.a > 0)
            indicatorColor = textSpans_.front().foreground;
        canvas.fillEllipse({resolved.bounds.x, resolved.bounds.y + (resolved.bounds.height - resolved.diameter) / 2, resolved.diameter, resolved.diameter}, indicatorColor);
    }
    if (drawSelection && resolved.layout && resolved.area.width > 0) {
        const std::size_t start = std::min(std::min(selectionAnchor_, selectionFocus_), value.size());
        const std::size_t end = std::min(std::max(selectionAnchor_, selectionFocus_), value.size());
        if (start < end) {
            const Color selectionFill{59, 130, 246, 92};
            for (const auto& r : resolved.layout->selection(start, end)) {
                canvas.fillRect({resolved.area.x + r.x, resolved.area.y + r.y, r.width, r.height}, selectionFill, 2.0f);
            }
        }
    }
    if (resolved.area.width > 0) canvas.drawTextBlock(value, resolved.area, foreground, resolved.style);
    canvas.restore();
}

} // namespace oneui
