use super::{check, View, VmResult};
use crate::{sys, Rect};

/// Read-only native geometry. No widget handle or ownership is exposed.
#[derive(Clone, Copy, Debug)]
pub struct ElementMetrics {
    pub frame: Rect,
    pub scrollable: bool,
    pub scroll_x: f32,
    pub scroll_y: f32,
    pub max_scroll_y: f32,
}
impl View {
    /// Last committed bounds of the first visible, positive-size named control.
    /// Repeated labels are allowed; hidden ancestors are excluded. No flush or
    /// paint occurs, so this is suitable for lightweight onboarding anchors.
    pub fn first_visible_element_frame(&self, name: &str) -> VmResult<Rect> {
        let mut value: sys::OneUiViewElementMetrics = unsafe { std::mem::zeroed() };
        value.struct_size = std::mem::size_of_val(&value) as u32;
        check(unsafe {
            sys::oneui_view_first_visible_element_metrics(
                self.raw.as_ptr(), sys::OneUiUtf8String::from_str(name), &mut value,
            )
        })?;
        Ok(Rect { x: value.x, y: value.y, width: value.width, height: value.height })
    }
    /// Last committed pane geometry, addressed by stable key rather than label.
    pub fn dock_item_frame(&self, workspace: &str, pane: &str) -> VmResult<Rect> {
        let mut value: sys::OneUiViewElementMetrics = unsafe { std::mem::zeroed() };
        value.struct_size = std::mem::size_of_val(&value) as u32;
        check(unsafe {
            sys::oneui_view_dock_item_metrics(
                self.raw.as_ptr(),
                sys::OneUiUtf8String::from_str(workspace),
                sys::OneUiUtf8String::from_str(pane),
                &mut value,
            )
        })?;
        Ok(Rect {
            x: value.x,
            y: value.y,
            width: value.width,
            height: value.height,
        })
    }
    /// Dispatch a standard workspace action through the same intent/ack contract as input.
    pub fn dock_action(&self, name: &str, action: DockAction, pane: &str, flag: bool) -> VmResult {
        check(unsafe {
            sys::oneui_view_dock_action(
                self.raw.as_ptr(),
                sys::OneUiUtf8String::from_str(name),
                action as i32,
                sys::OneUiUtf8String::from_str(pane),
                i32::from(flag),
            )
        })
    }
    pub fn element_focused(&self, name: &str) -> VmResult<bool> {
        let mut focused = 0;
        check(unsafe {
            sys::oneui_view_element_focused(
                self.raw.as_ptr(),
                sys::OneUiUtf8String::from_str(name),
                &mut focused,
            )
        })?;
        Ok(focused != 0)
    }

    /// Own resolved visibility after layout, including container-query display.
    /// Does not include ancestor/window visibility, flush or expose a widget.
    pub fn element_visible(&self, name: &str) -> VmResult<bool> {
        let mut visible = 0;
        check(unsafe { sys::oneui_view_element_visible(self.raw.as_ptr(),
            sys::OneUiUtf8String::from_str(name), &mut visible) })?;
        Ok(visible != 0)
    }
    /// Scroll a named VirtualTemplateList directly to a row key.
    pub fn scroll_element_to_key(&self, name: &str, key: &str) -> VmResult {
        check(unsafe {
            sys::oneui_view_scroll_element(
                self.raw.as_ptr(),
                sys::OneUiUtf8String::from_str(name),
                sys::OneUiUtf8String::from_str(key),
                0,
            )
        })
    }
    /// Scroll a named VirtualTemplateList or ScrollView directly to its end.
    pub fn scroll_element_to_end(&self, name: &str) -> VmResult {
        check(unsafe {
            sys::oneui_view_scroll_element(
                self.raw.as_ptr(),
                sys::OneUiUtf8String::from_str(name),
                sys::OneUiUtf8String::from_str(""),
                1,
            )
        })
    }
    /// Query a unique accessible name, including names bound in repeat rows.
    /// Returns the last committed layout without flushing or calling the VM.
    pub fn element_metrics(&self, name: &str) -> VmResult<ElementMetrics> {
        let mut value: sys::OneUiViewElementMetrics = unsafe { std::mem::zeroed() };
        value.struct_size = std::mem::size_of_val(&value) as u32;
        check(unsafe {
            sys::oneui_view_element_metrics(
                self.raw.as_ptr(),
                sys::OneUiUtf8String::from_str(name),
                &mut value,
            )
        })?;
        Ok(ElementMetrics {
            frame: Rect {
                x: value.x,
                y: value.y,
                width: value.width,
                height: value.height,
            },
            scrollable: value.scrollable != 0,
            scroll_x: value.scroll_x,
            scroll_y: value.scroll_y,
            max_scroll_y: value.max_scroll_y,
        })
    }
}

#[derive(Clone, Copy, Debug)]
#[repr(i32)]
pub enum DockAction {
    Float = 0,
    Pin = 1,
    Raise = 2,
    Maximize = 3,
    Visibility = 4,
    Redock = 5,
}

impl super::ViewMount {
    /// Restore native keyboard focus to a uniquely named element in this mount.
    /// Call outside VM callbacks, after its view has been attached.
    pub fn focus_element(&self, name: &str, focus_visible: bool) -> VmResult<bool> {
        let mut focused = 0;
        check(unsafe {
            sys::oneui_view_mount_focus_element(
                self.raw.as_ptr(),
                sys::OneUiUtf8String::from_str(name),
                i32::from(focus_visible),
                &mut focused,
            )
        })?;
        Ok(focused != 0)
    }
}
