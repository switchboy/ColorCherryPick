#include "core/PerKeyColors.h"

namespace ccp {

KeyColors::KeyColors() : m_colors(previewKeys().size()) {}

void KeyColors::set(std::size_t index, Rgb color) {
    if (index < m_colors.size()) m_colors[index] = color;
}

void KeyColors::fill(Rgb color) {
    for (Rgb &c : m_colors) c = color;
}

void KeyColors::clear() { fill(Rgb{}); }

std::size_t KeyColors::paint(const std::vector<std::uint8_t> &hids, Rgb color) {
    std::size_t painted = 0;
    for (std::uint8_t hid : hids) {
        if (const auto index = previewKeyIndexByHid(hid)) {
            m_colors[*index] = color;
            ++painted;
        }
    }
    return painted;
}

FrameResult buildFrame(const KeyColors &colors, const SlotMap &slots) {
    FrameResult result;
    const auto &keys = previewKeys();
    for (std::size_t i = 0; i < keys.size(); ++i) {
        const Rgb color = colors.at(i);
        // Keys without a HID usage carry their slot; the others are looked up by usage.
        std::optional<std::size_t> slot;
        if (keys[i].slot >= 0) slot = static_cast<std::size_t>(keys[i].slot);
        else if (const auto it = slots.find(keys[i].hid); it != slots.end()) slot = it->second;
        if (!slot || *slot >= proto::kKeySlots) {
            if (!(color == Rgb{})) result.unmapped.push_back(keys[i].name);
            continue;
        }
        result.frame[*slot] = color;
    }
    return result;
}

KeyColors keyColorsFromFrame(const proto::Frame &frame, const SlotMap &slots) {
    KeyColors colors;
    const auto &keys = previewKeys();
    for (std::size_t i = 0; i < keys.size(); ++i) {
        std::optional<std::size_t> slot;
        if (keys[i].slot >= 0) slot = static_cast<std::size_t>(keys[i].slot);
        else if (const auto it = slots.find(keys[i].hid); it != slots.end()) slot = it->second;
        if (slot && *slot < frame.size()) colors.set(i, frame[*slot]);
    }
    return colors;
}

} // namespace ccp
