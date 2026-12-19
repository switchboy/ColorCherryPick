#include "core/Layout.h"

#include "core/KeySlots.h"

#include <algorithm>
#include <cstring>

namespace ccp {

namespace {

constexpr std::uint16_t kPid00c4 = 0x00C4;

struct ConsumerKey {
    const char *name;
    std::uint16_t usage;
};
// Consumer page usages of the keys the 00c4 has above its numpad; recognised from the table on any model.
constexpr ConsumerKey kConsumerKeys[] = {{"Calc", 0x0192}, {"Prev", 0x00B6}, {"PlayPause", 0x00CD}, {"Next", 0x00B5}};

LayoutBounds boundsOf(const std::vector<bool> &visible) {
    LayoutBounds b{1e9, 1e9, -1e9, -1e9};
    bool any = false;
    const auto &keys = previewKeys();
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (!visible[i]) continue;
        any = true;
        b.minX = std::min(b.minX, keys[i].x - keys[i].w / 2);
        b.maxX = std::max(b.maxX, keys[i].x + keys[i].w / 2);
        b.minY = std::min(b.minY, keys[i].y - keys[i].h / 2);
        b.maxY = std::max(b.maxY, keys[i].y + keys[i].h / 2);
    }
    return any ? b : LayoutBounds{};
}

} // namespace

DrawnLayout fallbackLayout() {
    DrawnLayout l;
    const auto &keys = previewKeys();
    l.visible.assign(keys.size(), true);
    l.keySlot.resize(keys.size(), -1);
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (const auto s = keySlot(keys[i])) l.keySlot[i] = static_cast<int>(*s);
    l.slotMap = slotMap00c4();
    l.bounds = LayoutBounds{};
    return l;
}

DrawnLayout layoutFromKeyTable(const KeyTable &table, std::uint16_t pid) {
    SlotMap slots = slotMapFromKeyTable(table);
    if (slots.empty()) return fallbackLayout(); // nothing usable in the table

    DrawnLayout l;
    const auto &keys = previewKeys();
    l.visible.assign(keys.size(), false);
    l.keySlot.assign(keys.size(), -1);
    l.slotMap = std::move(slots);
    l.fromKeyboard = true;

    std::vector<bool> used(proto::kKeySlots, false);
    for (std::size_t i = 0; i < keys.size(); ++i) {
        const PreviewKey &k = keys[i];
        int slot = -1;
        if (k.hid != 0) {
            const auto it = l.slotMap.find(k.hid);
            if (it != l.slotMap.end()) slot = static_cast<int>(it->second);
        } else {
            for (const ConsumerKey &c : kConsumerKeys)
                if (std::strcmp(k.name, c.name) == 0)
                    if (const auto s = slotForConsumerUsage(table, c.usage)) slot = static_cast<int>(*s);
            // The Cherry key and Fn have no usage; their slots are only known for the 00c4 (confirmed by eye), and
            // only trusted when the table still shows the special-key entry there.
            const bool special = std::strcmp(k.name, "Cherry") == 0 || std::strcmp(k.name, "Fn") == 0;
            if (special && pid == kPid00c4)
                if (const auto known = specialKeySlot(k.name))
                    if (table.hasKey(*known) && table.entries[*known].flags == 0xA0) slot = static_cast<int>(*known);
        }
        if (slot >= 0 && !used[static_cast<std::size_t>(slot)]) {
            used[static_cast<std::size_t>(slot)] = true;
            l.keySlot[i] = slot;
            l.visible[i] = true;
        } else {
            ++l.hiddenKeys;
        }
    }
    for (std::size_t s = 0; s < proto::kKeySlots; ++s)
        if (table.hasKey(s) && !used[s]) l.undrawnSlots.push_back(s);
    // A table in which not one of our keys exists is of no use to the drawing: show the full one instead of nothing.
    if (std::none_of(l.visible.begin(), l.visible.end(), [](bool v) { return v; })) return fallbackLayout();
    l.bounds = boundsOf(l.visible);
    return l;
}

} // namespace ccp
