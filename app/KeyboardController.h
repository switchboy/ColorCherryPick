#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QThread>
#include <QTimer>

#include <functional>
#include <memory>
#include <optional>

#include "backend/KeyboardBackend.h"
#include "core/Protocol.h"

Q_DECLARE_METATYPE(ccp::proto::Effect)

namespace ccp {

class BackendWorker;

// QML facing controller. Owns a worker thread that runs the blocking backend,
// so the UI never stalls. Colours are only sent when apply() is called.
class KeyboardController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorTextChanged)
    // True when the user should see a message: not connected, or the last action failed.
    Q_PROPERTY(bool problem READ problem NOTIFY problemChanged)
    // True when the last Apply failed and can be sent again with the same settings.
    Q_PROPERTY(bool canRetry READ canRetry NOTIFY canRetryChanged)

public:
    using BackendFactory = std::function<std::unique_ptr<KeyboardBackend>()>;

    // Every pollIntervalMs (0 = never) the controller re-checks that the keyboard
    // is reachable, so unplugging and replugging is noticed without user action.
    explicit KeyboardController(BackendFactory factory, int pollIntervalMs = 30000,
                                QObject *parent = nullptr);
    ~KeyboardController() override;

    bool busy() const { return m_busy; }
    bool connected() const { return m_connected; }
    QString errorText() const { return m_errorText; }
    bool problem() const { return !m_connected || !m_errorText.isEmpty(); }
    bool canRetry() const { return m_lastFailed.has_value(); }

    // Static colour; brightness 0 (off) .. 4 (full). Opens the device first if needed.
    // If a request is already running, the newest one waits and replaces any older waiting one.
    Q_INVOKABLE void apply(const QColor &color, int brightness);

    // Any selectable firmware mode (see core/ModeInfo.h). mode is a proto::Mode value,
    // speed and brightness are 0..4 and clamped. Unknown modes set errorText and send nothing.
    Q_INVOKABLE void applyEffect(int mode, const QColor &color, bool rainbow, int speed,
                                 int brightness);
    Q_INVOKABLE void reconnect();
    // Sends the last failed Apply again (opening the device first if needed). No-op if none.
    Q_INVOKABLE void retry();

signals:
    void busyChanged();
    void connectedChanged();
    void errorTextChanged();
    void problemChanged();
    void canRetryChanged();

    // Internal, to the worker thread.
    void requestConnect();
    void requestApply(const ccp::proto::Effect &effect);
    void requestProbe();

private slots:
    void onFinished(bool ok, bool connected, const QString &message);
    void onProbed(bool connected, const QString &message);
    void pollTick();

private:
    struct Pending {
        proto::Effect effect;
    };

    void submit(const proto::Effect &effect);
    void setBusy(bool busy);
    // `sticky` errors (the last action failed while the keyboard stayed connected) are not
    // cleared by a successful background probe, only by the next action.
    void updateConnection(bool connected, const QString &error, bool sticky);
    void setError(const QString &error, bool sticky);
    void dispatch(const Pending &p);

    QThread m_thread;
    QTimer m_pollTimer;
    BackendWorker *m_worker = nullptr;
    bool m_busy = false;
    bool m_connected = false;
    bool m_errorSticky = false;
    bool m_lastProblem = true;
    QString m_errorText;
    std::optional<Pending> m_pending;
    std::optional<proto::Effect> m_inFlight;   // what the worker is writing right now
    std::optional<proto::Effect> m_lastFailed; // kept so Retry can replay it
    void setLastFailed(const std::optional<proto::Effect> &effect);
};

} // namespace ccp
