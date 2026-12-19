#pragma once

#include <QColor>
#include <QObject>
#include <QVariantList>

#include "app/PerKeyEditor.h"
#include "core/Gradient.h"

namespace ccp {

// QML facing gradient: the stops, the angle and a preview. The preview is a PerKeyEditor of its own
// (`result`), so the gradient tab shows and sends its own picture and never overwrites what was painted
// by hand on the per-key tab. Nothing is sent from here: the controller sends `result` like any other
// per-key picture, one frame per Apply.
class GradientEditor : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList stops READ stops NOTIFY stopsChanged)       // [{position, color}]
    Q_PROPERTY(QVariantList barColors READ barColors NOTIFY stopsChanged) // samples for the gradient bar
    Q_PROPERTY(double angle READ angle WRITE setAngle NOTIFY angleChanged)
    Q_PROPERTY(bool canAdd READ canAdd NOTIFY stopsChanged)
    Q_PROPERTY(bool canRemove READ canRemove NOTIFY stopsChanged)
    Q_PROPERTY(ccp::PerKeyEditor *result READ result CONSTANT)

public:
    explicit GradientEditor(QObject *parent = nullptr);

    QVariantList stops() const;
    QVariantList barColors() const;
    double angle() const { return m_gradient.angle(); }
    bool canAdd() const { return m_gradient.canAdd(); }
    bool canRemove() const { return m_gradient.canRemove(); }
    PerKeyEditor *result() { return &m_result; }

    void setAngle(double degrees);
    void setLayout(const DrawnLayout &layout); // the gradient spans, and colours, only the keys the keyboard has

    Q_INVOKABLE int addStop();            // index of the new stop, or -1 when there are six
    Q_INVOKABLE bool removeStop(int index);
    Q_INVOKABLE void moveStop(int index, double position);
    Q_INVOKABLE void setStopColor(int index, const QColor &color);

signals:
    void stopsChanged();
    void angleChanged();

private:
    DrawnLayout m_layout = fallbackLayout();
    QVariantList m_stopsCache, m_barCache; // rebuilt by recompute()
    void recompute();

    Gradient m_gradient;
    PerKeyEditor m_result;
};

} // namespace ccp
