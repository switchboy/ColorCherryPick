#pragma once

// Which keys of our drawing the connected keyboard actually has, and which lighting slot each one uses, derived from
// the keyboard's own key table (docs/history/MULTI-MODEL-PROPOSAL.md). The drawing itself (previewKeys()) stays the one master
// list, so key indices never change; a layout only says which of them are visible and where they send their colour.

#include <cstddef>
#include <vector>

#include "core/KeySlots.h"
#include "core/KeyTable.h"
#include "core/PerKeyColors.h"
#include "core/PreviewLayout.h"

namespace ccp {

struct DrawnLayout {
    std::vector<bool> visible;             // per previewKeys() index
    std::vector<int> keySlot;              // lighting slot per drawn key, -1 for keys this keyboard does not have
    SlotMap slotMap;                       // HID usage -> slot (named slotMap: "slots" is a Qt keyword macro)
    LayoutBounds bounds;                   // box around the visible keys
    std::size_t hiddenKeys = 0;            // drawn keys the keyboard does not have
    std::vector<std::size_t> undrawnSlots; // slots that have a key in the table but no key in our drawing
    bool fromKeyboard = false;             // false: the 00c4 drawing and map, because there is no usable table

    bool isVisible(std::size_t index) const { return index < visible.size() && visible[index]; }
};

// Everything visible, with the 00c4 map confirmed on hardware.
DrawnLayout fallbackLayout();

// Derived from the keyboard's table. `pid` decides whether the Cherry key and Fn may be drawn: their slots were only
// confirmed on the 00c4. An empty or unusable table gives the fallback.
DrawnLayout layoutFromKeyTable(const KeyTable &table, std::uint16_t pid);

} // namespace ccp
