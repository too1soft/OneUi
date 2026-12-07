#include "oneui/component_selection.h"
#include "oneui/ui_declarative.h"
#include "oneui/layout/virtual_template_list.h"
#include "data_menu.h"
#include "tabs_presentation.h"
#include "oneui/controls/popup.h"
#include "oneui/controls/data_grid.h"
#include "oneui/controls/tree_view.h"
#include "oneui/controls/code_editor.h"
#include "oneui/layout/panel.h"
#include "internal/runtime_config.h"
namespace oneui::ui {
namespace {
const Builder& unstyledBuilder() {
    thread_local const Builder builder(StackEngine::Yoga, "");
    return builder;
}
} // namespace

Element Mount::make(std::string type, std::vector<Element> children, std::string classes) {
    return makeImpl(std::move(type), std::move(children), std::move(classes), false);
}

Element Mount::makePlainStack(std::string type, std::vector<Node> children, std::string classes, bool deferStyle) {
    if (!detail::componentSelected(type.c_str()))
        throw std::invalid_argument("Component not linked in this application: " + type);
    const oneui::detail::view_mount_timing::Scope measure(oneui::detail::view_mount_timing::Create);
    const auto& builder = unstyledBuilder();
    auto node = type == "Row" ? builder.flow(std::move(children)) : builder.column(std::move(children));
    Element result(std::move(node), std::move(type));
    result.classes = classes + " " + scope_;
    styles_->registerFresh(result, deferStyle);
    return result;
}

Element Mount::makeImpl(std::string type, std::vector<Element> children, std::string classes, bool deferStyle) {
    if (!detail::componentSelected(type.c_str()))
        throw std::invalid_argument("Component not linked in this application: " + type);
    const auto childNodes = [&children] {
        std::vector<Node> nodes;
        nodes.reserve(children.size());
        for (const auto& child : children) nodes.push_back(child);
        return nodes;
    };
    if (isPlainStack(type)) return makePlainStack(std::move(type), childNodes(), std::move(classes), deferStyle);
    const oneui::detail::view_mount_timing::Scope measure(oneui::detail::view_mount_timing::Create);
    if (ONEUI_COMPONENT_IS(type, NativeHost))
        throw std::invalid_argument("Use nativeHost(name) after registerNative");
    if (ONEUI_COMPONENT_IS(type, Workspace)) {
        std::map<std::string, Element> slots;
        for (auto &child : children) {
            if (child.component != "TitleBar" && child.component != "NavigationRail" &&
                child.component != "SessionBar" && child.component != "WorkspaceBody" &&
                child.component != "StatusBar")
                throw std::invalid_argument("Workspace requires named workspace regions");
            if (!slots.emplace(child.component, child).second)
                throw std::invalid_argument("Duplicate Workspace region");
        }
        if (!slots.count("WorkspaceBody"))
            throw std::invalid_argument("Workspace requires WorkspaceBody");
        std::vector<Element> center;
        if (slots.count("SessionBar"))
            center.push_back(slots.at("SessionBar"));
        center.push_back(slots.at("WorkspaceBody"));
        auto column = make("Column", center, "workspace-core");
        column.basis(0).grow();
        column.as<Stack>()->setGap(0);
        std::vector<Element> middle;
        if (slots.count("NavigationRail"))
            middle.push_back(slots.at("NavigationRail"));
        middle.push_back(column);
        auto row = make("Row", middle, "workspace-core");
        set(row, "align", L"stretch");
        set(row, "wrap", false);
        row.basis(0).grow();
        row.as<Stack>()->setGap(0);
        std::vector<Element> shell;
        if (slots.count("TitleBar"))
            shell.push_back(slots.at("TitleBar"));
        shell.push_back(row);
        if (slots.count("StatusBar"))
            shell.push_back(slots.at("StatusBar"));
        auto built = make("Column", shell, classes);
        Element result(built, type);
        result.classes = built.classes;
        result.grow();
        styles_->add(result);
        return result;
    }
    if (ONEUI_COMPONENT_IS(type, DockPanel)) {
        int headers = 0, bodies = 0, footers = 0;
        for (auto &child : children) {
            headers += ONEUI_COMPONENT_IS(child.component, PanelHeader);
            bodies += ONEUI_COMPONENT_IS(child.component, PanelBody);
            footers += ONEUI_COMPONENT_IS(child.component, PanelFooter);
        }
        if (headers != 1 || bodies != 1 || footers > 1 ||
            headers + bodies + footers != int(children.size()))
            throw std::invalid_argument(
                "DockPanel requires one PanelHeader, one PanelBody and optional PanelFooter");
        auto rank = [](const Element &e) {
            return ONEUI_COMPONENT_IS(e.component, PanelHeader) ? 0 : ONEUI_COMPONENT_IS(e.component, PanelBody) ? 1 : 2;
        };
        std::stable_sort(children.begin(), children.end(),
                         [&](const Element &a, const Element &b) { return rank(a) < rank(b); });
    }
    if (syntax::pagePattern(type)) {
        // Optional heading stays outside scrolling; a single ActionBar is
        // pinned below the form/detail body. Tables keep native scrolling.
        std::vector<Element> body, footer;
        for (auto &child : children) {
            if (ONEUI_COMPONENT_IS(child.component, ActionBar))
                footer.push_back(child);
            else
                body.push_back(child);
        }
        if (footer.size() > 1)
            throw std::invalid_argument("Page patterns accept at most one ActionBar");
        auto title = make("Text", {}, "page-title"), subtitle = make("Text", {}, "muted");
        title.widget->setVisible(false);
        subtitle.widget->setVisible(false);
        std::vector<Element> layout{title, subtitle};
        if (ONEUI_COMPONENT_IS(type, ListPage))
            layout.insert(layout.end(), body.begin(), body.end());
        else {
            auto content = make("Content", body);
            if (ONEUI_COMPONENT_IS(type, DetailPage))
                set(content, "max-width", 1040);
            layout.push_back(make("Scroll", {content}));
        }
        for (auto &bar : footer) {
            bar.shrink(0);
            layout.push_back(bar);
        }
        auto node = make("Column", layout, classes);
        Element page(node, type);
        page.classes = node.classes;
        page.title = title.as<Label>();
        page.hint = subtitle.as<Label>();
        page.grow();
        styles_->add(page);
        return page;
    }
    const auto& b = unstyledBuilder();
    if (ONEUI_COMPONENT_IS(type, FormRow)) {
        if (children.size() != 1)
            throw std::invalid_argument("FormRow needs one control");
        auto& control = children.front();
        const bool readOnly = ONEUI_COMPONENT_IS(control.component, Text) || ONEUI_COMPONENT_IS(control.component, Status);
        auto label = make("Text", {}, readOnly ? "field-label read-only-label" : "field-label");
        auto hint = make("Text", {}, "muted");
        hint.widget->setVisible(false);
        auto labels = make("Column", {label, hint}, "field-copy");
        labels.basis(260).grow();
        if (ONEUI_COMPONENT_IS(control.component, Text)) {
            control.classes += " field-value";
            styles_->add(control);
        }
        auto error = make("ValidationMessage");
        error.widget->setVisible(false);
        auto controlColumn = make("Column", {control, error}, "field-control");
        controlColumn.basis(300).grow();
        // The control belongs to this column from creation; the column's
        // cross-axis stretch supplies its width.
        auto controlFlex = control.flex;
        controlFlex.basis.reset();
        controlFlex.grow = 0;
        controlColumn.as<Stack>()->setFlex(control.widget, controlFlex);
        Element row(b.flow({labels, controlColumn}), type);
        row.classes = classes + " " + scope_;
        row.fieldControl = control.widget;
        row.title = label.as<Label>();
        row.hint = hint.as<Label>();
        row.error = error.as<Label>();
        styles_->addFresh(row);
        return row;
    }
    Node node{nullptr};
    std::shared_ptr<Stack> content;
    if(ONEUI_COMPONENT_IS(type, StateView))node=b.native(std::make_shared<StateView>());
    else if(ONEUI_COMPONENT_IS(type, Menu))node=b.native(std::make_shared<Menu>());
    else if(ONEUI_COMPONENT_IS(type, GridItem)) {
        if(children.size()!=1)throw std::invalid_argument("GridItem requires one child");
        node=b.native(std::make_shared<TemplateGridItem>(children[0].widget));
    }
    else if(ONEUI_COMPONENT_IS(type, ReorderableGrid)) {
        auto grid=std::make_shared<ReorderableGrid>();
        std::vector<std::shared_ptr<Widget>> items;
        for(const auto& child:children)items.push_back(child.widget);
        grid->setItems(templateGridItems(items));
        node=b.native(grid);
    }
    else if(ONEUI_COMPONENT_IS(type, Overlay)) {
        if(children.size()!=2)throw std::invalid_argument("Overlay requires base and foreground");
        node=b.native(std::make_shared<TemplateOverlay>(children[0].widget,children[1].widget));
    }
    else if(ONEUI_COMPONENT_IS(type, TemplateTable)) {
        if(children.size()!=2)throw std::invalid_argument("TemplateTable requires header and body");
        node=b.native(std::make_shared<TemplateTable>(children[0].widget,children[1].widget)).basis(0).grow();
    }
    else if(ONEUI_COMPONENT_IS(type, Dialog)) {
        if(children.size()!=2)throw std::invalid_argument("Dialog requires content and actions");
        auto dialog=std::make_shared<Dialog>();
        dialog->setContent(children[0].widget);
        dialog->setActions(children[1].widget);
        node=b.native(dialog);
    }
    else if(ONEUI_COMPONENT_IS(type, Popup)) {
        if(children.size()!=1)throw std::invalid_argument("Popup requires one content child");
        auto popup=std::make_shared<Popup>();
        popup->setContent(children[0].widget);
        popup->setInteractionMode(PopupInteractionMode::LightDismiss);
        node=b.native(popup);
    }
    else if(ONEUI_COMPONENT_IS(type, DataMenu))node=b.native(std::make_shared<views::DataMenu>());
    else if(ONEUI_COMPONENT_IS(type, List))node=b.native(std::make_shared<List>());
    else if(ONEUI_COMPONENT_IS(type, VirtualList))node=b.native(std::make_shared<VirtualList>());
    else if(ONEUI_COMPONENT_IS(type, VirtualTemplateList))node=b.native(std::make_shared<VirtualTemplateList>());
    else if(ONEUI_COMPONENT_IS(type, TreeView))node=b.native(std::make_shared<TreeView>());
    else if(ONEUI_COMPONENT_IS(type, Table))node=b.native(std::make_shared<Table>());
    else if(ONEUI_COMPONENT_IS(type, DataGrid))node=b.native(std::make_shared<DataGrid>()).basis(0).grow();
    else if(ONEUI_COMPONENT_IS(type, CodeEditor)) {
        auto editor=std::make_shared<CodeEditor>();
        editor->setClipboard(clipboard_);
        node=b.native(editor).basis(0).grow();
    }
    else if(ONEUI_COMPONENT_IS(type, FontPicker))node=b.native(std::make_shared<FontPicker>());
    else if(ONEUI_COMPONENT_IS(type, Slider))node=b.native(std::make_shared<Slider>());
    else if(ONEUI_COMPONENT_IS(type, InteractiveSurface)) {
        auto surface=std::make_shared<InteractiveSurface>();
        if(children.size()!=1)throw std::invalid_argument("InteractiveSurface requires one child");
        surface->setContent(children[0].widget);node=b.native(surface);
    } else if(ONEUI_COMPONENT_IS(type, Card)) {
        auto card=std::make_shared<Card>();if(children.size()!=1)throw std::invalid_argument("Card requires one child");card->setContent(children[0].widget);node=b.native(card);
    } else if(ONEUI_COMPONENT_IS(type, ThemeScope)) {
        auto scope=std::make_shared<ThemeScope>();if(children.size()!=1)throw std::invalid_argument("ThemeScope requires one child");scope->add(children[0].widget);node=b.native(scope);
    } else if(ONEUI_COMPONENT_IS(type, MediaSlot)) {
        auto slot=std::make_shared<MediaSlotView>();for(auto& child:children)slot->add(child.widget);node=b.native(slot);
    } else if(ONEUI_COMPONENT_IS(type, MediaPicker)||ONEUI_COMPONENT_IS(type, MediaPreview)) {
        std::set<std::string> slots;
        auto picker=ONEUI_COMPONENT_IS(type, MediaPicker)?std::make_shared<MediaPicker>():nullptr;
        auto preview=ONEUI_COMPONENT_IS(type, MediaPreview)?std::make_shared<MediaPreview>():nullptr;
        for(auto& child:children) {
            auto slot=child.as<MediaSlotView>();if(!slot||!slots.insert(slot->name).second)throw std::invalid_argument("Unique named media slots required");
            if(picker)picker->setSlot(slot->name,slot);else preview->setSlot(slot->name,slot);
        }
        node=picker?b.native(picker):b.native(preview);
    } else if(ONEUI_COMPONENT_IS(type, ContainerPage)) {
        auto page=std::make_shared<ContainerPage>();for(auto& child:children)page->add(child.widget);node=b.native(page);
    } else if(ONEUI_COMPONENT_IS(type, DragHandle) || ONEUI_COMPONENT_IS(type, DropSurface)) {
        std::shared_ptr<View> surface=ONEUI_COMPONENT_IS(type, DragHandle)?std::static_pointer_cast<View>(std::make_shared<DragHandle>()):std::static_pointer_cast<View>(std::make_shared<DropSurface>());
        for(auto& child:children)surface->add(child.widget);
        node=b.native(surface);
    } else if(ONEUI_COMPONENT_IS(type, HeaderSlot)) {
        auto slot=std::make_shared<PaneHeaderSlot>();
        for(auto& child:children)slot->add(child.widget);
        node=b.native(slot);
    } else if(ONEUI_COMPONENT_IS(type, PaneHeader)) {
        auto header=std::make_shared<PaneHeader>();std::set<std::string> names;
        for(auto& child:children) {
            auto slot=child.as<PaneHeaderSlot>();
            if(!names.insert(slot->name).second)throw std::invalid_argument("Duplicate PaneHeader slot");
            header->setSlot(slot->name,slot);
        }
        node=b.native(header);
    } else if (ONEUI_COMPONENT_IS(type, Text) || ONEUI_COMPONENT_IS(type, Status) || ONEUI_COMPONENT_IS(type, ValidationMessage)) {
        node = b.paragraph(L"");
        if (auto label = std::dynamic_pointer_cast<Label>(node.widget))
            label->setClipboard(clipboard_);
    } else if (ONEUI_COMPONENT_IS(type, TextArea)) {
        auto field = std::make_shared<TextArea>();
        field->setClipboard(clipboard_);
        node = b.native(std::move(field));
    } else if (ONEUI_COMPONENT_IS(type, Checkbox))
        node = b.native(std::make_shared<Checkbox>());
    else if (ONEUI_COMPONENT_IS(type, Input) || ONEUI_COMPONENT_IS(type, SearchInput)) {
        auto field = std::make_shared<TextField>();
        field->setClipboard(clipboard_);
        node = b.native(std::move(field));
    } else if (ONEUI_COMPONENT_IS(type, Checkbox))
        node = b.native(std::make_shared<Checkbox>());
    else if (ONEUI_COMPONENT_IS(type, Switch))
        node = b.native(std::make_shared<Switch>());
    else if (ONEUI_COMPONENT_IS(type, Select))
        node = b.native(std::make_shared<Select>());
    else if (ONEUI_COMPONENT_IS(type, Button) || ONEUI_COMPONENT_IS(type, ToolButton))
        node = b.button(L"", {});
    else if (ONEUI_COMPONENT_IS(type, Progress)) {
        auto progress = std::make_shared<ProgressBar>();
        progress->setPreferredSize({0, 6});
        node = b.native(progress).shrink(0);
    } else if (ONEUI_COMPONENT_IS(type, Tabs) || ONEUI_COMPONENT_IS(type, SegmentedControl)) {
        auto tabs = std::make_shared<Tabs>();
        tabs->setDocumentMode(true);
        tabs->setSizingMode(TabsSizingMode::Compact);
        tabs->setItemWidthRange(140, 240);
        tabs->setPreferredSize({0, 42});
        node = b.native(tabs).shrink(0);
    } else if (ONEUI_COMPONENT_IS(type, Icon)) {
        auto icon = std::make_shared<IconView>();
        icon->setPreferredSize({20, 20});
        node = b.native(icon).shrink(0);
    } else if (ONEUI_COMPONENT_IS(type, TimeSeriesChart)) {
        auto chart = std::make_shared<TimeSeriesChart>();
        chart->setPreferredSize({0, 90});
        chart->setRange(0, 100);
        chart->setGridLines(3);
        chart->setAxesVisible(false);
        chart->setLatestPointVisible(true);
        node = b.native(chart);
    } else if (ONEUI_COMPONENT_IS(type, SplitView)) {
        if (children.size() != 2)
            throw std::invalid_argument("SplitView requires exactly two children");
        auto split = std::make_shared<SplitView>();
        split->setFirst(children[0].widget);
        split->setSecond(children[1].widget);
        split->setGap(5);
        split->setResizable(true);
        split->setMinimumPaneExtent(80, 80);
        node = b.native(split).basis(0).grow();
    } else if (ONEUI_COMPONENT_IS(type, DataTable))
        node = b.native(std::make_shared<Table>()).grow();
    else if (ONEUI_COMPONENT_IS(type, Scroll)) {
        if (children.size() != 1)
            throw std::invalid_argument("Scroll needs one child");
        node = b.scroll(children.front()).grow();
    } else if (ONEUI_COMPONENT_IS(type, SidebarLayout) || ONEUI_COMPONENT_IS(type, MasterDetail)) {
        if (children.size() != 2)
            throw std::invalid_argument(type + " requires exactly two children");
        if (ONEUI_COMPONENT_IS(type, SidebarLayout) && children.front().component != "Sidebar")
            throw std::invalid_argument("SidebarLayout requires Sidebar first");
        node =
            b.native(std::make_shared<AdaptivePanes>(
                         ONEUI_COMPONENT_IS(type, SidebarLayout) ? PanePattern::Sidebar : PanePattern::MasterDetail,
                         children[0].widget, children[1].widget))
                .basis(0)
                .grow();
    } else if (ONEUI_COMPONENT_IS(type, Reveal)) {
        if (children.size() != 1)
            throw std::invalid_argument("Reveal needs one child");
        node = b.native(std::make_shared<Reveal>(children.front().widget)).shrink(0);
    } else if (ONEUI_COMPONENT_IS(type, Content)) {
        auto body = b.column(childNodes());
        body.basis(880).max(880).grow();
        content = body.as<Stack>();
        node = b.row({body});
        node.as<Stack>()->setAlign(StackAlign::Start);
    } else if (ONEUI_COMPONENT_IS(type, Toolbar) || ONEUI_COMPONENT_IS(type, ActionBar) ||
               ONEUI_COMPONENT_IS(type, FormGrid) || ONEUI_COMPONENT_IS(type, TitleBar) || ONEUI_COMPONENT_IS(type, SessionBar) ||
               ONEUI_COMPONENT_IS(type, PanelHeader) || ONEUI_COMPONENT_IS(type, PanelFooter) || ONEUI_COMPONENT_IS(type, StatusBar) ||
               ONEUI_COMPONENT_IS(type, WorkspaceBody))
        node = b.flow(childNodes());
    else if (ONEUI_COMPONENT_IS(type, MountPoint)) {
        // An attachment boundary paints nothing; Panel defaults to a white
        // fill and a 1px light border.
        auto slot = std::make_shared<Panel>();
        slot->setBackground(Color{0, 0, 0, 0});
        slot->setBorderWidth(0.0f);
        node = b.native(slot);
    }
    else if (syntax::components().count(type))
        node = b.column(childNodes());
    else
        throw std::invalid_argument("Unknown component: " + type);
    Element e(node, type);
    e.classes = classes + " " + scope_;
    e.content = std::move(content);
    if (ONEUI_COMPONENT_IS(type, Page))
        e.grow();
    if (ONEUI_COMPONENT_IS(type, DockPanel))
        for (auto &child : children)
            if (child.component != "PanelHeader")
                e.collapsible.push_back(child.widget);
    if (ONEUI_COMPONENT_IS(type, DockPanel) || ONEUI_COMPONENT_IS(type, PanelBody) || ONEUI_COMPONENT_IS(type, WorkspaceBody))
        e.basis(0).grow();
    if (ONEUI_COMPONENT_IS(type, PanelBody) || ONEUI_COMPONENT_IS(type, DockPanel))
        e.as<Stack>()->setGap(0);
    if (ONEUI_COMPONENT_IS(type, WorkspaceBody)) {
        e.as<Stack>()->setWrap(false);
        e.as<Stack>()->setAlign(StackAlign::Stretch);
    }
    if (ONEUI_COMPONENT_IS(type, TitleBar) || ONEUI_COMPONENT_IS(type, SessionBar) || ONEUI_COMPONENT_IS(type, PanelHeader) ||
        ONEUI_COMPONENT_IS(type, PanelFooter) || ONEUI_COMPONENT_IS(type, StatusBar)) {
        e.as<Stack>()->setWrap(false);
        e.as<Stack>()->setAlign(StackAlign::Center);
        e.basis(ONEUI_COMPONENT_IS(type, TitleBar)     ? 38
                : ONEUI_COMPONENT_IS(type, SessionBar) ? 42
                : ONEUI_COMPONENT_IS(type, StatusBar)  ? 38
                                       : 40)
            .shrink(0);
    }
    if (ONEUI_COMPONENT_IS(type, NavigationRail)) {
        e.basis(56).shrink(0);
        e.as<Stack>()->setAlign(StackAlign::Center);
    }
    if (ONEUI_COMPONENT_IS(type, Spacer))
        e.basis(0).grow();
    if (ONEUI_COMPONENT_IS(type, ToolButton))
        e.widget->setPreferredSize({32, 32});

    if (ONEUI_COMPONENT_IS(type, SegmentedControl)) {
        e.as<Tabs>()->setDocumentMode(false);
        e.as<Tabs>()->setSizingMode(TabsSizingMode::Equal);
    }
    if (ONEUI_COMPONENT_IS(type, Tabs)) {
        e.tabs = detail::makeAuthoredTabs(e.as<Tabs>());
        own(e.tabs);
    }
    if (ONEUI_COMPONENT_IS(type, SplitView))
        e.splitLimits = std::make_shared<Element::SplitLimits>();
    if (ONEUI_COMPONENT_IS(type, SearchInput))
        e.basis(280).grow();
    // Native Select supplies a width preference. A main-axis basis would turn
    // that width into a 140px height inside an imported slot's column wrapper.
    if (ONEUI_COMPONENT_IS(type, Toolbar) || ONEUI_COMPONENT_IS(type, ActionBar) || ONEUI_COMPONENT_IS(type, Header))
        e.shrink(0);
    if (ONEUI_COMPONENT_IS(type, Status))
        e.as<Label>()->setStatusIndicator(6, 8);
    if (ONEUI_COMPONENT_IS(type, DataTable)) {
        e.table = std::make_shared<KeyedTable>(e.as<Table>());
        own(e.table);
        e.as<Table>()->setRowHeight(44);
        e.as<Table>()->setColumnDividersVisible(false);
    }
    if (ONEUI_COMPONENT_IS(type, FormGrid)) {
        for (auto &child : children) {
            if (child.component != "FormRow")
                throw std::invalid_argument("FormGrid accepts FormRow children only");
            // Grid cells put labels above controls; Yoga owns wrapping and geometry.
            auto row = child.as<Stack>();
            row->setDirection(StackDirection::Column);
            row->setWrap(false);
            row->setAlign(StackAlign::Stretch);
            child.classes += " grid-field";
            styles_->add(child);
            StackFlex intrinsic;
            intrinsic.contentBasis = true;
            intrinsic.shrink = 0;
            for (auto &part : row->children())
                row->setFlex(part, intrinsic);
            e.as<Stack>()->setFlex(child.widget, {1, 1, 320, 0});
        }
    }
    if (ONEUI_COMPONENT_IS(type, Page) || ONEUI_COMPONENT_IS(type, Header) || ONEUI_COMPONENT_IS(type, Section) || ONEUI_COMPONENT_IS(type, EmptyState) ||
               ONEUI_COMPONENT_IS(type, LoadingState)) {
        auto title =
            make("Text", {}, ONEUI_COMPONENT_IS(type, Page) || ONEUI_COMPONENT_IS(type, Header) ? "heading" : "section-title");
        e.title = title.as<Label>();
        title.widget->setVisible(false);
        auto stack = e.as<Stack>();
        std::vector<std::shared_ptr<Widget>> widgets{title.widget};
        for (auto &child : children)
            widgets.push_back(child.widget);
        stack->reconcileChildren(std::move(widgets));
        stack->setFlex(title.widget, title.flex);
        if (ONEUI_COMPONENT_IS(type, EmptyState) || ONEUI_COMPONENT_IS(type, LoadingState)) {
            auto hint = make("Text", {}, "muted");
            hint.widget->setVisible(false);
            e.hint = hint.as<Label>();
            std::vector<std::shared_ptr<Widget>> content{title.widget, hint.widget};
            for (auto &child : children)
                content.push_back(child.widget);
            stack->reconcileChildren(std::move(content));
            stack->setFlex(hint.widget, hint.flex);
            if (ONEUI_COMPONENT_IS(type, LoadingState)) {
                e.title->setText(builtinText(BuiltinText::Loading));
                e.title->setVisible(true);
            }
        }
    }
    styles_->registerFresh(e, deferStyle);
    return e;
}
} // namespace oneui::ui

