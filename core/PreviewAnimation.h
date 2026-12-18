#pragma once

// Pure maths for the animated preview: the colour of one key at one moment.
// An APPROXIMATION of the firmware effects, tuned to how they looked on a real
// 00c4 (docs/spike-1.md). No Qt, no clock: time is a parameter.

#include <vector>

#include "core/PreviewLayout.h"
#include "core/Protocol.h"
#include "core/Rgb.h"

namespace ccp {

struct PreviewParams {
    proto::Mode mode = proto::Mode::Static;
    Rgb color{0, 255, 0};
    bool rainbow = false;
    proto::Speed speed = proto::Speed::Medium;
    LayoutBounds bounds;   // the box around the keys that are drawn (smaller than the full drawing on a smaller board)
};

// A simulated key press, in key units and seconds.
struct PreviewPress {
    double x = 0, y = 0, time = 0;
};

// Colour at full brightness. Off is {0,0,0}.
Rgb previewKeyColor(const PreviewParams &params, const PreviewKey &key, double time,
                    const std::vector<PreviewPress> &presses);

// How long a press stays relevant for a mode, so callers can drop old ones.
double previewPressLifetime(proto::Mode mode, proto::Speed speed, const LayoutBounds &bounds = LayoutBounds{});

// Display scaling for the firmware brightness levels (Off = 0 ... Full = 1).
double previewBrightnessFactor(proto::Brightness brightness);

} // namespace ccp
