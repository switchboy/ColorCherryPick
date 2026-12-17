#pragma once

#include <QObject>
#include <QVariantList>

namespace ccp {

// Exposes core/ModeInfo to QML: one map per selectable mode with
// mode (int), name, description, usesColor, supportsRainbow, supportsSpeed, reactive.
class EffectCatalog : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList modes READ modes CONSTANT)

public:
    explicit EffectCatalog(QObject *parent = nullptr);
    QVariantList modes() const { return m_modes; }

private:
    QVariantList m_modes;
};

} // namespace ccp
