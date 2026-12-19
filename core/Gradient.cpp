#include "core/Gradient.h"

#include <algorithm>
#include <cmath>

namespace ccp {

namespace {

constexpr double kPi = 3.14159265358979323846;

Rgb lerp(Rgb a, Rgb b, double t) {
    auto mix = [t](std::uint8_t x, std::uint8_t y) {
        return static_cast<std::uint8_t>(std::lround(x + (y - x) * t));
    };
    return {mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b)};
}

} // namespace

Gradient::Gradient() : m_stops{{0.0, {255, 0, 0}}, {1.0, {0, 0, 255}}} {}

void Gradient::setAngle(double degrees) {
    if (!std::isfinite(degrees)) return; // fmod(inf) is NaN, and NaN would poison every colour after it
    m_angle = std::fmod(degrees, 360.0);
    if (m_angle < 0) m_angle += 360.0;
}

Rgb Gradient::colorAt(double t) const {
    t = std::clamp(t, 0.0, 1.0);
    if (t < m_stops.front().position) return m_stops.front().color;
    // The last stop at or before t. At a shared position the later stop wins (a hard edge).
    std::size_t i = 0;
    for (std::size_t k = 0; k < m_stops.size(); ++k)
        if (m_stops[k].position <= t) i = k;
    if (i + 1 >= m_stops.size()) return m_stops[i].color;
    const double span = m_stops[i + 1].position - m_stops[i].position; // > 0: the next stop is after t
    return lerp(m_stops[i].color, m_stops[i + 1].color, (t - m_stops[i].position) / span);
}

std::size_t Gradient::addStop() {
    if (!canAdd()) return npos;
    std::size_t gapAfter = 0;
    double largest = -1;
    for (std::size_t i = 0; i + 1 < m_stops.size(); ++i) {
        const double gap = m_stops[i + 1].position - m_stops[i].position;
        if (gap > largest) {
            largest = gap;
            gapAfter = i;
        }
    }
    const double position = (m_stops[gapAfter].position + m_stops[gapAfter + 1].position) / 2.0;
    const GradientStop stop{position, colorAt(position)};
    m_stops.insert(m_stops.begin() + static_cast<std::ptrdiff_t>(gapAfter) + 1, stop);
    return gapAfter + 1;
}

bool Gradient::removeStop(std::size_t index) {
    if (!canRemove() || index >= m_stops.size()) return false;
    m_stops.erase(m_stops.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
}

void Gradient::moveStop(std::size_t index, double position) {
    if (index >= m_stops.size() || std::isnan(position)) return; // clamp() lets NaN through and would break the order
    const double low = index > 0 ? m_stops[index - 1].position : 0.0;
    const double high = index + 1 < m_stops.size() ? m_stops[index + 1].position : 1.0;
    m_stops[index].position = std::clamp(position, low, high);
}

void Gradient::setStopColor(std::size_t index, Rgb color) {
    if (index < m_stops.size()) m_stops[index].color = color;
}

double gradientParameter(const PreviewKey &key, double angleDegrees, const LayoutBounds &box) {
    const double rad = angleDegrees * kPi / 180.0;
    const double dx = std::cos(rad), dy = std::sin(rad);
    auto along = [&](double x, double y) { return x * dx + y * dy; };
    const double corners[] = {along(box.minX, box.minY), along(box.maxX, box.minY), along(box.minX, box.maxY),
                              along(box.maxX, box.maxY)};
    const double lo = *std::min_element(std::begin(corners), std::end(corners));
    const double hi = *std::max_element(std::begin(corners), std::end(corners));
    if (!(hi - lo > 1e-9)) return 0.5; // a box without extent has no "from" and "to": the middle of the gradient
    return std::clamp((along(key.x, key.y) - lo) / (hi - lo), 0.0, 1.0);
}

void applyGradient(const Gradient &gradient, KeyColors &colors) {
    const auto &keys = previewKeys();
    for (std::size_t i = 0; i < keys.size(); ++i)
        colors.set(i, gradient.colorAt(gradientParameter(keys[i], gradient.angle())));
}

void applyGradient(const Gradient &gradient, KeyColors &colors, const DrawnLayout &layout) {
    const auto &keys = previewKeys();
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (layout.isVisible(i))
            colors.set(i, gradient.colorAt(gradientParameter(keys[i], gradient.angle(), layout.bounds)));
}

} // namespace ccp
