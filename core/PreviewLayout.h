#pragma once

// Simplified keyboard drawing for the preview. Our own geometry, in key units
// (one standard key = 1 x 1). Not a map of the real 126 key slots.

#include <vector>

namespace ccp {

struct PreviewKey {
    double x = 0, y = 0; // centre
    double w = 1, h = 1;
};

constexpr double kPreviewWidth = 15.0;
constexpr double kPreviewHeight = 6.0;

const std::vector<PreviewKey> &previewKeys();

} // namespace ccp
