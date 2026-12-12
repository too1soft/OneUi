// Standalone: c++ -std=c++17 tests/wayland_keyboard_test.cpp -lxkbcommon -o wayland_keyboard_test
#include "../src/platform/linux/keyboard_wayland.h"
#include <cassert>
#include <cstdlib>
#include <string>

int main() {
    using oneui::linux_platform::installKeyboardMap;
    auto *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    assert(context);
    xkb_keymap *map = nullptr;
    xkb_state *state = nullptr;
    assert(installKeyboardMap(context, map, state, nullptr, 0));
    xkb_rule_names names{};
    names.layout = "us";
    auto *us = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    assert(us);
    char *text = xkb_keymap_get_as_string(us, XKB_KEYMAP_FORMAT_TEXT_V1);
    const auto length = std::strlen(text);
    for (auto size : {length, length + 1}) {
        assert(installKeyboardMap(context, map, state, text, size));
        assert(xkb_state_key_get_utf32(state, 38) == 'a');
        assert(xkb_state_key_get_utf32(state, 10) == '1');
        xkb_state_update_key(state, 37, XKB_KEY_DOWN);
        xkb_state_update_key(state, 50, XKB_KEY_DOWN);
        assert(xkb_state_mod_name_is_active(state, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE));
        assert(xkb_state_mod_name_is_active(state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE));
        assert(xkb_state_key_get_one_sym(state, 28) == XKB_KEY_T);
    }
    auto *previous = state;
    assert(!installKeyboardMap(context, map, state, "bad\0map", 7));
    assert(previous == state);
    std::free(text);
    xkb_keymap_unref(us);
    xkb_state_unref(state);
    xkb_keymap_unref(map);
    xkb_context_unref(context);
}
