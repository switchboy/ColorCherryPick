#include "app/GradientEditor.h"

#include <QVariantMap>

namespace ccp {

namespace {
QColor toQColor(Rgb c) { return QColor(c.r, c.g, c.b); }
Rgb toRgb(const QColor &c) {
    return Rgb{static_cast<std::uint8_t>(c.red()), static_cast<std::uint8_t>(c.green()),
               static_cast<std::uint8_t>(c.blue())};
}
constexpr int kBarSamples = 96;
} // namespace

GradientEditor::GradientEditor(QObject *parent) : QObject(parent), m_result(this) { recompute(); }

// QML reads these on every binding evaluation (the bar reads them per slice while a marker is dragged), so they are built
// once per change in recompute() and handed out from the cache.
QVariantList GradientEditor::stops() const { return m_stopsCache; }

QVariantList GradientEditor::barColors() const { return m_barCache; }

void GradientEditor::setAngle(double degrees) {
    const double before = m_gradient.angle();
    m_gradient.setAngle(degrees);
    if (m_gradient.angle() == before) return;
    emit angleChanged();
    recompute();
}

int GradientEditor::addStop() {
    const std::size_t index = m_gradient.addStop();
    if (index == Gradient::npos) return -1;
    recompute();
    emit stopsChanged();
    return static_cast<int>(index);
}

bool GradientEditor::removeStop(int index) {
    if (index < 0 || !m_gradient.removeStop(static_cast<std::size_t>(index))) return false;
    recompute();
    emit stopsChanged();
    return true;
}

void GradientEditor::moveStop(int index, double position) {
    if (index < 0 || static_cast<std::size_t>(index) >= m_gradient.stops().size()) return;
    const double before = m_gradient.stops()[static_cast<std::size_t>(index)].position;
    m_gradient.moveStop(static_cast<std::size_t>(index), position);
    if (m_gradient.stops()[static_cast<std::size_t>(index)].position == before) return;
    recompute();
    emit stopsChanged();
}

void GradientEditor::setStopColor(int index, const QColor &color) {
    if (index < 0 || static_cast<std::size_t>(index) >= m_gradient.stops().size()) return;
    if (m_gradient.stops()[static_cast<std::size_t>(index)].color == toRgb(color)) return;
    m_gradient.setStopColor(static_cast<std::size_t>(index), toRgb(color));
    recompute();
    emit stopsChanged();
}

void GradientEditor::setLayout(const DrawnLayout &layout) {
    m_layout = layout;
    m_result.setLayout(layout);
    recompute();
}

void GradientEditor::recompute() {
    m_stopsCache.clear();
    for (const GradientStop &s : m_gradient.stops()) {
        QVariantMap m;
        m["position"] = s.position;
        m["color"] = toQColor(s.color);
        m_stopsCache.append(m);
    }
    m_barCache.clear();
    m_barCache.reserve(kBarSamples);
    for (int i = 0; i < kBarSamples; ++i)
        m_barCache.append(toQColor(m_gradient.colorAt(static_cast<double>(i) / (kBarSamples - 1))));
    KeyColors colors;
    applyGradient(m_gradient, colors, m_layout);
    m_result.setColors(colors);
}

} // namespace ccp
