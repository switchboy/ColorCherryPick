#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QVariantList>

#include "core/PerKeyColors.h"

namespace ccp {

// QML facing editor for per-key colours. It only holds colours and shows them; sending them to
// the keyboard is blocked until the key map has been verified (spike S2), see canApply().
class PerKeyEditor : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList colors READ colors NOTIFY colorsChanged)  // as displayed (brightness applied)
    Q_PROPERTY(int brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged)
    Q_PROPERTY(bool canApply READ canApply CONSTANT)
    Q_PROPERTY(QString applyBlockedReason READ applyBlockedReason CONSTANT)

public:
    explicit PerKeyEditor(QObject *parent = nullptr);

    QVariantList colors() const { return m_display; }
    int brightness() const { return static_cast<int>(m_brightness); }
    bool canApply() const { return false; }
    QString applyBlockedReason() const;

    void setBrightness(int brightness);

    // `index` is a position in the drawing's key list (PreviewAnimator::keys).
    Q_INVOKABLE void paint(int index, const QColor &color);
    Q_INVOKABLE void fill(const QColor &color);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void paintWasd(const QColor &color);
    Q_INVOKABLE void paintArrows(const QColor &color);

signals:
    void colorsChanged();
    void brightnessChanged();

private:
    void refresh();

    KeyColors m_colors;
    proto::Brightness m_brightness = proto::Brightness::High;
    QVariantList m_display;
};

} // namespace ccp
