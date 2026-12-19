#include "app/ConfirmedModels.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <cmath>

namespace ccp {

std::set<int> loadConfirmedModels(const QString &file) {
    std::set<int> pids;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return pids;
    const QJsonDocument doc = QJsonDocument::fromJson(f.read(64 * 1024));
    if (!doc.isObject()) return pids;
    for (const QJsonValue &v : doc.object().value("pids").toArray()) {
        if (!v.isDouble()) continue;
        const double d = v.toDouble();
        // Range first: converting a double that does not fit an int is undefined behaviour.
        if (d >= 1 && d <= 0xFFFE && d == std::floor(d)) pids.insert(static_cast<int>(d));
    }
    return pids;
}

bool saveConfirmedModels(const QString &file, const std::set<int> &pids) {
    QDir().mkpath(QFileInfo(file).absolutePath());
    QJsonArray list;
    for (int pid : pids) list.append(pid);
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(QJsonObject{{"version", 1}, {"pids", list}}).toJson());
    return f.commit();
}

} // namespace ccp