namespace oneui::ui {
void StyleRegistry::inheritTransient(const std::shared_ptr<StyleSheet>& sheet) {
    sheet_.setTransientStyleSheet(sheet);
    // Only Select consumes the separate popup palette. Leave repeat flow intact.
    for(const auto& entry:entries_)if(ONEUI_COMPONENT_IS(entry.component, Select))apply(entry,sheet_);
}
namespace {
thread_local std::map<const Widget*,StyleDiagnostic> diagnostics;
}
void pruneStyleDiagnostics() {
    if (!internal::layoutSnapshotStylesEnabled()) return;
    for(auto it=diagnostics.begin();it!=diagnostics.end();) {
        if(it->second.widget.expired())it=diagnostics.erase(it);else ++it;
    }
}
void rememberStyleDiagnostic(const std::shared_ptr<Widget>& widget,const StyleNode& node,const StyleBox& box) {
    if (!internal::layoutSnapshotStylesEnabled()) return;
    if(diagnostics.size()%256==0) pruneStyleDiagnostics();
    diagnostics[widget.get()]={widget,node,box};
}
std::vector<StyleDiagnostic> styleDiagnostics() {
    std::vector<StyleDiagnostic> result;
    if (!internal::layoutSnapshotStylesEnabled()) return result;
    for(auto it=diagnostics.begin();it!=diagnostics.end();) {
        if(it->second.widget.expired())it=diagnostics.erase(it);
        else {result.push_back(it->second);++it;}
    }
    return result;
}
}
