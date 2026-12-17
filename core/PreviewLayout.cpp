#include "core/PreviewLayout.h"

namespace ccp {

namespace {

// Key widths per row in key units; negative numbers are spacing.
const std::vector<std::vector<double>> kRows = {
    {1, -0.5, 1, 1, 1, 1, -0.5, 1, 1, 1, 1, -0.5, 1, 1, 1, 1},
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2},
    {1.5, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1.5},
    {1.75, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2.25},
    {2.25, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2.75},
    {1.25, 1.25, 1.25, 6.25, 1.25, 1.25, 1.25, 1.25},
};

std::vector<PreviewKey> build() {
    std::vector<PreviewKey> keys;
    for (std::size_t row = 0; row < kRows.size(); ++row) {
        double x = 0;
        for (double w : kRows[row]) {
            if (w < 0) {
                x += -w;
                continue;
            }
            keys.push_back({x + w / 2, static_cast<double>(row) + 0.5, w, 1.0});
            x += w;
        }
    }
    return keys;
}

} // namespace

const std::vector<PreviewKey> &previewKeys() {
    static const std::vector<PreviewKey> keys = build();
    return keys;
}

} // namespace ccp
