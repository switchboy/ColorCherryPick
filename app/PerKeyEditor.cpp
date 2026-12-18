#include "app/PerKeyEditor.h"

#include <algorithm>

#include "core/PreviewAnimation.h"

namespace ccp {

namespace {
Rgb toRgb(const QColor &c) {
    return Rgb{static_cast<std::uint8_t>(c.red()), static_cast<std::uint8_t>(c.green()),
               static_cast<std::uint8_t>(c.blue())};
}
} // namespace

PerKeyEditor::PerKeyEditor(QObject *parent) : QObject(parent) { refresh(); }

QString PerKeyEditor::applyBlockedReason() const {
    return tr("Per-key colours cannot be sent yet: this keyboard's key map has not been verified.");
}

void PerKeyEditor::setBrightness(int brightness) {
    const auto b = static_cast<proto::Brightness>(std::clamp(brightness, 0, 4));
    if (m_brightness == b) return;
    m_brightness = b;
    emit brightnessChanged();
    refresh();
}

void PerKeyEditor::paint(int index, const QColor &color) {
    if (index < 0 || static_cast<std::size_t>(index) >= m_colors.size()) return;
    const Rgb rgb = toRgb(color);
    if (m_colors.at(static_cast<std::size_t>(index)) == rgb) return;
    m_colors.set(static_cast<std::size_t>(index), rgb);
    refresh();
}

void PerKeyEditor::fill(const QColor &color) {
    m_colors.fill(toRgb(color));
    refresh();
}

void PerKeyEditor::clear() {
    m_colors.clear();
    refresh();
}

void PerKeyEditor::paintWasd(const QColor &color) {
    m_colors.paint(kWasdKeys, toRgb(color));
    refresh();
}

void PerKeyEditor::paintArrows(const QColor &color) {
    m_colors.paint(kArrowKeys, toRgb(color));
    refresh();
}

// Recomputes what is shown (stored colour scaled by the brightness) and announces a change only
// if something is different.
void PerKeyEditor::refresh() {
    const double factor = previewBrightnessFactor(m_brightness);
    QVariantList display;
    display.reserve(static_cast<qsizetype>(m_colors.size()));
    for (const Rgb &c : m_colors.colors())
        display.append(QColor::fromRgbF(c.r / 255.0 * factor, c.g / 255.0 * factor, c.b / 255.0 * factor));
    if (display == m_display) return;
    m_display = display;
    emit colorsChanged();
}

} // namespace ccp
