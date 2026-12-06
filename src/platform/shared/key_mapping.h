#pragma once
#include "oneui/widget.h"
namespace oneui::platform {
inline unsigned int asciiVirtualKey(unsigned int code) {
    if (code >= 'a' && code <= 'z')
        return code - 'a' + 'A';
    switch (code) {
    case '!':
        return '1';
    case '@':
        return '2';
    case '#':
        return '3';
    case '$':
        return '4';
    case '%':
        return '5';
    case '^':
        return '6';
    case '&':
        return '7';
    case '*':
        return '8';
    case '(':
        return '9';
    case ')':
        return '0';
    case ';':
    case ':':
        return 186;
    case '=':
    case '+':
        return 187;
    case ',':
    case '<':
        return 188;
    case '-':
    case '_':
        return 189;
    case '.':
    case '>':
        return 190;
    case '/':
    case '?':
        return 191;
    case '`':
    case '~':
        return 192;
    case '[':
    case '{':
        return 219;
    case '\\':
    case '|':
        return 220;
    case ']':
    case '}':
        return 221;
    case '\'':
    case '"':
        return 222;
    default:
        return code;
    }
}
inline bool printableVirtualKey(unsigned int code) {
    return code == 0 || code == 32 || (code >= 48 && code <= 90) || (code >= 96 && code <= 111) ||
           (code >= 186 && code <= 222);
}
// virtualKey uses the existing Win32-compatible namespace on every backend;
// scanCode remains native. This keeps terminal/raw-key consumers compatible.
inline Key logicalKey(unsigned int code) {
    switch (code) {
    case 9:
        return Key::Tab;
    case 13:
        return Key::Enter;
    case 32:
        return Key::Space;
    case 8:
        return Key::Backspace;
    case 27:
        return Key::Escape;
    case 37:
        return Key::Left;
    case 38:
        return Key::Up;
    case 39:
        return Key::Right;
    case 40:
        return Key::Down;
    case 36:
        return Key::Home;
    case 35:
        return Key::End;
    case 33:
        return Key::PageUp;
    case 34:
        return Key::PageDown;
    case 46:
        return Key::Delete;
    case 113:
        return Key::F2;
    case 'A':
        return Key::A;
    case 'C':
        return Key::C;
    case 'V':
        return Key::V;
    case 'X':
        return Key::X;
    default:
        return Key::Other;
    }
}
} // namespace oneui::platform
