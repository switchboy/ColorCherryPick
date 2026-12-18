#pragma once

// Keyboard drawing for the preview and the per-key editor: the CHERRY MX BOARD 2.0S FL RGB (US)
// as the owner saw it on the real keyboard: a full-size ANSI layout plus the Cherry key, the
// calculator and three media keys, with Fn instead of a right Windows key. Drawn by us, in key units (one standard key = 1 x 1). Every key carries a name and
// its USB HID keyboard-page usage id (a public standard), which is how a key on screen will be
// matched to a lighting slot of the keyboard once that table has been verified (spike S2).

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace ccp {

struct PreviewKey {
    double x = 0, y = 0; // centre
    double w = 1, h = 1;
    const char *name = "";
    std::uint8_t hid = 0; // USB HID usage id, keyboard/keypad page (0x07); 0 for keys without one
    int slot = -1;        // lighting slot for keys that have no HID usage (Cherry, Fn, media), else -1
};

constexpr double kPreviewWidth = 22.5;
constexpr double kPreviewHeight = 6.0;

// The box around the keys that are drawn. The full drawing is kPreviewWidth x kPreviewHeight; a layout with fewer keys
// (docs/MULTI-MODEL-PROPOSAL.md) has a smaller box, and everything that depends on "the whole keyboard" uses it.
struct LayoutBounds {
    double minX = 0, minY = 0, maxX = kPreviewWidth, maxY = kPreviewHeight;
    double width() const { return maxX - minX; }
    double height() const { return maxY - minY; }
};

const std::vector<PreviewKey> &previewKeys();

std::optional<std::size_t> previewKeyIndexByHid(std::uint8_t hid);

// Index of the key the preview presses by itself to demonstrate reactive effects: G.
std::size_t previewDemoKeyIndex();

} // namespace ccp
