    DWORD windowStyle() const {
        if (options_.fullscreen) {
            // Keep WS_THICKFRAME (for borderless, where WM_NCCALCSIZE removes all non-client
            // frame) or WS_BORDER (for standard fullscreen, QTBUG-41309 HasBorderInFullScreen)
            // so Windows DWM + WGL OpenGL ICDs do not promote the window into Exclusive
            // Fullscreen / Direct Flip bypass and hide the hardware cursor on external
            // primary monitors of hybrid-GPU laptops.
            return options_.borderless
                ? (WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX)
                : (WS_POPUP | WS_BORDER);
        }
        if (options_.borderless) {
            // 纯 WS_POPUP 没有 DWM 投影，浅色桌面上窗口边缘看不清。加 WS_THICKFRAME
            // 让系统按标准窗口绘制投影；可见的非客户区边框随后由 WM_NCCALCSIZE 抹掉，
            // 视觉仍是无边框。最大化走自定义逻辑(applyBorderlessMaximize)，故不加
            // WS_MAXIMIZEBOX，避免系统 SW_MAXIMIZE 与自定义状态冲突。
            return WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX;
        }

        DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        if (options_.resizable) {
            style |= WS_THICKFRAME | WS_MAXIMIZEBOX;
        }
        return style;
    }

    DWORD windowExStyle() const {
        DWORD exStyle = WS_EX_APPWINDOW;
        if (options_.topmost) {
            exStyle |= WS_EX_TOPMOST;
        }
        return exStyle;
    }

    LRESULT hitTestBorderlessWindow(LPARAM lParam) {
        if (!hwnd_ || !options_.borderless || options_.fullscreen) {
            return HTNOWHERE;
        }

        RECT windowRect{};
        if (!GetWindowRect(hwnd_, &windowRect)) {
            return HTNOWHERE;
        }

        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        const int localX = x - windowRect.left;
        const int localY = y - windowRect.top;
        const int width = windowRect.right - windowRect.left;
        const int height = windowRect.bottom - windowRect.top;
        const int resizeBorder = logicalToPhysicalCeil(6.0f);
        const int titleBarHeight = logicalToPhysicalCeil(titleBarHeightLogical_);
        const int titleButtonReservedWidth = logicalToPhysicalCeil(titleButtonReservedWidthLogical_);

        if (options_.resizable) {
            const bool left = localX >= 0 && localX < resizeBorder;
            const bool right = localX <= width && localX >= width - resizeBorder;
            const bool top = localY >= 0 && localY < resizeBorder;
            const bool bottom = localY <= height && localY >= height - resizeBorder;

            if (top && left) {
                return HTTOPLEFT;
            }
            if (top && right) {
                return HTTOPRIGHT;
            }
            if (bottom && left) {
                return HTBOTTOMLEFT;
            }
            if (bottom && right) {
                return HTBOTTOMRIGHT;
            }
            if (left) {
                return HTLEFT;
            }
            if (right) {
                return HTRIGHT;
            }
            if (top) {
                return HTTOP;
            }
            if (bottom) {
                return HTBOTTOM;
            }
        }

        const bool inTitleBar = localY >= 0 && localY < titleBarHeight;
        const auto alive = callbackWindowAlive_;
        // Caption controls may live on either edge. Use the rendered widget's
        // hit geometry rather than assuming every client uses Windows chrome.
        const bool layoutReady = inTitleBar && prepareInputLayout();
        if (!alive->load(std::memory_order_acquire)) return HTNOWHERE;
        if (layoutReady) {
            const Point point{localX / dpiScale(), localY / dpiScale()};
            const auto hitsControl = [&](const auto& self, const std::shared_ptr<Widget>& widget) -> bool {
                if (!widget || !widget->visible()) return false;
                if (const auto title = std::dynamic_pointer_cast<WindowTitleBar>(widget))
                    return title->hitsWindowButton(point);
                if (const auto view = std::dynamic_pointer_cast<View>(widget))
                    for (const auto& child : view->children()) if (self(self, child)) return true;
                return false;
            };
            if (hitsControl(hitsControl, content_)) return HTNOWHERE;
            if (platform::titleBarControlAt(content_, point)) return HTNOWHERE;
        }
        const bool hasInteractiveTitleBarRegion =
            titleBarInteractiveLeadingWidthLogical_ >= 0.0f
            && titleBarInteractiveTrailingWidthLogical_ >= 0.0f;
        if (inTitleBar && hasInteractiveTitleBarRegion) {
            const int interactiveLeft = logicalToPhysicalCeil(titleBarInteractiveLeadingWidthLogical_);
            const int interactiveRight =
                width - logicalToPhysicalCeil(titleBarInteractiveTrailingWidthLogical_);
            if (localX >= interactiveLeft && localX < interactiveRight) {
                return HTNOWHERE;
            }
        }
        const bool overWindowButtons = localX >= width - titleButtonReservedWidth;
        if (inTitleBar && !overWindowButtons) {
            return HTCAPTION;
        }

        return HTNOWHERE;
    }

    static constexpr int kCaptionWorkAreaTolerance = 2;

    static bool captionFillsWorkArea(const RECT& rect, const RECT& work) {
        return std::abs(rect.left - work.left) <= kCaptionWorkAreaTolerance
            && std::abs(rect.top - work.top) <= kCaptionWorkAreaTolerance
            && std::abs(rect.right - work.right) <= kCaptionWorkAreaTolerance
            && std::abs(rect.bottom - work.bottom) <= kCaptionWorkAreaTolerance;
    }

    LRESULT beginBorderlessCaptionDrag(LPARAM screenPosition) {
        const POINT origin{GET_X_LPARAM(screenPosition), GET_Y_LPARAM(screenPosition)};
        if (!borderlessMaximized_) {
            RECT rect{};
            MONITORINFO monitor{};
            monitor.cbSize = sizeof(monitor);
            const auto nearest = MonitorFromPoint(origin, MONITOR_DEFAULTTONEAREST);
            if (!GetWindowRect(hwnd_, &rect) || !nearest || !GetMonitorInfoW(nearest, &monitor)
                || !captionFillsWorkArea(rect, monitor.rcWork)) {
                // The system can move an ordinary window directly. A separate
                // DragDetect capture would consume the first movement before
                // the system's own move loop sees it.
                return DefWindowProcW(hwnd_, WM_NCLBUTTONDOWN, HTCAPTION, screenPosition);
            }
        }
        // A click on a maximized title bar must leave its state untouched.
        // Wait for the native drag threshold before restoring under the pointer.
        const auto alive = callbackWindowAlive_;
        if (!DragDetect(hwnd_, origin) || !alive->load(std::memory_order_acquire)) return 0;
        restoreBorderlessForCaptionDrag(origin.x, origin.y);
        ReleaseCapture();
        return DefWindowProcW(hwnd_, WM_SYSCOMMAND, SC_MOVE | HTCAPTION, screenPosition);
    }

    bool restoreBorderlessForCaptionDrag(int screenX, int screenY) {
        if (!hwnd_) {
            return false;
        }

        RECT maximizedRect{};
        if (!GetWindowRect(hwnd_, &maximizedRect)) {
            return false;
        }
        RECT restoreRect = savedBorderlessRect_;
        if (restoreRect.right <= restoreRect.left || restoreRect.bottom <= restoreRect.top) {
            if (!hasNormalPlacement_ || lastNormalRect_.right <= lastNormalRect_.left
                || lastNormalRect_.bottom <= lastNormalRect_.top) {
                return false;
            }
            restoreRect = lastNormalRect_;
        }

        POINT pointer{screenX, screenY};
        const HMONITOR monitor = MonitorFromPoint(pointer, MONITOR_DEFAULTTONEAREST);
        MONITORINFO monitorInfo{};
        monitorInfo.cbSize = sizeof(monitorInfo);
        if (!monitor || !GetMonitorInfoW(monitor, &monitorInfo)) {
            return false;
        }

        const RECT& work = monitorInfo.rcWork;
        const int workWidth = std::max(1L, work.right - work.left);
        const int workHeight = std::max(1L, work.bottom - work.top);
        const bool wasBorderlessMaximized = borderlessMaximized_;
        if (!wasBorderlessMaximized && !captionFillsWorkArea(maximizedRect, work)) {
            return false;
        }

        int restoreWidth = std::clamp(
            static_cast<int>(restoreRect.right - restoreRect.left),
            1,
            workWidth);
        int restoreHeight = std::clamp(
            static_cast<int>(restoreRect.bottom - restoreRect.top),
            1,
            workHeight);
        // A normal placement persisted at the exact work-area dimensions is
        // not a useful restore target.  Match the familiar restore-from-
        // maximized gesture while retaining enough room for dense workspaces.
        if (restoreWidth >= workWidth - kCaptionWorkAreaTolerance
            && restoreHeight >= workHeight - kCaptionWorkAreaTolerance) {
            restoreWidth = std::max(1, static_cast<int>(std::lround(workWidth * 0.78)));
            restoreHeight = std::max(1, static_cast<int>(std::lround(workHeight * 0.80)));
        }
        const int maximizedWidth = std::max(
            1,
            static_cast<int>(maximizedRect.right - maximizedRect.left));
        const float horizontalRatio = std::clamp(
            static_cast<float>(screenX - static_cast<int>(maximizedRect.left))
                / static_cast<float>(maximizedWidth),
            0.0f,
            1.0f);
        const int grabOffsetY = std::clamp(
            screenY - static_cast<int>(maximizedRect.top),
            0,
            std::max(0, logicalToPhysicalCeil(titleBarHeightLogical_) - 1));
        const int targetLeft = std::clamp(
            screenX - static_cast<int>(std::lround(horizontalRatio * restoreWidth)),
            static_cast<int>(work.left),
            static_cast<int>(work.right) - restoreWidth);
        const int targetTop = std::clamp(
            screenY - grabOffsetY,
            static_cast<int>(work.top),
            static_cast<int>(work.bottom) - restoreHeight);

        beginWindowStateChange();
        win32::GlGeometryTransitionGuard transitionGuard(glWorker_);
        borderlessMaximized_ = false;
        lastKnownMaximized_ = false;
        if (!SetWindowPos(
                hwnd_,
                nullptr,
                targetLeft,
                targetTop,
                restoreWidth,
                restoreHeight,
                SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE)) {
            borderlessMaximized_ = wasBorderlessMaximized;
            applyingWindowState_ = false;
            windowStatePaintPending_ = false;
            return false;
        }
        lastNormalRect_ = RECT{
            targetLeft,
            targetTop,
            targetLeft + restoreWidth,
            targetTop + restoreHeight};
        hasNormalPlacement_ = true;
        finishWindowStateChange();
        return true;
    }

    static bool rectCoversMonitor(const RECT& rect, const RECT& monitor) {
        return rect.left <= monitor.left && rect.top <= monitor.top
            && rect.right >= monitor.right && rect.bottom >= monitor.bottom;
    }

    bool coversFullMonitor() const {
        if (options_.fullscreen) return true;
        if (!hwnd_ || !borderlessMaximized_) return false;
        HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
        MONITORINFO monitorInfo{};
        monitorInfo.cbSize = sizeof(monitorInfo);
        if (!monitor || !GetMonitorInfoW(monitor, &monitorInfo)) return false;
        RECT windowRect{};
        return GetWindowRect(hwnd_, &windowRect) && rectCoversMonitor(windowRect, monitorInfo.rcMonitor);
    }

    void syncFullscreenDwmComposition(bool fullMonitor) {
        if (!hwnd_) {
            fullscreenDwmCompositionGuard_ = false;
            return;
        }
        if (backdrop_.active()) {
            // Backdrop already opts the redirected WGL surface into DWM composition.
            fullscreenDwmCompositionGuard_ = false;
            return;
        }
        if (fullscreenDwmCompositionGuard_ == fullMonitor) {
            return;
        }
        if (win32::WindowBackdrop::setFullscreenDwmComposition(hwnd_, fullMonitor)) {
            fullscreenDwmCompositionGuard_ = fullMonitor;
        } else if (!fullMonitor) {
            fullscreenDwmCompositionGuard_ = false;
        }
    }

    void resetCursorAfterStateChange() {
        lastCursorKind_ = CursorKind::Default;
        hasLastCursorPoint_ = false;
        if (!hwnd_ || !IsWindowVisible(hwnd_) || IsIconic(hwnd_)) {
            return;
        }
        POINT screenPt{};
        if (!GetCursorPos(&screenPt)) {
            return;
        }
        RECT windowRect{};
        if (!GetWindowRect(hwnd_, &windowRect) || !PtInRect(&windowRect, screenPt)) {
            return;
        }
        POINT clientPt = screenPt;
        if (ScreenToClient(hwnd_, &clientPt)) {
            updateCursor(logicalPointFromClientPixels(clientPt.x, clientPt.y), true);
        } else {
            SetCursor(cursorForKind(CursorKind::Default));
        }
    }

    void applyWindowState() {
        if (!hwnd_) {
            return;
        }

        beginWindowStateChange();
        win32::GlGeometryTransitionGuard transitionGuard(glWorker_);
        if (options_.borderless) {
            if (options_.fullscreen) {
                if (!fullscreenApplied_) {
                    GetWindowRect(hwnd_, &savedFullscreenRect_);
                    savedStyle_ = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_STYLE));
                    savedExStyle_ = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_EXSTYLE));
                    fullscreenApplied_ = true;
                }

                HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
                MONITORINFO monitorInfo{};
                monitorInfo.cbSize = sizeof(monitorInfo);
                GetMonitorInfoW(monitor, &monitorInfo);
                const RECT& bounds = monitorInfo.rcMonitor;
                // Keep WS_THICKFRAME + WS_MINIMIZEBOX (WM_NCCALCSIZE returns 0 so there is
                // zero visible border) and opt into DWM composition so WGL drivers never
                // promote fullscreen borderless windows into Exclusive Direct Flip and drop
                // the hardware mouse cursor on external primary monitors.
                const DWORD fullscreenStyle =
                    (WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX) | (IsWindowVisible(hwnd_) ? WS_VISIBLE : 0);
                SetWindowLongPtrW(hwnd_, GWL_STYLE, fullscreenStyle);
                SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, windowExStyle());
                if (backdrop_.active()) {
                    backdrop_.restore(hwnd_);
                } else {
                    const MARGINS margins{0, 0, 0, 0};
                    DwmExtendFrameIntoClientArea(hwnd_, &margins);
                    syncFullscreenDwmComposition(true);
                }
                sizeIndependentCornerPreference_ = 0;
                applyRoundedCorners();
                SetWindowPos(
                    hwnd_,
                    options_.topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                    bounds.left,
                    bounds.top,
                    bounds.right - bounds.left,
                    bounds.bottom - bounds.top,
                    SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
                finishWindowStateChange();
                return;
            }

            if (fullscreenApplied_) {
                fullscreenApplied_ = false;
                const DWORD restoreStyle =
                    (savedStyle_ ? (savedStyle_ & ~WS_VISIBLE) : windowStyle()) |
                    (IsWindowVisible(hwnd_) ? WS_VISIBLE : 0);
                const DWORD restoreExStyle = savedExStyle_ ? savedExStyle_ : windowExStyle();
                SetWindowLongPtrW(hwnd_, GWL_STYLE, restoreStyle);
                SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, restoreExStyle);
                applyBorderlessShadow();
                if (backdrop_.active()) {
                    backdrop_.restore(hwnd_);
                } else {
                    syncFullscreenDwmComposition(false);
                }
                sizeIndependentCornerPreference_ = 0;
                applyRoundedCorners();
                SetWindowPos(
                    hwnd_,
                    options_.topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                    savedFullscreenRect_.left,
                    savedFullscreenRect_.top,
                    savedFullscreenRect_.right - savedFullscreenRect_.left,
                    savedFullscreenRect_.bottom - savedFullscreenRect_.top,
                    SWP_FRAMECHANGED | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
                if (!backdrop_.active()) {
                    syncFullscreenDwmComposition(coversFullMonitor());
                }
                finishWindowStateChange();
                return;
            }

            finishWindowStateChange();
            return;
        }

        if (options_.fullscreen) {
            if (!fullscreenApplied_) {
                savedStyle_ = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_STYLE));
                savedExStyle_ = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_EXSTYLE));
                savedPlacement_.length = sizeof(savedPlacement_);
                GetWindowPlacement(hwnd_, &savedPlacement_);
                fullscreenApplied_ = true;
            }

            HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
            MONITORINFO monitorInfo{};
            monitorInfo.cbSize = sizeof(monitorInfo);
            GetMonitorInfoW(monitor, &monitorInfo);

            const DWORD fullscreenStyle = (WS_POPUP | WS_BORDER) | (IsWindowVisible(hwnd_) ? WS_VISIBLE : 0);
            SetWindowLongPtrW(hwnd_, GWL_STYLE, fullscreenStyle);
            SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, windowExStyle());
            syncFullscreenDwmComposition(true);
            SetWindowPos(
                hwnd_,
                options_.topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                monitorInfo.rcMonitor.left,
                monitorInfo.rcMonitor.top,
                monitorInfo.rcMonitor.right - monitorInfo.rcMonitor.left,
                monitorInfo.rcMonitor.bottom - monitorInfo.rcMonitor.top,
                SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
            finishWindowStateChange();
            return;
        }

        const DWORD style = fullscreenApplied_ ? savedStyle_ : windowStyle();
        const DWORD exStyle = fullscreenApplied_ ? savedExStyle_ : windowExStyle();
        SetWindowLongPtrW(hwnd_, GWL_STYLE, style);
        SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, exStyle);
        syncFullscreenDwmComposition(false);

        if (fullscreenApplied_) {
            SetWindowPlacement(hwnd_, &savedPlacement_);
            fullscreenApplied_ = false;
        }

        SetWindowPos(
            hwnd_,
            options_.topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
            0,
            0,
            0,
            0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
        finishWindowStateChange();
    }

    void beginWindowStateChange() {
        applyingWindowState_ = true;
        windowStatePaintPending_ = true;
    }

    void applyBorderlessMaximize(bool enabled) {
        if (!hwnd_ || borderlessMaximized_ == enabled) {
            return;
        }

        beginWindowStateChange();
        win32::GlGeometryTransitionGuard transitionGuard(glWorker_);
        const bool stepDownBackdrop = backdrop_.needsInteractiveMoveStepDown();
        if (stepDownBackdrop) {
            backdropMoveRestorePending_ = false;
            backdrop_.setInteractiveMove(hwnd_, true);
        }
        const auto scheduleBackdropRestore = [&] {
            if (!stepDownBackdrop) return;
            backdropMoveRestorePending_ = true;
            if (!PostMessageW(hwnd_, kOneUiBackdropRestore, 0, 0)) {
                finishInteractiveMoveBackdropRestore();
            }
        };
        if (enabled) {
            GetWindowRect(hwnd_, &savedBorderlessRect_);
            HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
            MONITORINFO monitorInfo{};
            monitorInfo.cbSize = sizeof(monitorInfo);
            GetMonitorInfoW(monitor, &monitorInfo);
            const RECT& work = monitorInfo.rcWork;
            borderlessMaximized_ = true;
            lastKnownMaximized_ = true;
            // When the taskbar is auto-hidden or on another monitor, rcWork equals
            // rcMonitor; engage the DWM composition guard so WGL does not promote
            // the maximized borderless window into Direct Flip and hide the cursor.
            syncFullscreenDwmComposition(rectCoversMonitor(work, monitorInfo.rcMonitor));
            SetWindowPos(
                hwnd_,
                nullptr,
                work.left,
                work.top,
                work.right - work.left,
                work.bottom - work.top,
                SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
            transitionGuard.release();
            scheduleBackdropRestore();
            if (!clientContentPainting_) {
                flushWindowStatePaint();
            } else {
                finishWindowStateChange();
            }
            return;
        }

        borderlessMaximized_ = false;
        lastKnownMaximized_ = false;
        syncFullscreenDwmComposition(false);
        SetWindowPos(
            hwnd_,
            nullptr,
            savedBorderlessRect_.left,
            savedBorderlessRect_.top,
            savedBorderlessRect_.right - savedBorderlessRect_.left,
            savedBorderlessRect_.bottom - savedBorderlessRect_.top,
            SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
        transitionGuard.release();
        scheduleBackdropRestore();
        if (!clientContentPainting_) {
            flushWindowStatePaint();
        } else {
            finishWindowStateChange();
        }
    }

    void finishWindowStateChange() {
        if (!hwnd_) {
            applyingWindowState_ = false;
            windowStatePaintPending_ = false;
            return;
        }
        if (!PostMessageW(hwnd_, kOneUiFinishWindowStatePaint, 0, 0)) {
            applyingWindowState_ = false;
            windowStatePaintPending_ = false;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void flushWindowStatePaint() {
        if (!hwnd_) {
            applyingWindowState_ = false;
            windowStatePaintPending_ = false;
            return;
        }

        applyingWindowState_ = false;
        if (!windowStatePaintPending_) {
            return;
        }

        windowStatePaintPending_ = false;
        const auto alive = callbackWindowAlive_;
        deliverClientSizeChanged();
        if (!alive->load(std::memory_order_acquire) || !hwnd_ || applyingWindowState_) {
            return;
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
        if (!interactiveResizeActive_) setMainThreadSwapInterval(0);
        flushInteractivePaint();
        if (!alive->load(std::memory_order_acquire) || !hwnd_) {
            return;
        }
        if (!interactiveResizeActive_) setMainThreadSwapInterval(1);
        resetCursorAfterStateChange();
        printRenderTrace(true);
    }

    void requestDeferredFullPaint() {
        if (!hwnd_) {
            return;
        }

        traceLiveResizeDamage("resize_native_full_damage", true);
        InvalidateRect(hwnd_, nullptr, FALSE);
        scheduleInteractivePaint();
    }

    bool hasPendingResizeFeedback() const {
        return hwnd_ && interactiveResizeActive_ && !resizeOverlayFailed_ &&
            liveResizeGeneration_ != presentedResizeGeneration_;
    }

    void scheduleResizeFeedback() {
        if (deferredFullPaintPending_ || !hasPendingResizeFeedback()) return;
        static const bool enabled = [] {
            wchar_t value[2]{};
            return GetEnvironmentVariableW(L"ONEUI_WIN32_POST_RESIZE_FEEDBACK", value, 2) == 1 && value[0] == L'1';
        }();
        if (!enabled || !glWorker_.drawsSoftwareResize()) return;
        const auto queued = HIWORD(GetQueueStatus(QS_POSTMESSAGE | QS_INPUT | QS_SENDMESSAGE));
        if (!(queued & QS_POSTMESSAGE) || (queued & (QS_INPUT | QS_SENDMESSAGE))) return;
        // WM_PAINT and WM_TIMER may wait for a continuously refilled posted
        // queue. One wake joins the queue behind work already posted.
        deferredFullPaintPending_ = PostMessageW(hwnd_, kOneUiDeferredFullPaint, 0, 0) != FALSE;
        if (deferredFullPaintPending_) traceResizeDispatch("resize_feedback_posted", kOneUiDeferredFullPaint);
    }

    void flushDeferredFullPaint() {
        if (!std::exchange(deferredFullPaintPending_, false) || !hasPendingResizeFeedback() ||
            clientContentPainting_ || IsIconic(hwnd_) || !glWorker_.drawsSoftwareResize()) return;
        const double interval = std::max<double>(USER_TIMER_MINIMUM, animationFrameIntervalMs());
        if (lastLiveResizePaintMs_ != 0.0 && currentTimeMs() - lastLiveResizePaintMs_ < interval) return;
        // Leave native and input-triggered painting armed if feedback would
        // delay a pending key, pointer or edit turn.
        if (inputPaintPending_ || coalescedEditPaintPending_ ||
            HIWORD(GetQueueStatus(QS_INPUT | QS_SENDMESSAGE))) {
            win32::requestInputTurnAfterPostedWork();
            traceResizeDispatch("resize_feedback_yield", kOneUiDeferredFullPaint);
            return;
        }
        traceResizeDispatch("resize_feedback_flush", kOneUiDeferredFullPaint);
        flushPendingPaint();
    }

    void handleDpiChanged(WPARAM wParam, LPARAM lParam) {
        const UINT dpiX = LOWORD(wParam);
        const float nextScale = scaleFromDpi(dpiX != 0 ? dpiX : static_cast<UINT>(std::round(dpiScale_ * kDefaultDpi)));
        if (nextScale <= 0.0f) {
            return;
        }

        const bool changed = std::abs(nextScale - dpiScale_) > 0.001f;
        dpiScale_ = nextScale;
        if (content_) content_->setTextEnvironment(defaultFontFamily_, dpiScale());
        {
            win32::GlGeometryTransitionGuard transitionGuard(glWorker_);
            if (changed) {
                paintSurface_.reset();
                paintSurfaceWidth_ = 0;
                paintSurfaceHeight_ = 0;
            }

            if (lParam && !options_.fullscreen && !borderlessMaximized_) {
                const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
                SetWindowPos(
                    hwnd_,
                    nullptr,
                    suggested->left,
                    suggested->top,
                    suggested->right - suggested->left,
                    suggested->bottom - suggested->top,
                    SWP_NOZORDER | SWP_NOACTIVATE);
            } else if (borderlessMaximized_ && !options_.fullscreen) {
                HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
                MONITORINFO info{};
                info.cbSize = sizeof(info);
                if (monitor && GetMonitorInfoW(monitor, &info)) {
                    const RECT& work = info.rcWork;
                    SetWindowPos(
                        hwnd_,
                        nullptr,
                        work.left,
                        work.top,
                        work.right - work.left,
                        work.bottom - work.top,
                        SWP_NOZORDER | SWP_NOACTIVATE);
                }
            }
            if (changed && backdrop_.active()) {
                backdrop_.restore(hwnd_);
                if (backdrop_.frostedLayer()) syncHostFrost(false);
            }
        }

        scheduleClientSizeChanged();
        requestDeferredFullPaint();
    }
