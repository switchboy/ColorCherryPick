#pragma once

// Per-key colour editing state and its translation to the keyboard's lighting slotMap.
// No Qt, no I/O. The slot of a key comes from a SlotMap (the keyboard's own key table, or the 00c4 map confirmed on
// hardware, docs/spike-2.md); a coloured key that has no slot is reported as unmapped and the frame is not sent.

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/PreviewLayout.h"
#include "core/Protocol.h"
#include "core/Rgb.h"

namespace ccp {

// Standard USB HID usages of the keyboard page (see PreviewLayout.h).
inline const std::vector<std::uint8_t> kWasdKeys = {0x1A, 0x04, 0x16, 0x07};  // W A S D
inline const std::vector<std::uint8_t> kArrowKeys = {0x52, 0x50, 0x51, 0x4F}; // Up Left Down Right

// One colour per key of the drawing (previewKeys()), all off at the start.
class KeyColors {
public:
    KeyColors();

    std::size_t size() const { return m_colors.size(); }
    const Rgb &at(std::size_t index) const { return m_colors.at(index); }
    const std::vector<Rgb> &colors() const { return m_colors; }
    bool anyLit() const {
        for (const Rgb &c : m_colors)
            if (!(c == Rgb{})) return true;
        return false;
    }

    void set(std::size_t index, Rgb color); // out of range: ignored
    void fill(Rgb color);
    void clear();
    // Paints the keys with these HID usages; returns how many keys were painted.
    std::size_t paint(const std::vector<std::uint8_t> &hids, Rgb color);

private:
    std::vector<Rgb> m_colors;
};

// HID usage id -> lighting slot (0 .. kKeySlots-1). Filled from the keyboard's own key table (core/KeyTable.h).
using SlotMap = std::unordered_map<std::uint8_t, std::size_t>;

struct FrameResult {
    proto::Frame frame{};
    std::vector<std::string> unmapped; // names of keys that have a colour but no valid slot
};

FrameResult buildFrame(const KeyColors &colors, const SlotMap &slotMap);

// The inverse: the colours of the drawn keys, from a frame and the slot map. Slots without a drawn key
// are ignored.
KeyColors keyColorsFromFrame(const proto::Frame &frame, const SlotMap &slotMap);

struct DrawnLayout;
// With a layout: only visible keys are written, each to the slot the layout gave it. A visible key that has no slot
// is reported as unmapped (a bug in the layout must not pass silently); hidden keys are ignored.
FrameResult buildFrame(const KeyColors &colors, const DrawnLayout &layout);
KeyColors keyColorsFromFrame(const proto::Frame &frame, const DrawnLayout &layout);

} // namespace ccp
