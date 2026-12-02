//! Optional Win32 WebView2 host from the OneUI SDK.

use crate::{sys, UiDispatcher, Window};
use std::ffi::c_void;
use std::marker::PhantomData;
use std::os::windows::ffi::OsStrExt;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::path::Path;
use std::ptr::{self, NonNull};
use std::rc::Rc;
use std::slice;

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

/// An optional child surface owned by a OneUI window. The caller supplies
/// physical client bounds and visibility when the surrounding layout changes.
pub struct WebView2 {
    native: NonNull<c_void>,
    _ui_thread: PhantomData<Rc<()>>,
    filter: Option<Box<NavigationFilter>>,
}

impl WebView2 {
    /// Starts initialization on the window's UI thread using the system runtime.
    /// The profile directory must be absolute and writable by the current user.
    /// Use `state` after pumping the UI dispatcher to check availability.
    pub fn new(window: &Window, profile: &Path) -> Option<Self> {
        Self::attach(&window.dispatcher(), profile)
    }

    /// Attaches to an existing window from its owning UI thread.
    pub fn attach(dispatcher: &UiDispatcher, profile: &Path) -> Option<Self> {
        if !profile.is_absolute() {
            return None;
        }
        let profile = wide(profile.as_os_str().encode_wide())?;
        // The native host observes HWND teardown, including when this Rust
        // handle is retained after the parent window closes.
        let native = unsafe {
            dispatcher
                .with_platform_handle(|parent| oneui_webview2_create(parent, profile.as_ptr()))
        }?;
        Some(Self {
            native: NonNull::new(native)?,
            _ui_thread: PhantomData,
            filter: None,
        })
    }

    pub fn state(&self) -> State {
        match unsafe { oneui_webview2_state(self.native.as_ptr()) } {
            0 => State::Initializing,
            1 => State::Ready,
            2 => State::RuntimeUnavailable,
            _ => State::Failed(unsafe { oneui_webview2_error(self.native.as_ptr()) }),
        }
    }

    /// Positions the view in physical pixels relative to the parent's client area.
    pub fn set_bounds(&self, x: i32, y: i32, width: i32, height: i32) {
        unsafe { oneui_webview2_set_bounds(self.native.as_ptr(), x, y, width, height) };
    }

    pub fn set_visible(&self, visible: bool) {
        unsafe { oneui_webview2_set_visible(self.native.as_ptr(), i32::from(visible)) };
    }

    pub fn focus(&self) -> bool {
        unsafe { oneui_webview2_focus(self.native.as_ptr()) != 0 }
    }

    /// Filters top-level navigation and redirects. Return true to allow a URI.
    /// The callback should only decide policy. Schedule UI changes after it returns.
    pub fn set_navigation_filter(&mut self, filter: impl Fn(&str) -> bool + 'static) {
        let mut filter = Box::new(NavigationFilter(Rc::new(filter)));
        let user_data = (&mut *filter as *mut NavigationFilter).cast();
        unsafe {
            oneui_webview2_set_navigation_filter(
                self.native.as_ptr(),
                Some(filter_navigation),
                user_data,
            );
        }
        self.filter = Some(filter);
    }

    pub fn navigate(&self, uri: &str) -> bool {
        let Some(uri) = wide(uri.encode_utf16()) else {
            return false;
        };
        unsafe { oneui_webview2_navigate(self.native.as_ptr(), uri.as_ptr()) != 0 }
    }

    /// Runs trusted host-owned script in this document and after navigation.
    /// An empty string clears the script for subsequent navigations.
    pub fn set_document_script(&self, script: &str) -> bool {
        let Some(script) = wide(script.encode_utf16()) else {
            return false;
        };
        unsafe { oneui_webview2_set_document_script(self.native.as_ptr(), script.as_ptr()) != 0 }
    }

    pub fn navigation_state(&self) -> NavigationState {
        match unsafe { oneui_webview2_navigation_state(self.native.as_ptr()) } {
            1 => NavigationState::Loading,
            2 => NavigationState::Succeeded,
            3 => NavigationState::Failed,
            _ => NavigationState::Idle,
        }
    }

    pub fn document_title(&self) -> Option<String> {
        let native = self.native.as_ptr();
        let size = unsafe { oneui_webview2_document_title(native, ptr::null_mut(), 0) };
        if size == 0 {
            return None;
        }
        let mut text = vec![0; size];
        let written = unsafe { oneui_webview2_document_title(native, text.as_mut_ptr(), size) };
        if written == 0 || written > size {
            return None;
        }
        Some(String::from_utf16_lossy(&text[..written - 1]))
    }
}

impl UiDispatcher {
    /// Borrows the platform handle for a synchronous operation on the owning
    /// window thread. The caller must not let the handle escape the callback.
    pub unsafe fn with_platform_handle<R>(
        &self,
        callback: impl FnOnce(*mut c_void) -> R,
    ) -> Option<R> {
        if std::thread::current().id() != self.state.ui_thread {
            return None;
        }
        self.state
            .with_raw(|raw| callback(unsafe { sys::oneui_window_native_handle(raw) }))
    }
}

impl Drop for WebView2 {
    fn drop(&mut self) {
        unsafe {
            oneui_webview2_set_navigation_filter(self.native.as_ptr(), None, ptr::null_mut());
            oneui_webview2_destroy(self.native.as_ptr());
        }
    }
}

fn wide(value: impl Iterator<Item = u16>) -> Option<Vec<u16>> {
    let mut encoded: Vec<_> = value.collect();
    if encoded.contains(&0) {
        return None;
    }
    encoded.push(0);
    Some(encoded)
}

unsafe extern "C" fn filter_navigation(uri: *const u16, user_data: *mut c_void) -> i32 {
    if uri.is_null() || user_data.is_null() {
        return 0;
    }
    let callback = unsafe { Rc::clone(&(*user_data.cast::<NavigationFilter>()).0) };
    let mut len = 0;
    while unsafe { *uri.add(len) } != 0 {
        len += 1;
    }
    let uri = String::from_utf16_lossy(unsafe { slice::from_raw_parts(uri, len) });
    i32::from(catch_unwind(AssertUnwindSafe(|| callback(&uri))).unwrap_or(false))
}

#[link(name = "oneui_webview2", kind = "dylib")]
extern "C" {
    fn oneui_webview2_create(parent: *mut c_void, profile: *const u16) -> *mut c_void;
    fn oneui_webview2_destroy(view: *mut c_void);
    fn oneui_webview2_state(view: *const c_void) -> i32;
    fn oneui_webview2_error(view: *const c_void) -> i32;
    fn oneui_webview2_set_bounds(view: *mut c_void, x: i32, y: i32, width: i32, height: i32);
    fn oneui_webview2_set_visible(view: *mut c_void, visible: i32);
    fn oneui_webview2_focus(view: *mut c_void) -> i32;
    fn oneui_webview2_set_navigation_filter(
        view: *mut c_void,
        filter: Option<unsafe extern "C" fn(*const u16, *mut c_void) -> i32>,
        user_data: *mut c_void,
    );
    fn oneui_webview2_navigate(view: *mut c_void, uri: *const u16) -> i32;
    fn oneui_webview2_set_document_script(view: *mut c_void, script: *const u16) -> i32;
    fn oneui_webview2_navigation_state(view: *const c_void) -> i32;
    fn oneui_webview2_document_title(
        view: *const c_void,
        buffer: *mut u16,
        capacity: usize,
    ) -> usize;
}
