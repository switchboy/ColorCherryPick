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
        const auto slot = slots.find(keys[i].hid);
        if (slot == slots.end() || slot->second >= proto::kKeySlots) {
            if (!(color == Rgb{})) result.unmapped.push_back(keys[i].name);
            continue;
        }
        result.frame[slot->second] = color;
    }
    return result;
}

} // namespace ccp
