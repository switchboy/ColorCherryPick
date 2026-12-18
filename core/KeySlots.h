#pragma once

// Which lighting slot belongs to which key of the drawing, for the CHERRY MX BOARD 2.0S FL RGB
// (046a:00c4). Slots are positions 0..125 of the keyboard's own 21 x 6 matrix; do not derive screen
// positions from them (the calculator key's slot is not where the key sits).

#include <optional>

#include "core/PerKeyColors.h"

namespace ccp {

// USB HID usage -> slot, for keys that have a HID usage.
const SlotMap &slotMap00c4();

// The slot of a key of the drawing: its own slot for keys without HID usage, else via the map.
std::optional<std::size_t> keySlot(const PreviewKey &key);

} // namespace ccp
