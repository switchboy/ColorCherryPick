#include "app/StartValues.h"

namespace ccp {

StartValues startValuesFrom(const SavedState &saved, const EffectCatalog &catalog, int requestedModeIndex,
                            bool forcePerKey) {
    StartValues v;
    v.modeIndex = requestedModeIndex;
    v.restored = !saved.lastKind.isEmpty();

    if (saved.effect) {
        const proto::Effect &e = *saved.effect;
        for (int i = 0; i < catalog.modes().size(); ++i)
            if (catalog.modes().at(i).toMap().value("mode").toInt() == static_cast<int>(e.mode)) v.modeIndex = i;
        v.color = QColor(e.color.r, e.color.g, e.color.b);
        v.rainbow = e.rainbow;
        v.speedSlider = 4 - static_cast<int>(e.speed);
        v.brightness = static_cast<int>(e.brightness);
    }
    // One brightness slider serves both tabs: take the one of whatever was applied last.
    if (saved.lastKind == "perkey" && saved.frame) v.brightness = static_cast<int>(saved.frame->brightness);
    v.perKey = forcePerKey || (saved.lastKind == "perkey" && saved.frame.has_value());
    return v;
}

} // namespace ccp
