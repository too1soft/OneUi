#pragma once

#include "oneui/export.h"
#include "oneui/animation.h"
#include "oneui/input/item_drag.h"
#include "oneui/icon.h"
#include "oneui/selection_model.h"
#include "oneui/style.h"
#include "oneui/widget.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace oneui {

enum class TableCellKind { Text, Percent };

struct TableColumn {
    std::wstring header;
    float width = 0.0f;
    TextAlign alignment = TextAlign::Left;
    bool action = false;
    TableCellKind kind = TableCellKind::Text;
};

// Optional visual metadata for product tables. Plain string rows remain fully
// supported; rich rows add the common icon/status treatments without forcing
// applications to rebuild table interaction and virtualization themselves.
struct TableCell {
    std::wstring text;
    std::optional<IconSymbol> leadingIcon;
    std::optional<IconSymbol> trailingIcon;
    std::optional<Color> foreground;
    std::optional<Color> indicator;
    TextAlign alignment = TextAlign::Left;
    int fontWeight = 400;
    float fontSize = 0.0f;
    float iconSize = 20.0f;
    std::wstring detail;
    std::wstring badge;
    std::optional<Color> badgeForeground;
    std::optional<Color> badgeBackground;
};

class ONEUI_API Table final : public Widget {
public:
    Table();

    void setColumns(std::vector<TableColumn> columns);
    // Container-query presentation: a prefix of authored columns, 0 = flexible.
    // Clearing the override restores every authored width without changing rows.
    void setColumnLayout(std::optional<std::vector<float>> widths,
                         std::optional<float> selectionWidth = {});
    void setColumnPresentation(int column, TextAlign alignment, bool action);
    // Percent accepts a finite decimal in 0..100 with an optional '%' suffix.
    // Invalid values retain their text and do not imply a zero measurement.
    void setColumnKind(int column, TableCellKind kind);
    void setHeaderHeight(float height);
    // Enables sortable headers. Activations use onCellAction(-1, column).
    void setHeaderSort(int column, bool descending);
    int headerSortColumn() const { return sortColumn_; }
    bool headerSortDescending() const { return sortDescending_; }
    void setOnCellAction(std::function<void(int, int)> callback);
    void setRows(std::vector<std::vector<std::wstring>> rows);
    void setRichRows(std::vector<std::vector<TableCell>> rows);
    // Replace keyed rows while remapping active row, range anchor and selection.
    bool reconcileRichRows(std::vector<std::vector<TableCell>> rows,
                           const std::vector<int>& oldToNew);
    // Project immutable source rows without recopying unchanged hidden cells.
    // Source snapshots must remain immutable. Invalid mappings leave rows intact.
    bool projectRichRows(const std::vector<std::shared_ptr<const std::vector<TableCell>>>& source,
                         const std::vector<std::size_t>& visible,
                         const std::vector<int>& oldToNew);
    // Structural deltas preserve selection, keyboard anchor and pixel scroll.
    // MOVE destination is measured after removal, matching OneView's protocol.
    bool insertRows(std::size_t index, std::vector<std::vector<std::wstring>> rows);
    bool eraseRows(std::size_t index, std::size_t count);
    bool moveRows(std::size_t index, std::size_t count, std::size_t to);
    bool updateRow(std::size_t index, std::vector<std::wstring> row);
    bool updateRichRow(std::size_t index, std::vector<TableCell> row);
    const std::vector<TableColumn>& columns() const;
    const std::vector<std::vector<std::wstring>>& rows() const;
    const std::vector<std::vector<TableCell>>& richRows() const;
    Rect rowFrame(int index) const;
    void setSelectionMode(SelectionMode mode);
    void setSelectedIndex(int index);
    int selectedIndex() const;
    void setSelectedIndices(std::vector<int> indices);
    const std::vector<int>& selectedIndices() const;
    void setRowHeight(float height);
    float rowHeight() const;
    void setWheelStep(float step);
    void setColumnDividersVisible(bool visible);
    void setSelectionColumnVisible(bool visible);
    void setSelectionColumnWidth(float width);
    bool columnDividersVisible() const;
    void setScrollOffset(float offset);
    float scrollOffset() const;
    float maxScrollOffset() const;
    void setOnChanged(std::function<void(int)> callback);
    void setOnSelectionChanged(std::function<void(const std::vector<int>&)> callback);
    void setOnActivated(std::function<void(int)> callback);
    void setOnEditRequested(std::function<void(int)> callback);
    void setOnDeleteRequested(std::function<void(const std::vector<int>&)> callback);
    void setOnContextMenuRequested(std::function<void(int, Point)> callback);
    void setReorderEnabled(bool enabled);
    bool reorderEnabled() const;
    void setOnReorderRequested(std::function<void(int, int)> callback);
    bool setItemDragIds(std::vector<std::wstring> ids);
    void setItemDragEnabled(bool enabled);
    bool itemDragEnabled() const;
    void setOnItemDrag(std::function<void(const ItemDragEvent&)> callback);
    void setStyleOverride(TableStyleOverride style);
    void clearStyleOverride();

