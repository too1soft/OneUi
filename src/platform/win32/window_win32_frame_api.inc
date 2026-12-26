    void requestRedraw() override {
        if (internal::activeFrameProfile) ++tracePaintInvalidations_;
        if (hwnd_) {
            queueInvalidation(nullptr);
        }
    }

    // Widget invalidations arrive by the hundred when a pane remounts, and
    // each InvalidateRect is a win32k call that can wait on the session-wide
    // USER lock (20-50 ms observed while a new console host started). They
    // are merged here and submitted once per message turn; anything that
    // paints or reads the update region submits the pending rect first.
    void mergeInvalidation(const RECT* rect) {
        if (startupRaster_.pending()) rect = nullptr;
        if (rect) {
            if (!invalidateAll_) {
                if (invalidationPending_) {
                    UnionRect(&pendingInvalidation_, &pendingInvalidation_, rect);
                } else {
                    pendingInvalidation_ = *rect;
                }
            }
        } else {
            invalidateAll_ = true;
        }
        invalidationPending_ = true;
    }

    void prioritizeHandoffFeedback() {
        if (feedbackOnlyHandoff_ && !clientContentPainting_ && win32::HandoffInputScope::active(hwnd_)) {
            handoffRefresh_.requestFeedback();
        }
    }

    void queueInvalidation(const RECT* rect, bool requestsFeedback = true) {
        if (rect && win32::VirtualRowDamage::hold(this, hwnd_)) return;
        if (requestsFeedback) prioritizeHandoffFeedback();
        const bool wasPending = invalidationPending_;
        mergeInvalidation(rect);
        if (!wasPending) {
            traceLiveResizeDamage("resize_widget_damage", !rect);
            if (!PostMessageW(hwnd_, kOneUiFlushInvalidations, 0, 0)) {
                submitInvalidations();
            }
        }
    }

    bool workerRecordingBlocked() {
        return glWorker_.ready() && win32::experimentalGlWorkerPacesRecording() && glWorker_.deferRecording();
    }

    void invalidateWorkerExtent(bool duringInteractiveSizeChange = false) {
        if (startupRaster_.cancel()) queueInvalidation(nullptr, false);
        if (!glWorker_.ready()) return;
        glWorker_.invalidateExtent(duringInteractiveSizeChange);
        if (invalidationPending_ && win32::experimentalGlWorkerPacesRecording()) {
            mergeInvalidation(nullptr);
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void submitInvalidations() {
        if (!invalidationPending_ || startupRaster_.pending() || (hwnd_ && IsIconic(hwnd_)) ||
            workerRecordingBlocked()) {
            return;
        }
        invalidationPending_ = false;
        const bool all = invalidateAll_;
        traceLiveResizeDamage("resize_submit_damage", all);
        invalidateAll_ = false;
        if (hwnd_) {
            InvalidateRect(hwnd_, all ? nullptr : &pendingInvalidation_, FALSE);
        }
    }

    void prepareLayoutSnapshot() override {
        const auto inputLayout = inputLayout_;
        internal::InputLayoutSnapshot::PaintScope inputPaint(*inputLayout);
        if (!hwnd_ || !content_ || !content_->visible()) {
            return;
        }
        renderClientSurface(SK_ColorTRANSPARENT, false);
    }

    bool captureClientRgba(
        std::vector<std::uint8_t>& rgba,
        std::uint32_t& width,
        std::uint32_t& height) override {
        const auto inputLayout = inputLayout_;
        internal::InputLayoutSnapshot::PaintScope inputPaint(*inputLayout);
        if (!hwnd_ || !content_ || !content_->visible()) {
            return false;
        }
        auto surface = renderClientSurface(SK_ColorBLACK, false);
        if (!surface) {
            return false;
        }
        const int w = surface->width();
        const int h = surface->height();
        if (w <= 0 || h <= 0) {
            return false;
        }
        SkPixmap pixels;
        if (!surface->peekPixels(&pixels) || !pixels.addr()) {
            return false;
        }
        width = static_cast<std::uint32_t>(w);
        height = static_cast<std::uint32_t>(h);
        rgba.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u);
        const auto* base = static_cast<const std::uint8_t*>(pixels.addr());
        const std::size_t rowBytes = pixels.rowBytes();
        for (int y = 0; y < h; ++y) {
            const auto* src = base + static_cast<std::size_t>(y) * rowBytes;
            auto* dst = rgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(w) * 4u;
            for (int x = 0; x < w; ++x) {
                dst[x * 4 + 0] = src[x * 4 + 2];
                dst[x * 4 + 1] = src[x * 4 + 1];
                dst[x * 4 + 2] = src[x * 4 + 0];
                dst[x * 4 + 3] = 255;
            }
        }
        return true;
    }

#ifdef ONEUI_ENABLE_TEST_FRAME_CAPTURE
    bool captureFramePng(const std::wstring& path) override {
        const auto inputLayout = inputLayout_;
        internal::InputLayoutSnapshot::PaintScope inputPaint(*inputLayout);
        // Opt-in deterministic QA: clear real window tooltip state before painting.
        // Normal windows and explicit tooltip captures preserve their behavior.
        if(const auto* clear=std::getenv("ONEUI_TEST_CAPTURE_CLEAR_TOOLTIP");clear && std::string(clear)=="1")clearTooltip();
        if (!hwnd_ || !content_ || !content_->visible() || path.empty()) {
            return false;
        }
        auto surface = renderClientSurface(SK_ColorTRANSPARENT, true);
        if (!surface) return false;
        const int width = surface->width();
        const int height = surface->height();
        SkPixmap pixels;
        if (!surface->peekPixels(&pixels)) return false;

        const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        IWICImagingFactory* factory = nullptr;
        IWICBitmapEncoder* encoder = nullptr;
        IWICStream* stream = nullptr;
        IWICBitmapFrameEncode* frame = nullptr;
        IPropertyBag2* properties = nullptr;
        HRESULT result = CoCreateInstance(
            CLSID_WICImagingFactory,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&factory));
        if (SUCCEEDED(result)) result = factory->CreateStream(&stream);
        if (SUCCEEDED(result)) result = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
        if (SUCCEEDED(result)) result = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
        if (SUCCEEDED(result)) result = encoder->Initialize(stream, WICBitmapEncoderNoCache);
        if (SUCCEEDED(result)) result = encoder->CreateNewFrame(&frame, &properties);
        if (SUCCEEDED(result)) result = frame->Initialize(properties);
        if (SUCCEEDED(result)) result = frame->SetSize(static_cast<UINT>(width), static_cast<UINT>(height));
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppPBGRA;
        if (SUCCEEDED(result)) result = frame->SetPixelFormat(&format);
        const auto stride = static_cast<UINT>(pixels.rowBytes());
        const auto byteCount = static_cast<UINT>(pixels.rowBytes() * static_cast<std::size_t>(height));
        if (SUCCEEDED(result)) {
            result = frame->WritePixels(
                static_cast<UINT>(height),
                stride,
                byteCount,
                static_cast<BYTE*>(pixels.writable_addr()));
        }
        if (SUCCEEDED(result)) result = frame->Commit();
        if (SUCCEEDED(result)) result = encoder->Commit();
        if (properties) properties->Release();
        if (frame) frame->Release();
        if (encoder) encoder->Release();
        if (stream) stream->Release();
        if (factory) factory->Release();
        if (SUCCEEDED(initialized)) CoUninitialize();
        return SUCCEEDED(result);
    }
