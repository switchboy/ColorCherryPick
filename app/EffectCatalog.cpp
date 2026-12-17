#include "app/EffectCatalog.h"

#include <QString>
#include <QVariantMap>

#include "core/ModeInfo.h"

namespace ccp {

EffectCatalog::EffectCatalog(QObject *parent) : QObject(parent) {
    for (const ModeInfo &m : selectableModes()) {
        QVariantMap map;
        map["mode"] = static_cast<int>(m.mode);
        map["name"] = QString::fromUtf8(m.name);
        map["description"] = QString::fromUtf8(m.description);
        map["usesColor"] = m.usesColor;
        map["supportsRainbow"] = m.supportsRainbow;
        map["supportsSpeed"] = m.supportsSpeed;
        map["reactive"] = m.reactive;
        m_modes.append(map);
    }
}

} // namespace ccp
