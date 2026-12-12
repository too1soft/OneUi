#pragma once

#include <cstddef>
#include <cstring>
#include <xkbcommon/xkbcommon.h>

namespace oneui::linux_platform {
// A compositor may send a map whose declared length excludes the final NUL.
// Never read past the mapping, or discard the last working state on failure.
inline bool installKeyboardMap(xkb_context *context, xkb_keymap *&map, xkb_state *&state,
                               const char *data, std::size_t length) {
    xkb_keymap *next = nullptr;
    if (data && length) {
        if (data[length - 1] == '\0')
            --length;
        if (length && !std::memchr(data, '\0', length))
            next = xkb_keymap_new_from_buffer(context, data, length, XKB_KEYMAP_FORMAT_TEXT_V1,
                                              XKB_KEYMAP_COMPILE_NO_FLAGS);
    }
    // With no usable initial map the old backend silently dropped every key,
    // including shortcuts. Use the local XKB defaults until a valid map arrives.
    if (!next && !state)
        next = xkb_keymap_new_from_names(context, nullptr, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (!next)
        return false;
    auto *nextState = xkb_state_new(next);
    if (!nextState) {
        xkb_keymap_unref(next);
        return false;
    }
    if (state)
        xkb_state_unref(state);
    if (map)
        xkb_keymap_unref(map);
    map = next;
    state = nextState;
    return true;
}
} // namespace oneui::linux_platform