#endif

    bool post(std::function<void()> callback) override {
        if (!callback || !acceptingPostedCallbacks_.load(std::memory_order_acquire)) {
            return false;
        }

        if (GetCurrentThreadId() == menuUiThread_ && !hwnd_) {
            ensureCreated();
        }
        bool posted = true;
        {
            std::lock_guard<std::mutex> lock(postedCallbacksMutex_);
            if (!hwnd_ || !acceptingPostedCallbacks_.load(std::memory_order_relaxed)) {
                return false;
            }
            postedCallbacks_.push(std::move(callback));
            if (!postedCallbackMessagePending_) {
                postedCallbackMessagePending_ = true;
                posted = PostMessageW(hwnd_, kOneUiRunPostedCallbacks, 0, 0) != FALSE;
            }
        }
        if (!posted) {
            acceptingPostedCallbacks_.store(false, std::memory_order_release);
            discardPostedCallbacks();
            return false;
        }
        internal::EditPresentationScope::notePostedWork(this);
        return true;
    }

    void requestAnimationFrame(std::function<void(double)> callback) override {
        if (!callback) {
            return;
        }

        ensureCreated();
        {
            std::lock_guard<std::mutex> lock(animationCallbacksMutex_);
            animationCallbacks_.push(std::move(callback));
        }
        if (animationFramePending_) {
            // A sleeping content wake must not delay this frame.
            expediteDeferredAnimationFrame();
            return;
        }

        animationFramePending_ = true;
        if (armAnimationFrameTimer()) {
            return;
        }
        if (SetTimer(hwnd_, kOneUiAnimationTimer, kOneUiAnimationFrameIntervalMs, nullptr)) {
            animationTimerActive_ = true;
        } else {
            animationFramePending_ = false;
        }
    }

    NativeWindowHandle nativeHandle() const override {
        return hwnd_;
    }

    Size clientSize() const override {
        if (!hwnd_) {
            return Size{static_cast<float>(options_.width), static_cast<float>(options_.height)};
        }

        RECT rect{};
        if (!GetClientRect(hwnd_, &rect)) {
            return {};
        }
        const float scale = normalizedDpiScale();
        return Size{
            static_cast<float>(rect.right - rect.left) / scale,
            static_cast<float>(rect.bottom - rect.top) / scale};
    }

    Size clientPixelSize() const override {
        if (!hwnd_) {
            return Size{
                static_cast<float>(logicalToPhysicalCeil(static_cast<float>(options_.width))),
                static_cast<float>(logicalToPhysicalCeil(static_cast<float>(options_.height)))};
        }

        RECT rect{};
        if (!GetClientRect(hwnd_, &rect)) {
            return {};
        }
        return Size{static_cast<float>(rect.right - rect.left), static_cast<float>(rect.bottom - rect.top)};
    }

    float dpiScale() const override {
        return normalizedDpiScale();
    }
