#include "core/KeySlots.h"

#include <cstring>

namespace ccp {

// WHAT IS TRUE HERE, AND WHAT WINS. This file holds the slots of the CHERRY MX BOARD 2.0S FL RGB (046a:00c4) as confirmed
// on that keyboard. It is a fallback and a regression guard, not the source of truth: at run time the app asks the keyboard
// for its own key table (core/KeyTable.h) and builds the layout from THAT (core/Layout.h); this table is used only when the
// table cannot be read, for the 00c4, and tests/tst_layout.cpp requires that the live table and this one agree. If they
// ever disagree, the live table is right and this file is stale.
//
// slotMap00c4: generated from the keyboard's own GetKeymap answer (docs/spike-2.md, entries with flags 0x20), for the keys
// of our drawing. The slots of W A S D, the arrows, Esc, Space and numpad Enter were also confirmed by lighting them and
// looking. specialKeySlot (below): the keys without a HID usage, each confirmed by eye.
const SlotMap &slotMap00c4() {
    static const SlotMap map = {
    {0x04, 9}, // A
    {0x05, 40}, // B
    {0x06, 28}, // C
    {0x07, 21}, // D
    {0x08, 20}, // E
    {0x09, 27}, // F
    {0x0A, 33}, // G
    {0x0B, 39}, // H
    {0x0C, 50}, // I
    {0x0D, 45}, // J
    {0x0E, 51}, // K
    {0x0F, 57}, // L
    {0x10, 52}, // M
    {0x11, 46}, // N
    {0x12, 56}, // O
    {0x13, 62}, // P
    {0x14, 8}, // Q
    {0x15, 26}, // R
    {0x16, 15}, // S
    {0x17, 32}, // T
    {0x18, 44}, // U
    {0x19, 34}, // V
    {0x1A, 14}, // W
    {0x1B, 22}, // X
    {0x1C, 38}, // Y
    {0x1D, 16}, // Z
    {0x1E, 7}, // 1
    {0x1F, 13}, // 2
    {0x20, 19}, // 3
    {0x21, 25}, // 4
    {0x22, 31}, // 5
    {0x23, 37}, // 6
    {0x24, 43}, // 7
    {0x25, 49}, // 8
    {0x26, 55}, // 9
    {0x27, 61}, // 0
    {0x28, 81}, // Enter
    {0x29, 0}, // Esc
    {0x2A, 79}, // Backspace
    {0x2B, 2}, // Tab
    {0x2C, 41}, // Space
    {0x2D, 67}, // -
    {0x2E, 73}, // =
    {0x2F, 68}, // [
    {0x30, 74}, // ]
    {0x31, 80}, // backslash
    {0x33, 63}, // ;
    {0x34, 69}, // '
    {0x35, 1}, // `
    {0x36, 58}, // ,
    {0x37, 64}, // .
    {0x38, 70}, // /
    {0x39, 3}, // Caps
    {0x3A, 12}, // F1
    {0x3B, 18}, // F2
    {0x3C, 24}, // F3
    {0x3D, 30}, // F4
    {0x3E, 36}, // F5
    {0x3F, 42}, // F6
    {0x40, 48}, // F7
    {0x41, 54}, // F8
    {0x42, 60}, // F9
    {0x43, 66}, // F10
    {0x44, 72}, // F11
    {0x45, 78}, // F12
    {0x46, 84}, // PrtSc
    {0x47, 90}, // ScrLk
    {0x48, 96}, // Pause
    {0x49, 85}, // Ins
    {0x4A, 91}, // Home
    {0x4B, 97}, // PgUp
    {0x4C, 86}, // Del
    {0x4D, 92}, // End
    {0x4E, 98}, // PgDn
    {0x4F, 101}, // Right
    {0x50, 89}, // Left
    {0x51, 95}, // Down
    {0x52, 94}, // Up
    {0x53, 103}, // NumLk
    {0x54, 109}, // KP/
    {0x55, 115}, // KP*
    {0x56, 121}, // KP-
    {0x57, 122}, // KP+
    {0x58, 124}, // KPEnter
    {0x59, 106}, // KP1
    {0x5A, 112}, // KP2
    {0x5B, 118}, // KP3
    {0x5C, 105}, // KP4
    {0x5D, 111}, // KP5
    {0x5E, 117}, // KP6
    {0x5F, 104}, // KP7
    {0x60, 110}, // KP8
    {0x61, 116}, // KP9
    {0x62, 113}, // KP0
    {0x63, 119}, // KP.
    {0x65, 77}, // Menu
    {0xE0, 5}, // LCtrl
    {0xE1, 4}, // LShift
    {0xE2, 17}, // LAlt
    {0xE3, 11}, // LWin
    {0xE4, 83}, // RCtrl
    {0xE5, 82}, // RShift
    {0xE6, 65}, // RAlt
    };
    return map;
}

std::optional<std::size_t> specialKeySlot(const char *name) {
    // Found by lighting one slot at a time on a 00c4 and asking which key lit (docs/spike-2.md). They have no HID usage in
    // the keyboard's table that we can match by, so they are known by name.
    struct Special {
        const char *name;
        std::size_t slot;
    };
    static const Special kSpecial[] = {{"Cherry", 6}, {"Fn", 71}, {"Calc", 102}, {"Prev", 108}, {"PlayPause", 114}, {"Next", 120}};
    if (!name) return std::nullopt;
    for (const Special &s : kSpecial)
        if (std::strcmp(s.name, name) == 0) return s.slot;
    return std::nullopt;
}

std::optional<std::size_t> keySlot(const PreviewKey &key) {
    if (key.hid == 0) return specialKeySlot(key.name);
    const auto it = slotMap00c4().find(key.hid);
    if (it == slotMap00c4().end()) return std::nullopt;
    return it->second;
}

} // namespace ccp
