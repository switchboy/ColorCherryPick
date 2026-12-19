#include "core/PreviewLayout.h"

namespace ccp {

namespace {

struct Spec {
    const char *name;
    std::uint8_t hid;
    double w;
    double gapBefore; // empty space before this key, in key units
    double h;
};

Spec K(const char *name, std::uint8_t hid, double w = 1.0, double gap = 0.0, double h = 1.0) {
    return {name, hid, w, gap, h};
}

// A key without a HID usage (Cherry key, Fn, calculator, media keys). The drawing only knows its name and place; which
// lighting slot it is lives in core/KeySlots.cpp (specialKeySlot).
Spec S(const char *name, double w = 1.0, double gap = 0.0) { return {name, 0, w, gap, 1.0}; }

// Rows of the drawing. Each row lists the main block first, then the navigation cluster, then
// the numpad, so the main block keeps its order within a row. Keys that are two rows tall
// (numpad + and Enter) are listed in the row where they start.
std::vector<std::vector<Spec>> rows() {
    return {
        // row 0: Esc, Cherry key, F1..F12 (aligned with the number row), PrtSc ScrLk Pause,
        // then calculator and the media keys above the numpad
        {K("Esc", 0x29), S("Cherry"), K("F1", 0x3A), K("F2", 0x3B), K("F3", 0x3C), K("F4", 0x3D),
         K("F5", 0x3E, 1, 0.5), K("F6", 0x3F), K("F7", 0x40), K("F8", 0x41),
         K("F9", 0x42, 1, 0.5), K("F10", 0x43), K("F11", 0x44), K("F12", 0x45),
         K("PrtSc", 0x46, 1, 0.25), K("ScrLk", 0x47), K("Pause", 0x48),
         S("Calc", 1, 0.25), S("Prev"), S("PlayPause"), S("Next")},
        // row 1: numbers, Backspace, Ins Home PgUp, NumLk / * -
        {K("`", 0x35), K("1", 0x1E), K("2", 0x1F), K("3", 0x20), K("4", 0x21), K("5", 0x22),
         K("6", 0x23), K("7", 0x24), K("8", 0x25), K("9", 0x26), K("0", 0x27), K("-", 0x2D),
         K("=", 0x2E), K("Backspace", 0x2A, 2),
         K("Ins", 0x49, 1, 0.25), K("Home", 0x4A), K("PgUp", 0x4B),
         K("NumLk", 0x53, 1, 0.25), K("KP/", 0x54), K("KP*", 0x55), K("KP-", 0x56)},
        // row 2: Tab row, Del End PgDn, 7 8 9 +
        {K("Tab", 0x2B, 1.5), K("Q", 0x14), K("W", 0x1A), K("E", 0x08), K("R", 0x15), K("T", 0x17),
         K("Y", 0x1C), K("U", 0x18), K("I", 0x0C), K("O", 0x12), K("P", 0x13), K("[", 0x2F),
         K("]", 0x30), K("\\", 0x31, 1.5),
         K("Del", 0x4C, 1, 0.25), K("End", 0x4D), K("PgDn", 0x4E),
         K("KP7", 0x5F, 1, 0.25), K("KP8", 0x60), K("KP9", 0x61), K("KP+", 0x57, 1, 0, 2)},
        // row 3: Caps row, 4 5 6
        {K("Caps", 0x39, 1.75), K("A", 0x04), K("S", 0x16), K("D", 0x07), K("F", 0x09), K("G", 0x0A),
         K("H", 0x0B), K("J", 0x0D), K("K", 0x0E), K("L", 0x0F), K(";", 0x33), K("'", 0x34),
         K("Enter", 0x28, 2.25),
         K("KP4", 0x5C, 1, 3.5), K("KP5", 0x5D), K("KP6", 0x5E)},
        // row 4: Shift row, Up, 1 2 3 Enter
        {K("LShift", 0xE1, 2.25), K("Z", 0x1D), K("X", 0x1B), K("C", 0x06), K("V", 0x19), K("B", 0x05),
         K("N", 0x11), K("M", 0x10), K(",", 0x36), K(".", 0x37), K("/", 0x38), K("RShift", 0xE5, 2.75),
         K("Up", 0x52, 1, 1.25),
         K("KP1", 0x59, 1, 1.25), K("KP2", 0x5A), K("KP3", 0x5B), K("KPEnter", 0x58, 1, 0, 2)},
        // row 5: bottom row, Left Down Right, 0 .
        {K("LCtrl", 0xE0, 1.25), K("LWin", 0xE3, 1.25), K("LAlt", 0xE2, 1.25), K("Space", 0x2C, 6.25),
         K("RAlt", 0xE6, 1.25), S("Fn", 1.25), K("Menu", 0x65, 1.25), K("RCtrl", 0xE4, 1.25),
         K("Left", 0x50, 1, 0.25), K("Down", 0x51), K("Right", 0x4F),
         K("KP0", 0x62, 2, 0.25), K("KP.", 0x63)},
    };
}

std::vector<PreviewKey> build() {
    std::vector<PreviewKey> keys;
    const auto table = rows();
    for (std::size_t row = 0; row < table.size(); ++row) {
        double x = 0;
        for (const Spec &s : table[row]) {
            x += s.gapBefore;
            keys.push_back({x + s.w / 2, static_cast<double>(row) + s.h / 2, s.w, s.h, s.name, s.hid});
            x += s.w;
        }
    }
    return keys;
}

} // namespace

const std::vector<PreviewKey> &previewKeys() {
    static const std::vector<PreviewKey> keys = build();
    return keys;
}

std::optional<std::size_t> previewKeyIndexByHid(std::uint8_t hid) {
    if (hid == 0) return std::nullopt; // 0 means "no usage" (Cherry, Fn, media keys): it names no particular key
    const auto &keys = previewKeys();
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (keys[i].hid == hid) return i;
    return std::nullopt;
}

std::size_t previewDemoKeyIndex() { return previewKeyIndexByHid(0x0A).value_or(0); }

} // namespace ccp
