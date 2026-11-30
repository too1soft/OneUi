#include "oneui/ui_template_support.h"
#include "oneui/layout/overlay_host.h"
#include "oneui/controls/popup.h"
#include "oneui_c_api_view_internal.h"
#include "../internal/scroll_trace.h"
#include "../internal/view_mount_style_cache.h"
namespace oneui::capi::views {
std::string text(OneUiUtf8String s) {
    OneUiValue value{};
    value.tag = 4;
    value.as.utf8 = {s.data, s.length};
    return Value::copy(value).text;
}
bool contains(const std::shared_ptr<Widget> &root, const Widget *target) {
    if (!root)
        return false;
    if (root.get() == target)
        return true;
    if (auto host = std::dynamic_pointer_cast<OverlayHost>(root)) {
        if (contains(host->content(), target)) return true;
        for (auto &entry : host->overlays())
            if (contains(entry.child, target)) return true;
    }
    if (auto popup = std::dynamic_pointer_cast<Popup>(root))
        if (contains(popup->anchor(), target) || contains(popup->content(), target))
            return true;
    if (auto view = std::dynamic_pointer_cast<View>(root))
        for (auto &child : view->children())
            if (contains(child, target))
                return true;
    return false;
}
void Mount::check() const {
    oneui::views::check(thread == std::this_thread::get_id(), ONEUI_VIEW_WRONG_THREAD,
                        "Mount requires UI thread");
    oneui::views::check(!closed && window && window->window, ONEUI_VIEW_CLOSED, "Mount closed");
    if (child) {
        auto parent = parentView.lock();
        oneui::views::check(parent && !parent->closing && parent->root &&
            contains(parent->root->element.widget, destination.get()),
            ONEUI_VIEW_CLOSED, "Parent view or child destination removed");
        if (ownsDestination) {
            auto surface = childSurface.lock();
            oneui::views::check(surface &&
                std::find(surface->children().begin(), surface->children().end(), destination) !=
                    surface->children().end(),
                ONEUI_VIEW_CLOSED, "Destination Panel removed from its Surface");
        }
    }
}
void Mount::closeChildren() {
    auto values = std::move(children);
    for (auto& weak : values) if (auto value = weak.lock()) value->close();
}
void Mount::close(bool windowClosed) {
    if (closed)
        return;
    closed = true;
    closeChildren();
    if (windowClosed && windowRoot) {
        windowRoot->setInvalidator({});
        windowRoot->setRectInvalidator({});
        windowRoot->setAnimationScheduler({});
    }
    if (windowClosed)
        window = nullptr; // Observer may run during Window's base destructor.
    if (auto view = active.lock())
        view->close();
    if (auto surface = childSurface.lock()) {
        auto children = surface->children();
        children.erase(std::remove(children.begin(), children.end(), destination), children.end());
        // Commit isolates focus/invalidation callbacks during parent teardown.
        surface->prepareChildren(std::move(children))->commit();
    }
    childSurface.reset();
    releaseChildDestination(destination, this);
    window = nullptr;
    destination.reset();
    windowRoot.reset();
    closedSubscription.reset();
}
void Mount::publish(const std::shared_ptr<Runtime> &view) {
    check();
    view->styles->inheritTransient(window->styleSheet ? window->styleSheet->transientStyleSheet() : nullptr);
    active = view;
    if (!destination)
        windowRoot = view->root->element.widget;
    auto weak = weak_from_this();
    view->republish=[weak,runtime=std::weak_ptr<Runtime>(view)] {
        auto mount=weak.lock();auto value=runtime.lock();
        oneui::views::check(bool(mount) && bool(value),ONEUI_VIEW_CLOSED,"Reload mount closed");
        mount->check();
        // A reload is a new composition boundary; clients can reattach children
        // after successful reload. Ordinary property flushes do not call this.
        mount->closeChildren();
        auto root=value->root->element.widget;
        if(mount->destination) {
            if(mount->destination->children().empty() || mount->destination->children().front()!=root)
                mount->destination->reconcileChildren({root});
        } else if(mount->windowRoot!=root) {
            mount->window->window->setContent(root);mount->window->rootContent=root;mount->windowRoot=root;
        }
    };
    view->detach = [weak] {
        if (auto mount = weak.lock()) {
            mount->closeChildren();
            if (mount->destination) {
                if (mount->ownsDestination)
                    mount->destination->prepareChildren({})->commit();
                else
                    mount->destination->reconcileChildren({});
            } else if (mount->window && mount->window->window) {
                mount->window->window->setContent(nullptr);
                mount->window->rootContent.reset();
            }
            mount->active.reset();
        }
    };
    view->schedule = [weak, runtime = std::weak_ptr<Runtime>(view)] {
        auto mount = weak.lock();
        if (!mount || mount->closed || !mount->window)
            return;
        if (!mount->window->window->post([weak, runtime] {
                auto mount = weak.lock();
                auto view = runtime.lock();
                if (!mount || mount->closed || !view || view->closing)
                    return;
                // A synchronous flush can finish while this message is queued.
                if (!view->scheduled && view->lastFlushCompleted)
                    return;
                if (callbackRuntime) {
                    view->scheduled = false;
                    callbackRuntime->deferredSchedules.push_back(view);
                    return;
                }
                const auto sequence = view->error.sequence;
                try {
                    view->flush();
                } catch (const Failure &e) {
                    if (view->error.sequence == sequence)
                        view->fail(e.result, e.what());
                } catch (const std::bad_alloc &) {
                    view->fail(ONEUI_VIEW_OUT_OF_MEMORY, "Asynchronous view allocation failed");
                } catch (...) {
                    view->fail(ONEUI_VIEW_FOREIGN_FAILURE, "Asynchronous view flush failed");
                }
            }))
            if (auto view = runtime.lock())
                view->close();
    };
    if (destination)
        destination->reconcileChildren({view->root->element.widget});
    else {
        window->window->setContent(view->root->element.widget);
        window->rootContent = view->root->element.widget;
    }
    view->scheduled = false;
    view->enqueue();
}
} // namespace oneui::capi::views
using namespace oneui::capi::views;
OneUiViewResult oneui_view_mount_create(OneUiWindow *window, OneUiWidget *destination,
                                        OneUiViewMount **out) {
    if (out)
        *out = nullptr;
    return call(__func__, [&] {
        check(out && window && window->window, ONEUI_VIEW_INVALID_ARGUMENT, "Window/out required");
        bool closed;
        try {
            closed = window->window->closed();
        } catch (const std::logic_error &) {
            throw Failure(ONEUI_VIEW_WRONG_THREAD, "Window UI thread required");
        }
        check(!closed, ONEUI_VIEW_CLOSED, "Window closed");
        auto mount = std::make_shared<Mount>();
        mount->window = window;
        mount->windowRoot = window->rootContent;
        // The runtime supplies the default stylesheet if the caller has not
        // set one by the time the view is instantiated.
        if (destination) {
            mount->destination = std::dynamic_pointer_cast<oneui::Panel>(destination->widget);
            check(mount->destination && mount->destination->children().empty() &&
                      contains(window->rootContent, destination->widget.get()),
                  ONEUI_VIEW_INVALID_ARGUMENT, "Destination must be an empty panel in this window");
        } else
            check(!window->rootContent, ONEUI_VIEW_BUSY, "Window content slot occupied");
        auto weak = std::weak_ptr<Mount>(mount);
        mount->closedSubscription = window->window->observeClosed([weak] {
            if (auto mount = weak.lock())
                mount->close(true);
        });
        auto handle = std::make_unique<OneUiViewMount>();
        handle->value = std::move(mount);
        registerMount(window, handle->value);
        *out = handle.release();
    });
}
void oneui_view_mount_destroy(OneUiViewMount *handle) {
    if (!handle)
        return;
    call(__func__, [&] {
        check(handle->value->thread == std::this_thread::get_id(), ONEUI_VIEW_WRONG_THREAD,
              "Mount destroy requires UI thread");
        auto mount = handle->value;
        delete handle;
        mount->close();
    });
}
namespace {
std::string cachedLowerCss(const std::string& raw) {
    struct Entry {
        std::string raw;
        std::string lowered;
    };
    thread_local std::vector<Entry> cache;
    for (const auto& entry : cache) {
        if (entry.raw == raw) return entry.lowered;
    }
    auto lowered = oneui::ui::syntax::css(raw);
    if (raw.size() <= 256 * 1024) {
        if (cache.size() >= 16) cache.erase(cache.begin());
        cache.push_back(Entry{raw, lowered});
    }
    return lowered;
}

bool isSafeColorTokenValue(std::string_view value) {
    if (value == "transparent") return true;
    if (value.size() >= 4 && value[0] == '#') {
        const auto digits = value.size() - 1;
        if (digits != 3 && digits != 4 && digits != 6 && digits != 8) return false;
        for (std::size_t i = 1; i < value.size(); ++i) {
            const unsigned char c = static_cast<unsigned char>(value[i]);
            const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            if (!hex) return false;
        }
        return true;
    }
    if ((value.rfind("rgb(", 0) == 0 || value.rfind("rgba(", 0) == 0) && value.back() == ')') {
        const std::size_t open = value.find('(');
        const auto inner = value.substr(open + 1, value.size() - open - 2);
        if (inner.empty()) return false;
        for (const char ch : inner) {
            const unsigned char c = static_cast<unsigned char>(ch);
            const bool ok = (c >= '0' && c <= '9') || c == '.' || c == ',' || c == ' ' || c == '%';
            if (!ok) return false;
        }
        return true;
    }
    return false;
}

std::string_view trimAscii(std::string_view s) {
    std::size_t begin = 0, end = s.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(s[begin]))) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(begin, end - begin);
}

