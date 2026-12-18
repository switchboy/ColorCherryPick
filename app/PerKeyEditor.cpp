#include "app/PerKeyEditor.h"

#include <algorithm>
#include <utility>
#include <QStringList>

#include "core/PreviewAnimation.h"

namespace ccp {

namespace {
Rgb toRgb(const QColor &c) {
    return Rgb{static_cast<std::uint8_t>(c.red()), static_cast<std::uint8_t>(c.green()),
               static_cast<std::uint8_t>(c.blue())};
}
} // namespace

PerKeyEditor::PerKeyEditor(QObject *parent) : PerKeyEditor(slotMap00c4(), parent) {}

PerKeyEditor::PerKeyEditor(SlotMap slotMap, QObject *parent) : QObject(parent), m_slots(std::move(slotMap)) {
    refresh();
}

QString PerKeyEditor::applyBlockedReason() const {
    const auto unmapped = frameResult().unmapped;
    if (unmapped.empty()) return {};
    QStringList names;
    for (const std::string &n : unmapped) names << QString::fromStdString(n);
    return tr("These keys have no lighting slot on this keyboard and cannot be sent: %1").arg(names.join(", "));
}

void PerKeyEditor::setLayout(const DrawnLayout &layout) {
    m_layout = layout;
    emit colorsChanged(); // canApply and the blocked reason depend on the visible keys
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

void PerKeyEditor::setColors(const KeyColors &colors) {
    m_colors = colors;
    refresh();
}

void PerKeyEditor::copyFrom(PerKeyEditor *other) {
    if (other && other != this) setColors(other->keyColors());
}

void PerKeyEditor::restore(const proto::Frame &frame, proto::Brightness brightness) {
    m_colors = m_layout ? keyColorsFromFrame(frame, *m_layout) : keyColorsFromFrame(frame, m_slots);
    setBrightness(static_cast<int>(brightness));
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
