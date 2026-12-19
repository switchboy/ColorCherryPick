#include "core/PerKeyColors.h"

#include "core/KeySlots.h"
#include "core/Layout.h"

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
    std::vector<bool> done(m_colors.size(), false); // each key counts once, however often its usage is listed
    std::size_t painted = 0;
    for (std::uint8_t hid : hids) {
        const auto index = previewKeyIndexByHid(hid);
        if (!index || done[*index]) continue;
        done[*index] = true;
        m_colors[*index] = color;
        ++painted;
    }
    return painted;
}

FrameResult buildFrame(const KeyColors &colors, const SlotMap &slotMap) {
    FrameResult result;
    const auto &keys = previewKeys();
    std::vector<bool> taken(proto::kKeySlots, false);
    for (std::size_t i = 0; i < keys.size(); ++i) {
        const Rgb color = colors.at(i);
        // Keys without a HID usage are known by name (KeySlots.cpp); the others are looked up by usage.
        std::optional<std::size_t> slot;
        if (keys[i].hid == 0) slot = specialKeySlot(keys[i].name);
        else if (const auto it = slotMap.find(keys[i].hid); it != slotMap.end()) slot = it->second;
        // Two keys on one slot would let "the last one win" without a word: the later key is reported instead.
        if (!slot || *slot >= proto::kKeySlots || taken[*slot]) {
            if (!(color == Rgb{})) result.unmapped.push_back(keys[i].name);
            continue;
        }
        taken[*slot] = true;
        result.frame[*slot] = color;
    }
    return result;
}

KeyColors keyColorsFromFrame(const proto::Frame &frame, const SlotMap &slotMap) {
    KeyColors colors;
    const auto &keys = previewKeys();
    for (std::size_t i = 0; i < keys.size(); ++i) {
        std::optional<std::size_t> slot;
        if (keys[i].hid == 0) slot = specialKeySlot(keys[i].name);
        else if (const auto it = slotMap.find(keys[i].hid); it != slotMap.end()) slot = it->second;
        if (slot && *slot < frame.size()) colors.set(i, frame[*slot]);
    }
    return colors;
}

FrameResult buildFrame(const KeyColors &colors, const DrawnLayout &layout) {
    FrameResult result;
    const auto &keys = previewKeys();
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (!layout.isVisible(i)) continue;
        const Rgb color = colors.at(i);
        const int slot = i < layout.keySlot.size() ? layout.keySlot[i] : -1;
        if (slot < 0 || static_cast<std::size_t>(slot) >= proto::kKeySlots) {
            if (!(color == Rgb{})) result.unmapped.push_back(keys[i].name);
            continue;
        }
        result.frame[static_cast<std::size_t>(slot)] = color;
    }
    return result;
}

KeyColors keyColorsFromFrame(const proto::Frame &frame, const DrawnLayout &layout) {
    KeyColors colors;
    const auto &keys = previewKeys();
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (!layout.isVisible(i)) continue;
        const int slot = i < layout.keySlot.size() ? layout.keySlot[i] : -1;
        if (slot >= 0 && static_cast<std::size_t>(slot) < frame.size()) colors.set(i, frame[static_cast<std::size_t>(slot)]);
    }
    return colors;
}

} // namespace ccp