// Extracts top-level `:root { --name: value; ... }` blocks into `tokens` and
// replaces their contents with `:root{}` in `skeleton`. Returns false on any
// unusual syntax so the caller safely falls back to the full CSS parser.
bool extractRootTokensAndSkeleton(const std::string& raw,
                                  std::string& skeleton,
                                  std::map<std::string, std::string>& tokens) {
    skeleton.clear();
    skeleton.reserve(raw.size());
    tokens.clear();
    const std::size_t n = raw.size();
    std::size_t i = 0;
    unsigned depth = 0;
    char quote = 0;
    while (i < n) {
        const char c = raw[i];
        if (quote) {
            skeleton.push_back(c);
            if (c == '\\' && i + 1 < n) {
                skeleton.push_back(raw[++i]);
            } else if (c == quote) {
                quote = 0;
            }
            ++i;
            continue;
        }
        if (c == '/' && i + 1 < n && raw[i + 1] == '*') {
            const auto end = raw.find("*/", i + 2);
            if (end == std::string::npos) return false;
            skeleton.append(raw, i, (end + 2) - i);
            i = end + 2;
            continue;
        }
        if (c == '\'' || c == '"') {
            quote = c;
            skeleton.push_back(c);
            ++i;
            continue;
        }
        if (depth == 0 && c == ':' && i + 5 <= n && raw.compare(i, 5, ":root") == 0) {
            std::size_t j = i + 5;
            while (j < n && std::isspace(static_cast<unsigned char>(raw[j]))) ++j;
            if (j < n && raw[j] == '{') {
                const std::size_t bodyStart = j + 1;
                std::size_t k = bodyStart;
                char innerQuote = 0;
                while (k < n) {
                    const char ch = raw[k];
                    if (innerQuote) {
                        if (ch == '\\' && k + 1 < n) { k += 2; continue; }
                        if (ch == innerQuote) innerQuote = 0;
                        ++k;
                        continue;
                    }
                    if (ch == '/' && k + 1 < n && raw[k + 1] == '*') return false;
                    if (ch == '\'' || ch == '"') { innerQuote = ch; ++k; continue; }
                    if (ch == '{') return false;
                    if (ch == '}') break;
                    ++k;
                }
                if (k >= n || raw[k] != '}') return false;
                std::string_view body(raw.data() + bodyStart, k - bodyStart);
                std::size_t pos = 0;
                while (pos < body.size()) {
                    const auto semi = body.find(';', pos);
                    const auto decl = trimAscii(body.substr(pos, semi == std::string_view::npos ? body.size() - pos : semi - pos));
                    pos = semi == std::string_view::npos ? body.size() : semi + 1;
                    if (decl.empty()) continue;
                    const auto colon = decl.find(':');
                    if (colon == std::string_view::npos) return false;
                    const auto prop = trimAscii(decl.substr(0, colon));
                    const auto val = trimAscii(decl.substr(colon + 1));
                    if (prop.size() <= 2 || prop[0] != '-' || prop[1] != '-' || val.empty()) return false;
                    if (val.find("var(") != std::string_view::npos || val.find("gradient") != std::string_view::npos) return false;
                    std::string lowerProp(prop);
                    for (char& ch : lowerProp) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                    tokens[std::move(lowerProp)] = std::string(val);
                }
                skeleton.append(":root{}");
                i = k + 1;
                continue;
            }
        }
        if (c == '{') ++depth;
        else if (c == '}' && depth > 0) --depth;
        skeleton.push_back(c);
        ++i;
    }
    return depth == 0 && !tokens.empty();
}

