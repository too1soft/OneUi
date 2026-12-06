#pragma once

#import <Cocoa/Cocoa.h>

namespace oneui::macos {

// Keep the OneUI input/Metal view intact and let AppKit provide a sibling backing.
class WindowBackdrop {
public:
    bool active() const { return effect_ != nil; }

    void configure(NSWindow* window, NSView* content, bool enabled) {
        if (!enabled) {
            [effect_ removeFromSuperview];
            effect_ = nil;
            window.opaque = originalOpaque_;
            window.backgroundColor = originalBackground_;
            originalBackground_ = nil;
            content.wantsLayer = originalWantsLayer_;
            return;
        }

        if (!container_) installContainer(window, content);
        originalOpaque_ = window.opaque;
        originalBackground_ = window.backgroundColor;
        originalWantsLayer_ = content.wantsLayer;
        window.opaque = NO;
        window.backgroundColor = NSColor.clearColor;
        content.wantsLayer = YES;

        effect_ = [[NSVisualEffectView alloc] initWithFrame:container_.bounds];
        effect_.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        effect_.blendingMode = NSVisualEffectBlendingModeBehindWindow;
        effect_.material = NSVisualEffectMaterialUnderWindowBackground;
        effect_.state = NSVisualEffectStateActive;
        [effect_ setAccessibilityElement:NO];
        [container_ addSubview:effect_ positioned:NSWindowBelow relativeTo:content];
    }

    void reset() {
        effect_ = nil;
        container_ = nil;
        originalBackground_ = nil;
    }

private:
    void installContainer(NSWindow* window, NSView* content) {
        NSResponder* responder = window.firstResponder;
        container_ = [[NSView alloc] initWithFrame:content.frame];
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
    BOOL originalWantsLayer_ = NO;
};

} // namespace oneui::macos
