//! Optional macOS WKWebView host from the OneUI SDK.

use crate::{UiDispatcher, Window};
use std::ffi::{c_char, c_int, c_long, c_void, CStr, CString};
use std::marker::PhantomData;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::ptr::{self, NonNull};
use std::rc::Rc;

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum State {
    Initializing,
    Ready,
    RuntimeUnavailable,
    Failed(i32),
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum NavigationState {
    Idle,
    Loading,
    Succeeded,
    Failed,
}

struct NavigationFilter(Rc<dyn Fn(&str) -> bool>);

/// An optional WKWebView child surface owned by a OneUI macOS window.
/// The caller supplies logical point bounds (top-left origin) and visibility
/// when the surrounding layout changes.
pub struct WkWebView {
    native: NonNull<c_void>,
    _ui_thread: PhantomData<Rc<()>>,
    filter: Option<Box<NavigationFilter>>,
}

impl WkWebView {
    /// Attaches a system WKWebView to the window on its owning main thread.
    pub fn new(window: &Window, profile_id: &str) -> Option<Self> {
        Self::attach(&window.dispatcher(), profile_id)
    }

    /// Attaches to an existing window from its owning main UI thread.
    pub fn attach(dispatcher: &UiDispatcher, profile_id: &str) -> Option<Self> {
        let profile = CString::new(profile_id).ok()?;
        let native = unsafe {
            dispatcher
                .with_platform_handle(|parent| oneui_wkwebview_create(parent, profile.as_ptr()))
        }?;
        Some(Self {
            native: NonNull::new(native)?,
            _ui_thread: PhantomData,
            filter: None,
        })
    }

    pub fn state(&self) -> State {
        match unsafe { oneui_wkwebview_state(self.native.as_ptr()) } {
            0 => State::Initializing,
            1 => State::Ready,
            2 => State::RuntimeUnavailable,
            _ => State::Failed(unsafe { oneui_wkwebview_error(self.native.as_ptr()) } as i32),
        }
    }

    /// Positions the view in logical points relative to the parent's content area.
    pub fn set_bounds(&self, x: i32, y: i32, width: i32, height: i32) {
        unsafe { oneui_wkwebview_set_bounds(self.native.as_ptr(), x, y, width, height) };
    }

    /// Returns the parent view's logical point size.
    pub fn parent_size(&self) -> Option<(i32, i32)> {
        let mut width: c_int = 0;
        let mut height: c_int = 0;
        let ok =
            unsafe { oneui_wkwebview_parent_size(self.native.as_ptr(), &mut width, &mut height) };
        (ok != 0).then_some((width, height))
    }

    pub fn set_visible(&self, visible: bool) {
        unsafe { oneui_wkwebview_set_visible(self.native.as_ptr(), c_int::from(visible)) };
    }

    pub fn focus(&self) -> bool {
        unsafe { oneui_wkwebview_focus(self.native.as_ptr()) != 0 }
    }

    /// Filters top-level navigation and redirects. Return true to allow a URI.
    /// The callback should only decide policy. Schedule UI changes after it returns.
    pub fn set_navigation_filter(&mut self, filter: impl Fn(&str) -> bool + 'static) {
        let mut filter = Box::new(NavigationFilter(Rc::new(filter)));
        let user_data = (&mut *filter as *mut NavigationFilter).cast();
        unsafe {
            oneui_wkwebview_set_navigation_filter(
                self.native.as_ptr(),
                Some(filter_navigation),
                user_data,
            );
        }
        self.filter = Some(filter);
    }

    pub fn navigate(&self, uri: &str) -> bool {
        let Ok(uri) = CString::new(uri) else {
            return false;
        };
        unsafe { oneui_wkwebview_navigate(self.native.as_ptr(), uri.as_ptr()) != 0 }
    }

    /// Runs trusted host-owned script in this document and after navigation.
    /// An empty string clears the script for subsequent navigations.
    pub fn set_document_script(&self, script: &str) -> bool {
        let Ok(script) = CString::new(script) else {
            return false;
        };
        unsafe { oneui_wkwebview_set_document_script(self.native.as_ptr(), script.as_ptr()) != 0 }
    }

    pub fn navigation_state(&self) -> NavigationState {
        match unsafe { oneui_wkwebview_navigation_state(self.native.as_ptr()) } {
            1 => NavigationState::Loading,
            2 => NavigationState::Succeeded,
            3 => NavigationState::Failed,
            _ => NavigationState::Idle,
        }
    }

    pub fn document_title(&self) -> Option<String> {
        let native = self.native.as_ptr();
        let size = unsafe { oneui_wkwebview_document_title(native, ptr::null_mut(), 0) };
        if size == 0 {
            return None;
        }
        let mut bytes = vec![0u8; size];
        let written = unsafe {
            oneui_wkwebview_document_title(native, bytes.as_mut_ptr().cast::<c_char>(), size)
        };
        if written == 0 || written > size {
            return None;
        }
        Some(String::from_utf8_lossy(&bytes[..written - 1]).into_owned())
    }
}

impl Drop for WkWebView {
    fn drop(&mut self) {
        unsafe {
            oneui_wkwebview_set_navigation_filter(self.native.as_ptr(), None, ptr::null_mut());
            oneui_wkwebview_destroy(self.native.as_ptr());
        }
    }
}

unsafe extern "C" fn filter_navigation(uri: *const c_char, user_data: *mut c_void) -> c_int {
    if uri.is_null() || user_data.is_null() {
        return 0;
    }
    let callback = unsafe { Rc::clone(&(*user_data.cast::<NavigationFilter>()).0) };
    let uri = unsafe { CStr::from_ptr(uri) }.to_string_lossy();
    c_int::from(catch_unwind(AssertUnwindSafe(|| callback(&uri))).unwrap_or(false))
}

extern "C" {
    fn oneui_wkwebview_create(parent: *mut c_void, profile_id: *const c_char) -> *mut c_void;
    fn oneui_wkwebview_destroy(view: *mut c_void);
    fn oneui_wkwebview_state(view: *const c_void) -> c_int;
    fn oneui_wkwebview_error(view: *const c_void) -> c_long;
    fn oneui_wkwebview_set_bounds(
        view: *mut c_void,
        x: c_int,
        y: c_int,
        width: c_int,
        height: c_int,
    );
    fn oneui_wkwebview_parent_size(
        view: *const c_void,
        width: *mut c_int,
        height: *mut c_int,
    ) -> c_int;
    fn oneui_wkwebview_set_visible(view: *mut c_void, visible: c_int);
    fn oneui_wkwebview_focus(view: *mut c_void) -> c_int;
    fn oneui_wkwebview_set_navigation_filter(
        view: *mut c_void,
        filter: Option<unsafe extern "C" fn(*const c_char, *mut c_void) -> c_int>,
        user_data: *mut c_void,
    );
    fn oneui_wkwebview_navigate(view: *mut c_void, uri: *const c_char) -> c_int;
    fn oneui_wkwebview_set_document_script(view: *mut c_void, script: *const c_char) -> c_int;
    fn oneui_wkwebview_navigation_state(view: *const c_void) -> c_int;
    fn oneui_wkwebview_document_title(
        view: *const c_void,
        buffer: *mut c_char,
        capacity: usize,
    ) -> usize;
}
