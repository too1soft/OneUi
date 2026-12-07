#pragma once

#import <Cocoa/Cocoa.h>

namespace oneui::macos {

// Keep the OneUI input/Metal view intact and let AppKit provide a sibling backing.
class WindowBackdrop {
public:
    bool active() const { return effect_ != nil; }
    int mode() const { return effect_ != nil ? mode_ : 0; }

    void setAppearance(NSWindow* window, int dark) {
        darkAppearance_ = dark;
        NSAppearance* resolved = resolveAppearance(dark);
        window.appearance = resolved;
        if (effect_) {
            effect_.appearance = resolved;
            effect_.material = materialFor(mode_, effectiveDark(window));
        }
    }

    void configure(NSWindow* window, NSView* content, int mode) {
        if (mode <= 0) {
            if (!effect_) return;
            [effect_ removeFromSuperview];
            effect_ = nil;
            mode_ = 0;
            window.opaque = originalOpaque_;
            window.backgroundColor = originalBackground_;
            originalBackground_ = nil;
            if (container_ && container_.layer) {
                container_.layer.opaque = YES;
            }
            if (content.layer) {
                content.layer.opaque = YES;
                content.layer.backgroundColor = nil;
            }
            return;
        }

        const int normalized = mode == 2 ? 2 : 1;
        if (effect_) {
            mode_ = normalized;
            effect_.appearance = resolveAppearance(darkAppearance_);
            effect_.material = materialFor(mode_, effectiveDark(window));
            return;
        }

        if (!container_) installContainer(window, content);
        originalOpaque_ = window.opaque;
        originalBackground_ = window.backgroundColor;
        window.opaque = NO;
        window.backgroundColor = NSColor.clearColor;
        container_.wantsLayer = YES;
        if (container_.layer) {
            container_.layer.opaque = NO;
            container_.layer.backgroundColor = CGColorGetConstantColor(kCGColorClear);
        }
        content.wantsLayer = YES;
        if (content.layer) {
            content.layer.opaque = NO;
            content.layer.backgroundColor = CGColorGetConstantColor(kCGColorClear);
        }

        mode_ = normalized;
        effect_ = [[NSVisualEffectView alloc] initWithFrame:container_.bounds];
        effect_.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        effect_.blendingMode = NSVisualEffectBlendingModeBehindWindow;
        effect_.appearance = resolveAppearance(darkAppearance_);
        effect_.material = materialFor(mode_, effectiveDark(window));
        effect_.state = NSVisualEffectStateActive;
        [effect_ setAccessibilityElement:NO];
        [container_ addSubview:effect_ positioned:NSWindowBelow relativeTo:content];
    }

    void reset() {
        effect_ = nil;
        container_ = nil;
        originalBackground_ = nil;
        mode_ = 0;
    }

private:
    static NSAppearance* resolveAppearance(int dark) {
        if (dark == 1) return [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        if (dark == 0) return [NSAppearance appearanceNamed:NSAppearanceNameAqua];
        return nil;
    }

    bool effectiveDark(NSWindow* window) const {
        if (darkAppearance_ == 1) return true;
        if (darkAppearance_ == 0) return false;
        NSAppearance* effective = window.effectiveAppearance ?: NSApp.effectiveAppearance;
        NSAppearanceName match = [effective bestMatchFromAppearancesWithNames:@[
            NSAppearanceNameDarkAqua, NSAppearanceNameAqua]];
        return [match isEqualToString:NSAppearanceNameDarkAqua];
    }

    // Dark themes avoid UnderWindowBackground's milky pale-gray vibrancy wash:
    // FullScreenUI gives deep dark frosted glass; HUDWindow gives lighter crisp glass.
    static NSVisualEffectMaterial materialFor(int mode, bool dark) {
        if (dark) {
            return mode == 2 ? NSVisualEffectMaterialHUDWindow
                             : NSVisualEffectMaterialFullScreenUI;
        }
        return mode == 2 ? NSVisualEffectMaterialUnderWindowBackground
                         : NSVisualEffectMaterialPopover;
    }

    void installContainer(NSWindow* window, NSView* content) {
        NSResponder* responder = window.firstResponder;
        container_ = [[NSView alloc] initWithFrame:content.frame];
        container_.wantsLayer = YES;
        window.contentView = container_;
        content.frame = container_.bounds;
        content.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        [container_ addSubview:content];
        if (responder == content) [window makeFirstResponder:content];
    }

    NSView* container_ = nil;
    NSVisualEffectView* effect_ = nil;
    NSColor* originalBackground_ = nil;
    BOOL originalOpaque_ = YES;
    int mode_ = 0;
    int darkAppearance_ = -1;
};

} // namespace oneui::macos
