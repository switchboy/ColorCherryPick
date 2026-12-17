#pragma once

// What each firmware mode accepts and how it behaves, from the owner's observations
// (docs/spike-1.md). Drives which controls the UI shows.

#include <vector>

#include "core/Protocol.h"

namespace ccp {

struct ModeInfo {
    proto::Mode mode;
    const char *name;
    const char *description;
    bool usesColor;        // false: the firmware ignores the colour
    bool supportsRainbow;  // the rainbow flag has a visible effect (verified on Wave only)
    bool supportsSpeed;    // from the vendor's mode attributes; NOT yet verified for every mode
    bool reactive;         // reacts to key presses
};

// Selectable modes in display order. Never contains Mode::Custom (per-key, see Frame).
const std::vector<ModeInfo> &selectableModes();

// nullptr for modes that are not selectable.
const ModeInfo *modeInfo(proto::Mode mode);

} // namespace ccp