    void paint(Canvas& canvas) override;
    bool onMouseMove(const MouseEvent& event) override;
    bool onMouseDown(const MouseEvent& event) override;
    bool onMouseUp(const MouseEvent& event) override;
    bool onMouseWheel(const MouseWheelEvent& event) override;
    bool onKeyDown(const KeyEvent& event) override;
    bool isFocusable() const override;
    const std::wstring* tooltipAt(Point point) const override;
    bool tickAnimations(double nowMs) override;
    AccessibilityInfo accessibilityInfo() const override;

private:
    void clearRowProjection();
    void remapRowsState(const std::vector<int>& oldToNew);
    TableStyle resolvedStyle() const;
    float columnWidth(int index, float remainingWidth, int flexibleCount) const;
    float effectiveRowHeight(float contentHeight) const;
    int hitRowIndex(Point point) const;
    int hitColumnIndex(Point point) const;
    Rect rowRect(int index, float height) const;
    Rect verticalThumbRect(float width, float contentHeight) const;
    void ensureSelectionVisible();
    void notifySelectionChanged(const std::vector<int>& previousIndices, int previousSelectedIndex);
    void resetReorderState();
    void emitItemDrag(ItemDragPhase phase, Point position);
    void updateReorderTarget(Point point);
    bool advanceScrollMotion(double nowMs);
    void resetScrollMotion(float offset);
    bool hasInteractionState() const override;
    void resetInteractionState() override;

    std::vector<TableColumn> columns_;
    void projectColumns();
    std::vector<std::vector<std::wstring>> rows_;
    std::vector<std::vector<TableCell>> richRows_;
    SelectionModel selection_;
    int hoveredIndex_ = -1;
    int pressedIndex_ = -1;
    int sortColumn_ = -1;
    bool sortDescending_ = false;
    int focusedHeader_ = -1;
    int pressedColumn_ = -1;
    bool draggingScrollbar_ = false;
    float scrollbarGrab_ = 0.0f;
    void dragScrollbar(float y);
    std::optional<float> headerHeight_;
    std::function<void(int, int)> onCellAction_;
    int pressedClickCount_ = 1;
    bool reorderEnabled_ = false;
    bool reordering_ = false;
    bool externalDragging_ = false;
    bool itemDragEnabled_ = false;
    Point reorderStartPoint_{};
    Point reorderCurrentPoint_{};
    int reorderSourceIndex_ = -1;
    int reorderTargetIndex_ = -1;
    int reorderInsertionIndex_ = -1;
    float rowHeight_ = 0.0f;
    float wheelStep_ = 36.0f;
    bool columnDividersVisible_ = true;
    bool selectionColumnVisible_ = false;
    bool pressedSelection_ = false;
    float selectionColumnWidth_ = 44.0f;
    float selectionGutter() const;
    float scrollOffset_ = 0.0f;
    SmoothScrollMotion scrollMotion_;
    std::optional<TableStyleOverride> styleOverride_;
    std::function<void(int)> onChanged_;
    std::function<void(const std::vector<int>&)> onSelectionChanged_;
    std::function<void(int)> onActivated_;
    std::function<void(int)> onEditRequested_;
    std::function<void(const std::vector<int>&)> onDeleteRequested_;
    std::function<void(int, Point)> onContextMenuRequested_;
    std::function<void(int, int)> onReorderRequested_;
    std::vector<std::wstring> itemDragIds_;
    std::function<void(const ItemDragEvent&)> onItemDrag_;
    bool marqueeCandidate_ = false;
    bool marqueeActive_ = false;
    bool marqueeAdditive_ = false;
    Point marqueeStart_{};
    Point marqueeCurrent_{};
    std::vector<int> marqueeBaseSelection_;
};

} // namespace oneui
