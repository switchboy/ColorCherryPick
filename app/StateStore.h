#pragma once

// Remembers what this app last SENT to the keyboard, because the keyboard cannot be read back
// (its replies are identical in every lighting state) and its lighting survives a replug. Written only
// after a successful write; tolerant when reading (a damaged or foreign file is simply ignored).

#include <QString>

#include <optional>

#include "app/KeyboardController.h" // FrameRequest, proto::Effect

namespace ccp {

struct SavedState {
    QString lastKind;                    // "effect" or "perkey"; empty when nothing usable was saved
    std::optional<proto::Effect> effect; // the last whole-keyboard effect
    std::optional<FrameRequest> frame;   // the last per-key picture, by lighting slot
};

class StateStore {
public:
    explicit StateStore(QString path) : m_path(std::move(path)) {}

    const QString &path() const { return m_path; }

    SavedState load() const;
    bool saveEffect(const proto::Effect &effect);
    bool saveFrame(const FrameRequest &frame);

private:
    bool write(const QString &kind, const QString &section, const QJsonObject &data);

    QString m_path;
};

} // namespace ccp