bool scopedCssContainsRoot(const oneui::views::Runtime& view) {
    for (const auto& r : view.image.records[oneview::CSS]) {
        if (view.image.strings[r[2]].find(":root") != std::string::npos) return true;
    }
    return false;
}
} // namespace

OneUiViewResult oneui_view_mount_set_styles(OneUiViewMount *handle, OneUiUtf8String css,
                                            uint32_t density) {
    return call(__func__, [&] {
        check(handle, ONEUI_VIEW_INVALID_ARGUMENT, "Mount required");
        auto mount = handle->value;
        mount->check();
        check(callbackPhase == Phase::Idle, ONEUI_VIEW_REENTRANT,
              "Style replacement during callback");
        check(density <= 1, ONEUI_VIEW_INVALID_ARGUMENT, "Density out of range");
        bool trace = false;
        try { trace = oneui::internal::scrollTraceEnabled(); }
        catch (...) { }
        auto mark = [&] { return trace ? oneui::internal::scrollTraceNowMs() : 0.0; };
        const double start = mark();
        auto raw = text(css);
        auto nativeDensity =
            density ? oneui::ui::Density::Compact : oneui::ui::Density::Comfortable;
        auto view = mount->active.lock();
        if (view && mount->density == nativeDensity && raw == mount->rawExternalCss && !raw.empty()) {
            return;
        }
        if (view && mount->density == nativeDensity && mount->hasStaticSkeleton && !scopedCssContainsRoot(*view)) {
            std::string skeleton;
            std::map<std::string, std::string> tokens;
            if (extractRootTokensAndSkeleton(raw, skeleton, tokens) &&
                skeleton == mount->staticRuleSkeleton &&
                tokens.size() == mount->rootTokens.size()) {
                bool compatible = true;
                std::vector<std::pair<std::string, std::string>> changed;
                for (const auto& [name, value] : tokens) {
                    const auto prev = mount->rootTokens.find(name);
                    if (prev == mount->rootTokens.end()) { compatible = false; break; }
                    if (prev->second != value) {
                        if (!isSafeColorTokenValue(value) || !isSafeColorTokenValue(prev->second)) {
                            compatible = false;
                            break;
                        }
                        changed.emplace_back(name, value);
                    }
                }
                if (compatible) {
                    const double validated = mark();
                    if (!changed.empty()) {
                        view->styles->replaceCustomProperties(changed);
                        view->styles->inheritTransient(mount->window->styleSheet ? mount->window->styleSheet->transientStyleSheet() : nullptr);
                        view->refreshRepeatLayouts(view->root);
                    }
                    mount->rawExternalCss = std::move(raw);
                    mount->rootTokens = std::move(tokens);
                    if (trace) try {
                        const double finished = mark();
                        const auto event = [&](const char* phase, double elapsed) {
                            oneui::internal::ScrollTraceEvent sample;
                            sample.component = "view_mount_styles";
                            sample.phase = phase;
                            sample.object = reinterpret_cast<std::uintptr_t>(handle);
                            sample.durationMs = elapsed;
                            sample.detailA = static_cast<double>(mount->rawExternalCss.size());
                            sample.detailB = 2.0; // token-only fast path
                            oneui::internal::writeScrollTrace(sample);
                        };
                        event("lower", validated - start);
                        event("validate", 0.0);
                        event("replace", finished - validated);
                    } catch (...) { }
                    return;
                }
            }
        }
        auto external = cachedLowerCss(raw);
        const double lowered = mark();
        if (view && mount->externalCss == external && mount->density == nativeDensity) {
            return;
        }
        auto combined = external;
        if (view)
            for (const auto &r : view->image.records[oneview::CSS])
                combined += '\n' + view->image.strings[r[2]];
        const double validateStart = mark();
        double validated = validateStart;
        if (!view) {
            oneui::ui::StyleRegistry validation;
            validation.replace(combined, nativeDensity);
            oneui::internal::retainViewMountStyles(combined);
            validated = mark();
        } else {
            if (!external.empty() && combined != external) {
                oneui::internal::ensureViewMountBaseStyles(external);
            }
            validated = mark();
            view->styles->replace(combined, nativeDensity);
            view->styles->inheritTransient(mount->window->styleSheet ? mount->window->styleSheet->transientStyleSheet() : nullptr);
            view->refreshRepeatLayouts(view->root);
        }
        mount->rawExternalCss = std::move(raw);
        mount->hasStaticSkeleton = extractRootTokensAndSkeleton(
            mount->rawExternalCss, mount->staticRuleSkeleton, mount->rootTokens);
        mount->externalCss = std::move(external);
        mount->density = nativeDensity;
        if(view) {view->externalCss=mount->externalCss;view->density=nativeDensity;}
        if (trace) try {
            const auto event = [&](const char* phase, double elapsed) {
                oneui::internal::ScrollTraceEvent sample;
                sample.component = "view_mount_styles";
                sample.phase = phase;
                sample.object = reinterpret_cast<std::uintptr_t>(handle);
                sample.durationMs = elapsed;
                sample.detailA = static_cast<double>(combined.size());
                sample.detailB = view ? 1.0 : 0.0;
                oneui::internal::writeScrollTrace(sample);
            };
            const double finished = mark();
            event("lower", lowered - start);
            event("validate", validated - validateStart);
            event("replace", finished - validated);
        } catch (...) { }
    });
}
