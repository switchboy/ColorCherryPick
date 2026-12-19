#include "app/StateStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

#include "core/ModeInfo.h"
#include "core/Rgb.h"

namespace ccp {

namespace {
constexpr qint64 kMaxStateBytes = 1 << 20; // 1 MB

constexpr int kVersion = 1;

QString hex(Rgb c) { return QString::fromStdString(toHexColor(c)); }

std::optional<Rgb> color(const QJsonValue &v) {
    if (!v.isString()) return std::nullopt;
    return parseHexColor(v.toString().toStdString());
}

proto::Brightness brightness(const QJsonValue &v, proto::Brightness fallback) {
    if (!v.isDouble()) return fallback;
    return static_cast<proto::Brightness>(std::clamp(v.toInt(), 0, 4));
}

QJsonObject readObject(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    if (f.size() > kMaxStateBytes) return {}; // a state file is a few KB: anything bigger is not ours
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.read(kMaxStateBytes), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return {};
    const QJsonObject obj = doc.object();
    return obj.value("version").toInt(-1) == kVersion ? obj : QJsonObject{};
}

} // namespace

SavedState StateStore::load() const {
    SavedState state;
    const QJsonObject root = readObject(m_path);

    const QJsonObject e = root.value("effect").toObject();
    if (!e.isEmpty()) {
        proto::Effect effect;
        const auto mode = static_cast<proto::Mode>(e.value("mode").toInt(-1));
        const auto c = color(e.value("color"));
        if (modeInfo(mode) && c) { // an unknown mode (or Custom) is not an effect we can show
            effect.mode = mode;
            effect.color = *c;
            effect.rainbow = e.value("rainbow").toBool(false);
            effect.speed = static_cast<proto::Speed>(std::clamp(e.value("speed").toInt(2), 0, 4));
            effect.brightness = brightness(e.value("brightness"), proto::Brightness::Medium);
            state.effect = effect;
        }
    }

    const QJsonObject k = root.value("perKey").toObject();
    if (!k.isEmpty()) {
        FrameRequest request;
        request.brightness = brightness(k.value("brightness"), proto::Brightness::High);
        const QJsonObject litSlots = k.value("slots").toObject(); // not named "slots": a Qt keyword macro
        int accepted = 0;
        for (auto it = litSlots.begin(); it != litSlots.end(); ++it) {
            bool ok = false;
            const int slot = it.key().toInt(&ok);
            const auto c = color(it.value());
            if (!ok || slot < 0 || slot >= static_cast<int>(proto::kKeySlots) || !c) continue;
            request.frame[static_cast<std::size_t>(slot)] = *c;
            ++accepted;
        }
        // An empty slot list is a real picture (everything dark, applied on purpose). A list whose every entry was
        // rejected is damage: it must not turn into an all-dark picture the app would start on.
        if (litSlots.isEmpty() || accepted > 0) state.frame = request;
    }

    // Only name a kind we actually have data for.
    const QString kind = root.value("lastKind").toString();
    if (kind == "effect" && state.effect) state.lastKind = kind;
    else if (kind == "perkey" && state.frame) state.lastKind = kind;
    else if (state.frame) state.lastKind = "perkey";
    else if (state.effect) state.lastKind = "effect";
    return state;
}

bool StateStore::write(const QString &kind, const QString &section, const QJsonObject &data) {
    QJsonObject root = readObject(m_path); // keep the other half of the state
    root["version"] = kVersion;
    root["lastKind"] = kind;
    root[section] = data;

    if (!QDir().mkpath(QFileInfo(m_path).absolutePath())) return false;
    QSaveFile file(m_path); // written to a temporary file and renamed: never a half-written state
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return file.commit();
}

bool StateStore::saveEffect(const proto::Effect &effect) {
    QJsonObject e;
    e["mode"] = static_cast<int>(effect.mode);
    e["color"] = hex(effect.color);
    e["rainbow"] = effect.rainbow;
    e["speed"] = static_cast<int>(effect.speed);
    e["brightness"] = static_cast<int>(effect.brightness);
    return write("effect", "effect", e);
}

bool StateStore::saveFrame(const FrameRequest &request) {
    QJsonObject litSlots; // only the lit slots, to keep the file short
    for (std::size_t i = 0; i < request.frame.size(); ++i)
        if (!(request.frame[i] == Rgb{})) litSlots[QString::number(i)] = hex(request.frame[i]);
    QJsonObject k;
    k["brightness"] = static_cast<int>(request.brightness);
    k["slots"] = litSlots;
    return write("perkey", "perKey", k);
}

} // namespace ccp
