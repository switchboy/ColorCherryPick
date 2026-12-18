#pragma once

// A colour gradient across the keyboard drawing: 2..6 colour stops at positions 0..1 and an angle.
// Pure maths, no Qt. The gradient is computed once per key and sent as one per-key frame; nothing here
// animates.

#include <cstddef>
#include <vector>

#include "core/Layout.h"
#include "core/PerKeyColors.h"
#include "core/PreviewLayout.h"
#include "core/Rgb.h"

namespace ccp {

constexpr std::size_t kMinGradientStops = 2;
constexpr std::size_t kMaxGradientStops = 6;

struct GradientStop {
    double position = 0; // 0..1 along the gradient direction
    Rgb color;
};

class Gradient {
public:
    static constexpr std::size_t npos = static_cast<std::size_t>(-1);

    Gradient(); // red to blue, left to right

    const std::vector<GradientStop> &stops() const { return m_stops; }
    double angle() const { return m_angle; } // degrees, 0 = left to right, 90 = top to bottom
    void setAngle(double degrees);           // wrapped into [0, 360)

    bool canAdd() const { return m_stops.size() < kMaxGradientStops; }
    bool canRemove() const { return m_stops.size() > kMinGradientStops; }

    // Adds a stop in the middle of the largest gap, with the colour that is already there (nothing jumps).
    // Returns its index, or npos when there are already kMaxGradientStops.
    std::size_t addStop();
    bool removeStop(std::size_t index);
    // Dragging: the position is clamped between the neighbouring stops, so the order never changes.
    // Moving a stop onto its neighbour gives a hard colour step.
    void moveStop(std::size_t index, double position);
    void setStopColor(std::size_t index, Rgb color);

    Rgb colorAt(double t) const; // t outside 0..1 is clamped

private:
    std::vector<GradientStop> m_stops;
    double m_angle = 0;
};

// Where a key sits along the gradient direction, 0..1. The direction is `angle` degrees (0 = left to right,
// 90 = top to bottom); the corners of the drawing map to 0 and 1, so every angle uses the full range.
double gradientParameter(const PreviewKey &key, double angleDegrees, const LayoutBounds &bounds = LayoutBounds{});

// Colours every drawn key from the gradient.
void applyGradient(const Gradient &gradient, KeyColors &colors);
// Only the visible keys of a layout are coloured; the gradient spans the box around them.
void applyGradient(const Gradient &gradient, KeyColors &colors, const DrawnLayout &layout);

} // namespace ccp
