#pragma once

// Which lighting slot belongs to which key of the drawing, for the CHERRY MX BOARD 2.0S FL RGB
// (046a:00c4). Slots are positions 0..125 of the keyboard's own 21 x 6 matrix. Screen positions come
// from our drawing, not from the matrix.

#include <optional>

#include "core/PerKeyColors.h"

namespace ccp {

// USB HID usage -> slot, for keys that have a HID usage.
const SlotMap &slotMap00c4();

// The slot of a key without a HID usage, by its name in the drawing: the Cherry key, Fn, the calculator and the three
// media keys. nullopt for any other name. This is where that knowledge lives; the drawing holds only geometry and names.
std::optional<std::size_t> specialKeySlot(const char *name);

// The slot of a key of the drawing: through the map for keys with a HID usage, through specialKeySlot for the others.
std::optional<std::size_t> keySlot(const PreviewKey &key);

} // namespace ccp
