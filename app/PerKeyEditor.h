#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QVariantList>

#include <optional>

#include "core/KeySlots.h"
#include "core/Layout.h"
#include "core/PerKeyColors.h"

namespace ccp {

// QML facing editor for per-key colours. It holds the colours and shows them; the controller sends
// them (one frame per Apply). Sending is blocked when a coloured key has no lighting slot.
class PerKeyEditor : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList colors READ colors NOTIFY colorsChanged)  // as displayed (brightness applied)
    Q_PROPERTY(int brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged)
    Q_PROPERTY(bool canApply READ canApply NOTIFY colorsChanged)
    Q_PROPERTY(bool hasPaint READ hasPaint NOTIFY colorsChanged) // any key has a colour
    Q_PROPERTY(QString applyBlockedReason READ applyBlockedReason NOTIFY colorsChanged)

public:
    // `slotMap` defaults to the verified map of the CHERRY MX BOARD 2.0S FL RGB.
    explicit PerKeyEditor(QObject *parent = nullptr);
    explicit PerKeyEditor(SlotMap slotMap, QObject *parent = nullptr);

    QVariantList colors() const { return m_display; }
    int brightness() const { return static_cast<int>(m_brightness); }
    bool canApply() const { return frameResult().unmapped.empty(); }
    QString applyBlockedReason() const;
    bool hasPaint() const { return m_colors.anyLit(); }

    // What would be sent: the 126-slot frame and the brightness.
    FrameResult frameResult() const { return m_layout ? buildFrame(m_colors, *m_layout) : buildFrame(m_colors, m_slots); }
    proto::Brightness frameBrightness() const { return m_brightness; }

    void setBrightness(int brightness);

    // The keys this keyboard has and their slots. Until one is set, the full drawing with the slot map is used.
    // Colours stay where they are (key indices never change); hidden keys are no longer sent.
    void setLayout(const DrawnLayout &layout);

    // `index` is a position in the drawing's key list (PreviewAnimator::keys).
    Q_INVOKABLE void paint(int index, const QColor &color);
    Q_INVOKABLE void fill(const QColor &color);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void paintWasd(const QColor &color);
    Q_INVOKABLE void paintArrows(const QColor &color);

    const KeyColors &keyColors() const { return m_colors; }
    void setColors(const KeyColors &colors);
    // A copy of another editor's colours (brightness is not copied: it belongs to the slider).
    Q_INVOKABLE void copyFrom(ccp::PerKeyEditor *other);

    // Shows a previously sent picture (see StateStore). Brightness is the one that was sent with it.
    void restore(const proto::Frame &frame, proto::Brightness brightness);

signals:
    void colorsChanged();
    void brightnessChanged();

private:
    void refresh();

    KeyColors m_colors;
    SlotMap m_slots;
    std::optional<DrawnLayout> m_layout;
    proto::Brightness m_brightness = proto::Brightness::High;
    QVariantList m_display;
    std::vector<Rgb> m_lastColors;           // what the last announcement was about
    std::optional<proto::Frame> m_restored;  // a restored picture the user has not touched yet: placed again by setLayout
};

} // namespace ccp
