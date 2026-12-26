    void updateCursor(Point point, bool force = false) {
        if (!prepareInputLayout(point)) {
            if (force) {
                lastCursorKind_ = CursorKind::Default;
                SetCursor(cursorForKind(CursorKind::Default));
            }
            return;
        }
        CursorKind next = CursorKind::Default;
        if (content_ && content_->visible()) {
            next = content_->cursor(point);
        }

        // IME/text input can clear the OS cursor without changing our cached
        // kind. Restore it on mouse movement, even inside the same terminal.
        // A stationary pointer also needs a fresh hit test after the UI changes.
        const HCURSOR cursor = cursorForKind(next);
        if (!force && next == lastCursorKind_ && GetCursor() == cursor) {
            lastCursorPoint_ = point;
            hasLastCursorPoint_ = true;
            return;
        }

        lastCursorKind_ = next;
        lastCursorPoint_ = point;
        hasLastCursorPoint_ = true;
        SetCursor(cursor);
    }

    void dispatchMouseMove(Point point) {
        trackMouseLeave();
        const auto alive = callbackWindowAlive_;
        if (!prepareInputLayout(point)) {
            if (alive->load(std::memory_order_acquire)) clearTooltip();
            return;
        }

        updateTooltip(point);

        MouseEvent event{point};
        const bool changed = content_->onMouseMove(event);
        if (changed) {
            scheduleInputPaint();
        }
    }

    void updateTooltip(Point point) {
        if (tooltipWaitForMove_) {
            if (point.x == tooltipPoint_.x && point.y == tooltipPoint_.y) return;
            tooltipWaitForMove_ = false;
        }
        const std::wstring* next = content_ ? content_->tooltipAt(point) : nullptr;
        const std::wstring nextText = next ? *next : std::wstring{};
        tooltipPoint_ = point;
        if (nextText == hoveredTooltip_) {
            return;
        }
        if (hwnd_) {
            KillTimer(hwnd_, kOneUiTooltipTimer);
        }
        hoveredTooltip_ = nextText;
        const bool wasVisible = std::exchange(tooltipVisible_, false);
        if (!hoveredTooltip_.empty() && hwnd_) {
            SetTimer(hwnd_, kOneUiTooltipTimer, kOneUiTooltipDelayMs, nullptr);
        }
        if (wasVisible) requestRedraw();
    }

    void clearTooltip() {
        if (hoveredTooltip_.empty() && !tooltipVisible_) return;
        if (hwnd_) {
            KillTimer(hwnd_, kOneUiTooltipTimer);
        }
        hoveredTooltip_.clear();
        if (std::exchange(tooltipVisible_, false)) requestRedraw();
    }

    void dismissTooltipAt(Point point) {
        clearTooltip();
        // Native capture and hit testing can resend a move at the same
        // position after an interaction. Wait for the cursor to move.
        tooltipPoint_ = point;
        tooltipWaitForMove_ = true;
    }

    void paintTooltip(Canvas& canvas) const {
        if (!tooltipVisible_ || hoveredTooltip_.empty()) {
            return;
        }
        const auto viewport = canvas.viewportBounds();
        if (!viewport) {
            return;
        }
        constexpr float fontSize = 12.0f;
        constexpr float horizontalPadding = 10.0f;
        constexpr float height = 30.0f;
        const float width = std::clamp(
            canvas.measureTextWidth(hoveredTooltip_, fontSize, 500) + horizontalPadding * 2.0f,
            44.0f,
            520.0f);
        float x = tooltipPoint_.x + 12.0f;
        float y = tooltipPoint_.y + 18.0f;
        x = std::clamp(x, viewport->x + 6.0f, viewport->x + viewport->width - width - 6.0f);
        if (y + height > viewport->y + viewport->height - 6.0f) {
            y = tooltipPoint_.y - height - 10.0f;
        }
        y = std::max(viewport->y + 6.0f, y);
        const Rect frame{x, y, width, height};
        canvas.drawBoxShadow(frame, BoxShadow{Color{0, 0, 0, 120}, Point{0.0f, 6.0f}, 18.0f, 0.0f}, 7.0f);
        canvas.fillRect(frame, Color{22, 23, 27, 244}, 7.0f);
        canvas.strokeRect(frame, Color{255, 255, 255, 36}, 7.0f, 1.0f);
        canvas.drawTextStyledEllipsized(
            hoveredTooltip_,
            Rect{x + horizontalPadding, y, width - horizontalPadding * 2.0f, height},
            Color{236, 238, 242},
            fontSize,
            TextAlign::Left,
            500);
    }

    void flushInteractivePaint() {
        if (!hwnd_) {
            return;
        }

        // Native live resize/state feedback can run inside the OS modal loop.
        // Pointer/key input uses scheduleInputPaint so dispatch never waits for
        // a SwapBuffers call per hover/down/up message.
        const bool traceScroll = internal::scrollTraceEnabled();
        const double startMs = traceScroll ? internal::scrollTraceNowMs() : 0.0;
        flushPendingPaint();
        if (traceScroll) {
            internal::writeScrollTrace(internal::ScrollTraceEvent{
                "win32", "interactive_flush", reinterpret_cast<std::uintptr_t>(hwnd_),
                0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                internal::scrollTraceNowMs() - startMs, 0.0, 0.0});
        }
    }

    void scheduleInteractivePaint() {
        if (!hwnd_) {
            return;
        }

        if (!interactivePaintTimerActive_) {
            const UINT intervalMs = std::clamp<UINT>(
                static_cast<UINT>(std::floor(animationFrameIntervalMs())),
                USER_TIMER_MINIMUM,
                16u);
            SetTimer(hwnd_, kOneUiInteractivePaintTimer, intervalMs, nullptr);
            interactivePaintTimerActive_ = true;
        }
    }

    void flushPendingPaint() {
        if (!hwnd_ || coalescedEditPaintPending_ || applyingWindowState_) {
            return;
        }
        submitInvalidations();
        RECT updateRect{};
        if (GetUpdateRect(hwnd_, &updateRect, FALSE)) {
            UpdateWindow(hwnd_);
        }
    }

    void dispatchMouseDown(
        LPARAM lParam,
        MouseButton button = MouseButton::Left,
        int clickCount = 1) {
        dismissTooltipAt(logicalPointFromLParam(lParam));
        dispatchMouse(lParam, button, clickCount, "pointer_down", [](Widget& widget, const MouseEvent& event) {
            return widget.onMouseDown(event);
        });
    }

    void dispatchMouseUp(LPARAM lParam, MouseButton button = MouseButton::Left) {
        dispatchMouse(lParam, button, 1, "pointer_up", [](Widget& widget, const MouseEvent& event) {
            return widget.onMouseUp(event);
        });
    }

    void dispatchLeftPress(LPARAM lParam, int clickCount = 1) {
        const auto alive = callbackWindowAlive_;
        SetFocus(hwnd_);
        if (!alive->load(std::memory_order_acquire)) return;
        SetCapture(hwnd_);
        if (!alive->load(std::memory_order_acquire)) return;
        leftMouseCaptured_ = GetCapture() == hwnd_;
        dispatchMouseDown(lParam, MouseButton::Left, clickCount);
    }

    void dispatchLeftRelease(LPARAM lParam) {
        const auto alive = callbackWindowAlive_;
        // ReleaseCapture sends WM_CAPTURECHANGED synchronously. A normal release
        // must still reach the pressed widget even though capture has ended.
        leftMouseCaptured_ = false;
        if (GetCapture() == hwnd_) ReleaseCapture();
        if (!alive->load(std::memory_order_acquire)) return;
        internal::PointerReleaseCallbacks::Actions actions;
        {
            internal::PointerReleaseCallbacks scope(*this, actions);
            dispatchMouseUp(lParam, MouseButton::Left);
        }
        for (auto& action : actions) {
            if (!alive->load(std::memory_order_acquire)) break;
            action();
        }
        if (alive->load(std::memory_order_acquire) && lastCursorKind_ == CursorKind::Grab) {
            updateCursor(logicalPointFromLParam(lParam));
        }
    }

    void dispatchMouseWheel(WPARAM wParam, LPARAM lParam) {
        POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(hwnd_, &point);
        const Point logicalPoint = logicalPointFromClientPixels(point.x, point.y);
        dismissTooltipAt(logicalPoint);
        if (!prepareInputLayout()) {
            return;
        }

        const bool traceScroll = internal::scrollTraceEnabled();
        const double inputStartMs = traceScroll ? internal::scrollTraceNowMs() : 0.0;
        const double inputIntervalMs = traceScroll && scrollTraceLastWheelMessageMs_ > 0.0
            ? inputStartMs - scrollTraceLastWheelMessageMs_
            : 0.0;
        if (traceScroll) {
            scrollTraceLastWheelMessageMs_ = inputStartMs;
        }

        const short rawDelta = GET_WHEEL_DELTA_WPARAM(wParam);
        const float delta = static_cast<float>(rawDelta) / static_cast<float>(WHEEL_DELTA);
        if (traceScroll) {
            internal::writeScrollTrace(internal::ScrollTraceEvent{
                "win32", "wheel_received", reinterpret_cast<std::uintptr_t>(hwnd_),
                delta, 0.0, 0.0, 0.0, inputIntervalMs, 0.0, 0.0,
                static_cast<double>(rawDelta), static_cast<double>(WHEEL_DELTA)});
        }
        MouseWheelEvent event{
            logicalPoint,
            delta,
            (GET_KEYSTATE_WPARAM(wParam) & MK_SHIFT) != 0,
            (GET_KEYSTATE_WPARAM(wParam) & MK_CONTROL) != 0,
            (GetKeyState(VK_MENU) & 0x8000) != 0,
            currentTimeMs(),
        };
        const bool handled = content_->onMouseWheel(event);
        if (traceScroll) {
            internal::writeScrollTrace(internal::ScrollTraceEvent{
                "win32", "wheel_dispatched", reinterpret_cast<std::uintptr_t>(hwnd_),
                delta, 0.0, 0.0, 0.0, inputIntervalMs, 0.0,
                internal::scrollTraceNowMs() - inputStartMs,
                handled ? 1.0 : 0.0, 0.0});
        }
        // Scroll animations are sampled on the display-synchronized frame.
        // A synchronous paint here would present an unchanged frame, block input
        // dispatch, and shift the first useful sample away from vsync.
    }

    void dispatchFocusChanged(bool focused) {
        const auto alive = callbackWindowAlive_;
        if (!focused) cancelImeComposition();
        if (!alive->load(std::memory_order_acquire)) return;
        const auto content = content_;
        if (content && content->onFocusChanged(focused) && alive->load(std::memory_order_acquire)) {
            requestRedraw();
        }
    }

    void dispatchActivationChanged(bool active) {
        if (windowActive_ == active) {
            return;
        }
        windowActive_ = active;
        const auto alive = callbackWindowAlive_;
        const auto handler = activationChangedHandler_;
        if (handler && alive->load(std::memory_order_acquire)) {
            handler(active);
        }
    }
