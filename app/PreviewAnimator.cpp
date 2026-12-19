#include "app/PreviewAnimator.h"

#include <algorithm>
#include <QVariantMap>

#include "core/ModeInfo.h"

namespace ccp {

PreviewAnimator::PreviewAnimator(int intervalMs, int demoDelayMs, int demoGapMs, QObject *parent)
    : QObject(parent), m_demoDelayMs(demoDelayMs), m_demoGapMs(demoGapMs) {
    for (const PreviewKey &k : previewKeys()) {
        QVariantMap map;
        map["x"] = k.x;
        map["y"] = k.y;
        map["w"] = k.w;
        map["h"] = k.h;
        m_keys.append(map);
    }
    m_visibleFlags.assign(previewKeys().size(), true);
    for (std::size_t i = 0; i < previewKeys().size(); ++i) m_visible.append(true);
    m_clock.start();
    m_timer.setInterval(intervalMs);
    connect(&m_timer, &QTimer::timeout, this, &PreviewAnimator::tick);
    m_demoTimer.setSingleShot(true);
    connect(&m_demoTimer, &QTimer::timeout, this, &PreviewAnimator::runDemo);
    tick();
}

QColor PreviewAnimator::color() const {
    return QColor(m_params.color.r, m_params.color.g, m_params.color.b);
}

void PreviewAnimator::setLayout(const DrawnLayout &layout) {
    m_params.bounds = layout.bounds;
    m_visible.clear();
    m_visibleFlags.assign(previewKeys().size(), false);
    for (std::size_t i = 0; i < previewKeys().size(); ++i) {
        m_visibleFlags[i] = layout.isVisible(i);
        m_visible.append(bool(m_visibleFlags[i]));
    }
    m_presses.clear();
    emit layoutChanged();
    tick();
}

void PreviewAnimator::setMode(int mode) {
    const auto m = static_cast<proto::Mode>(mode);
    if (!modeInfo(m) || m_params.mode == m) return;
    m_params.mode = m;
    m_presses.clear();
    emit paramsChanged();
    scheduleDemo(m_demoDelayMs);
    tick();
}

void PreviewAnimator::setColor(const QColor &color) {
    const Rgb c{static_cast<std::uint8_t>(color.red()), static_cast<std::uint8_t>(color.green()),
                static_cast<std::uint8_t>(color.blue())};
    if (m_params.color == c) return;
    m_params.color = c;
    emit paramsChanged();
    scheduleDemo(m_demoDelayMs);
    tick();
}

void PreviewAnimator::setRainbow(bool rainbow) {
    if (m_params.rainbow == rainbow) return;
    m_params.rainbow = rainbow;
    emit paramsChanged();
    scheduleDemo(m_demoDelayMs);
    tick();
}

void PreviewAnimator::setSpeed(int speed) {
    const auto s = static_cast<proto::Speed>(std::clamp(speed, 0, 4));
    if (m_params.speed == s) return;
    m_params.speed = s;
    emit paramsChanged();
    scheduleDemo(m_demoDelayMs);
    tick();
}

void PreviewAnimator::setBrightness(int brightness) {
    const auto b = static_cast<proto::Brightness>(std::clamp(brightness, 0, 4));
    if (m_brightness == b) return;
    m_brightness = b;
    emit paramsChanged();
    scheduleDemo(m_demoDelayMs);
    tick();
}

void PreviewAnimator::setRunning(bool running) {
    if (m_timer.isActive() == running) return;
    if (running) m_timer.start();
    else m_timer.stop();
    emit runningChanged();
    scheduleDemo(m_demoDelayMs); // starts when shown, cancels when hidden
}

bool PreviewAnimator::reactive() const {
    const ModeInfo *info = modeInfo(m_params.mode);
    return info && info->reactive;
}

// Reactive effects only show something when a key is pressed, which is not obvious in a
// preview. So after any change (waiting for it to settle) we press the G key ourselves.
void PreviewAnimator::scheduleDemo(int delayMs) {
    if (!running() || !reactive()) {
        m_demoTimer.stop();
        return;
    }
    m_demoTimer.start(delayMs);
}

void PreviewAnimator::runDemo() {
    if (!running() || !reactive()) return;
    press(static_cast<int>(previewDemoKeyIndex()));
    ++m_demoCount;
    // Replay once this round has finished, for as long as the mode stays reactive.
    const double seconds = previewPressLifetime(m_params.mode, m_params.speed, m_params.bounds);
    m_demoTimer.start(static_cast<int>(seconds * 1000.0) + m_demoGapMs);
}

void PreviewAnimator::press(int index) {
    const auto &keys = previewKeys();
    if (index < 0 || static_cast<std::size_t>(index) >= keys.size()) return;
    if (!m_visibleFlags[static_cast<std::size_t>(index)]) return; // a key this keyboard does not have
    const PreviewKey &k = keys[static_cast<std::size_t>(index)];
    m_presses.push_back({k.x, k.y, now()});
    if (m_presses.size() > 32) m_presses.erase(m_presses.begin());
    tick();
}

void PreviewAnimator::tick() {
    const double t = now();

    const double life = previewPressLifetime(m_params.mode, m_params.speed, m_params.bounds);
    m_presses.erase(std::remove_if(m_presses.begin(), m_presses.end(),
                                   [&](const PreviewPress &p) { return t - p.time > life + 0.5; }),
                    m_presses.end());

    const double factor = previewBrightnessFactor(m_brightness);
    QVariantList colors;
    colors.reserve(m_keys.size());
    for (std::size_t i = 0; i < previewKeys().size(); ++i) {
        const PreviewKey &k = previewKeys()[i];
        const Rgb c = m_visibleFlags[i] ? previewKeyColor(m_params, k, t, m_presses) : Rgb{};
        colors.append(QColor::fromRgbF(c.r / 255.0 * factor, c.g / 255.0 * factor, c.b / 255.0 * factor));
    }
    // A solid colour, or a reactive effect nobody has triggered, looks the same every frame:
    // do not make 109 QML delegates re-evaluate for nothing.
    if (colors == m_colors) return;
    m_colors = colors;
    emit colorsChanged();
}

} // namespace ccp
