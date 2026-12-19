#include "app/ModelFiles.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

#include <cmath>

#include "core/Models.h"

namespace ccp {

namespace {

// -1 when the value is not a usable number.
int parsePid(const QJsonValue &v) {
    if (v.isDouble()) {
        const double d = v.toDouble();
        // Range first: converting a double that does not fit an int is undefined behaviour (1e300 in a file).
        return (d >= 0 && d <= 0xFFFF && d == std::floor(d)) ? static_cast<int>(d) : -1;
    }
    if (v.isString()) {
        QString t = v.toString().trimmed();
        if (t.startsWith("0x", Qt::CaseInsensitive)) t = t.mid(2);
        bool ok = false;
        const int n = t.toInt(&ok, 16);
        return (ok && !t.isEmpty() && t.size() <= 4) ? n : -1;
    }
    return -1;
}

} // namespace

QString defaultModelFilesDir() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/models";
}

ModelFilesReport loadModelFiles(const QString &dir) {
    ModelFilesReport report;
    std::vector<CustomModelSpec> specs;

    const QDir d(dir);
    const QStringList names = d.exists() ? d.entryList({"*.json"}, QDir::Files, QDir::Name) : QStringList();
    int looked = 0;
    for (const QString &name : names) {
        if (looked++ >= kMaxModelFiles) {
            report.problems << QString("%1: skipped, more than %2 model files").arg(name).arg(kMaxModelFiles);
            continue;
        }
        const QFileInfo info(d.filePath(name));
        if (!info.isFile()) { // a FIFO or device named *.json would block the loader if it were opened
            report.problems << QString("%1: skipped, not a regular file").arg(name);
            continue;
        }
        if (info.size() > kMaxModelFileBytes) {
            report.problems << QString("%1: skipped, larger than %2 bytes").arg(name).arg(kMaxModelFileBytes);
            continue;
        }
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly)) {
            report.problems << QString("%1: skipped, cannot be read").arg(name);
            continue;
        }
        ++report.files;
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(file.read(kMaxModelFileBytes + 1), &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            report.problems << QString("%1: skipped, not a JSON object (%2)").arg(name, err.errorString());
            continue;
        }
        const QJsonObject root = doc.object();
        if (root.value("version").toInt(-1) != 1) {
            report.problems << QString("%1: skipped, \"version\" must be 1").arg(name);
            continue;
        }
        const QJsonValue models = root.value("models");
        if (!models.isArray()) {
            report.problems << QString("%1: skipped, \"models\" must be a list").arg(name);
            continue;
        }
        const QJsonArray list = models.toArray();
        if (list.size() > kMaxModelsPerFile) {
            report.problems << QString("%1: skipped, more than %2 models").arg(name).arg(kMaxModelsPerFile);
            continue;
        }
        for (int i = 0; i < list.size(); ++i) {
            const QJsonObject m = list.at(i).toObject();
            if (!m.value("name").isString()) {
                report.problems << QString("%1: entry %2 skipped, \"name\" must be text").arg(name).arg(i + 1);
                continue;
            }
            const int pid = parsePid(m.value("pid"));
            if (pid < 0) {
                report.problems << QString("%1: entry %2 skipped, \"pid\" must be a number or a hex string").arg(name).arg(i + 1);
                continue;
            }
            specs.push_back({pid, m.value("name").toString().toStdString()});
        }
    }

    for (const std::string &why : setCustomModels(specs))
        report.problems << QString::fromStdString(why);
    report.accepted = 0;
    for (const ModelInfo &m : knownModels())
        if (m.custom) ++report.accepted;
    return report;
}

} // namespace ccp
