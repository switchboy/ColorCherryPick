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

namespace ccp {

class BackendWorker;

// QML facing controller. Owns a worker thread that runs the blocking backend,
// so the UI never stalls. Colours are only sent when apply() is called.
class KeyboardController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorTextChanged)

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

    // brightness: 0 (off) .. 4 (full). Opens the device first if needed.
    // If a request is already running, the newest one waits and replaces any older waiting one.
    Q_INVOKABLE void apply(const QColor &color, int brightness);
    Q_INVOKABLE void reconnect();

signals:
    void busyChanged();
    void connectedChanged();
    void errorTextChanged();

    // Internal, to the worker thread.
    void requestConnect();
    void requestApply(const QColor &color, int brightness);
    void requestProbe();

private slots:
    void onFinished(bool ok, bool connected, const QString &message);
    void onProbed(bool connected, const QString &message);
    void pollTick();

private:
    struct Pending {
        QColor color;
        int brightness;
    };

    void setBusy(bool busy);
    void updateConnection(bool connected, const QString &error);
    void dispatch(const Pending &p);

    QThread m_thread;
    QTimer m_pollTimer;
    BackendWorker *m_worker = nullptr;
    bool m_busy = false;
    bool m_connected = false;
    QString m_errorText;
    std::optional<Pending> m_pending;
};

} // namespace ccp
