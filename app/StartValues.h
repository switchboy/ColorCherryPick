#pragma once

// What the controls start with, from the last settings this app applied.

#include <QColor>

#include "app/EffectCatalog.h"
#include "app/StateStore.h"

namespace ccp {

struct StartValues {
    int modeIndex = 0;                    // position in the effect list
    QColor color = QColor("#00ff00");
    bool rainbow = false;
    int speedSlider = 2;                  // the slider counts slow (0) to fast (4); the firmware value is 4 - this
    int brightness = 3;                   // 0..4
    bool perKey = false;                  // start on the per-key tab
    bool restored = false;                // something was saved: tell the user where the values come from
};

// `requestedModeIndex` is used when no effect was saved. `forcePerKey` is the command line override.
StartValues startValuesFrom(const SavedState &saved, const EffectCatalog &catalog, int requestedModeIndex,
                            bool forcePerKey);

} // namespace ccp
