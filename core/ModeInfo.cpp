#include "core/ModeInfo.h"

namespace ccp {

using proto::Mode;

const std::vector<ModeInfo> &selectableModes() {
    //                mode            name         description                                                       colour rainbow speed reactive
    static const std::vector<ModeInfo> modes = {
        {Mode::Static,    "Static",    "One solid colour on every key",                                           true,  false, false, false},
        {Mode::Wave,      "Wave",      "A colour wave sweeping left to right, or a moving rainbow",               true,  true,  true,  false},
        {Mode::Spectrum,  "Spectrum",  "All keys cycle through the colours together",                             false, false, true,  false},
        {Mode::Breathing, "Breathing", "The whole keyboard fades in and out in one colour",                       true,  false, true,  false},
        {Mode::Rolling,   "Rolling",   "A rainbow rolling downwards",                                             false, false, true,  false},
        {Mode::Curve,     "Curve",     "A colour sweeping row by row, left to right then right to left",          true,  false, true,  false},
        {Mode::Scan,      "Scan",      "A colour sweeping diagonally from corner to corner",                      true,  false, false, false},
        {Mode::Radiation, "Radiation", "Reacts to key presses: a ripple along the row of the pressed key",        true,  false, true,  true},
        {Mode::Ripples,   "Ripples",   "Reacts to key presses: a ripple spreading over all rows",                 true,  false, true,  true},
        {Mode::SingleKey, "Single key","Reacts to key presses: the pressed key lights up and fades slowly",       true,  false, true,  true},
    };
    return modes;
}

const ModeInfo *modeInfo(proto::Mode mode) {
    for (const ModeInfo &info : selectableModes())
        if (info.mode == mode) return &info;
    return nullptr;
}

} // namespace ccp
