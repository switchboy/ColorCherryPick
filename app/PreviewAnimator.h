#pragma once

#include <QColor>
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QVariantList>

#include <vector>

#include "core/Layout.h"
#include "core/PreviewAnimation.h"

namespace ccp {

// Drives the animated keyboard preview. Colours come from core/PreviewAnimation;
// this class only owns the clock, the simulated key presses and the QML properties.
// Presses come from mouse clicks on the preview, never from the real keyboard.
class PreviewAnimator : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList keys READ keys CONSTANT)           // [{x, y, w, h}] in key units
    Q_PROPERTY(QVariantList colors READ colors NOTIFY colorsChanged)
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY paramsChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY paramsChanged)
    Q_PROPERTY(bool rainbow READ rainbow WRITE setRainbow NOTIFY paramsChanged)
    Q_PROPERTY(int speed READ speed WRITE setSpeed NOTIFY paramsChanged)
    Q_PROPERTY(int brightness READ brightness WRITE setBrightness NOTIFY paramsChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(double width READ width NOTIFY layoutChanged)   // the box around the visible keys
    Q_PROPERTY(double height READ height NOTIFY layoutChanged)
    Q_PROPERTY(double offsetX READ offsetX NOTIFY layoutChanged)
    Q_PROPERTY(double offsetY READ offsetY NOTIFY layoutChanged)
    Q_PROPERTY(QVariantList visibleKeys READ visibleKeys NOTIFY layoutChanged) // one bool per key

public:
    // intervalMs: animation frame period. demoDelayMs: quiet time after a change before the
    // automatic demo press. demoGapMs: pause between one demo finishing and the next.
    explicit PreviewAnimator(int intervalMs = 33, int demoDelayMs = 250, int demoGapMs = 1000,
                             QObject *parent = nullptr);

    QVariantList keys() const { return m_keys; }
    QVariantList colors() const { return m_colors; }
    int mode() const { return static_cast<int>(m_params.mode); }
    QColor color() const;
    bool rainbow() const { return m_params.rainbow; }
    int speed() const { return static_cast<int>(m_params.speed); }
    int brightness() const { return static_cast<int>(m_brightness); }
    bool running() const { return m_timer.isActive(); }
    double width() const { return m_params.bounds.width(); }
    double height() const { return m_params.bounds.height(); }
    double offsetX() const { return m_params.bounds.minX; }
    double offsetY() const { return m_params.bounds.minY; }
    QVariantList visibleKeys() const { return m_visible; }
    // Which keys exist on the connected keyboard: hidden ones are not drawn and the effects fit the visible box.
    void setLayout(const DrawnLayout &layout);
    int demoCount() const { return m_demoCount; } // automatic presses so far (for tests)

    void setMode(int mode);
    void setColor(const QColor &color);
    void setRainbow(bool rainbow);
    void setSpeed(int speed);
    void setBrightness(int brightness);
    void setRunning(bool running);

    // Simulates a key press on preview key `index` (a mouse click).
    Q_INVOKABLE void press(int index);

    // Computes one frame at the current clock time (also called by the timer).
    Q_INVOKABLE void tick();

signals:
    void colorsChanged();
    void paramsChanged();
    void runningChanged();
    void layoutChanged();

private:
    void scheduleDemo(int delayMs);
    void runDemo();
    bool reactive() const;
    double now() const { return m_clock.nsecsElapsed() / 1e9; }

    QTimer m_timer;
    QTimer m_demoTimer;
    int m_demoDelayMs;
    int m_demoGapMs;
    int m_demoCount = 0;
    QElapsedTimer m_clock;
    QVariantList m_keys;
    QVariantList m_colors;
    QVariantList m_visible;
    std::vector<bool> m_visibleFlags;
    PreviewParams m_params;
    proto::Brightness m_brightness = proto::Brightness::Medium;
    std::vector<PreviewPress> m_presses;
};

} // namespace ccp
