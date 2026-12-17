#include "app/KeyboardController.h"

#include <QMetaObject>

namespace ccp {

class BackendWorker : public QObject {
    Q_OBJECT
public:
    explicit BackendWorker(KeyboardController::BackendFactory factory)
        : m_factory(std::move(factory)) {}

public slots:
    // Created here so the backend lives and dies on the worker thread.
    void init() { m_backend = m_factory(); }

    void connectDevice() {
        const Status s = m_backend->open();
        emit finished(s.ok(), m_backend->isOpen(), QString::fromStdString(s.message()));
    }

    void applyStatic(const QColor &color, int brightness) {
        Status s = m_backend->open();
        if (s.ok()) {
            const int level = qBound(0, brightness, 4);
            s = m_backend->applyStatic(Rgb{static_cast<std::uint8_t>(color.red()),
                                           static_cast<std::uint8_t>(color.green()),
                                           static_cast<std::uint8_t>(color.blue())},
                                       static_cast<proto::Brightness>(level));
        }
        emit finished(s.ok(), m_backend->isOpen(), QString::fromStdString(s.message()));
    }

    // Re-opens the device node. Sends nothing to the keyboard; a failed open
    // means it is gone, a successful one means it is (back) there.
    void probeDevice() {
        m_backend->close();
        const Status s = m_backend->open();
        emit probed(m_backend->isOpen(), QString::fromStdString(s.message()));
    }

    void shutdown() { m_backend.reset(); }

signals:
    void finished(bool ok, bool connected, const QString &message);
    void probed(bool connected, const QString &message);

private:
    KeyboardController::BackendFactory m_factory;
    std::unique_ptr<KeyboardBackend> m_backend;
};

KeyboardController::KeyboardController(BackendFactory factory, int pollIntervalMs, QObject *parent)
    : QObject(parent), m_worker(new BackendWorker(std::move(factory))) {
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(this, &KeyboardController::requestConnect, m_worker, &BackendWorker::connectDevice);
    connect(this, &KeyboardController::requestApply, m_worker, &BackendWorker::applyStatic);
    connect(this, &KeyboardController::requestProbe, m_worker, &BackendWorker::probeDevice);
    connect(m_worker, &BackendWorker::finished, this, &KeyboardController::onFinished);
    connect(m_worker, &BackendWorker::probed, this, &KeyboardController::onProbed);
    m_thread.start();

    if (pollIntervalMs > 0) {
        m_pollTimer.setInterval(pollIntervalMs);
        connect(&m_pollTimer, &QTimer::timeout, this, &KeyboardController::pollTick);
        m_pollTimer.start();
    }

    QMetaObject::invokeMethod(m_worker, &BackendWorker::init, Qt::QueuedConnection);
    reconnect();
}

KeyboardController::~KeyboardController() {
    // Close the device on its own thread before the thread stops.
    QMetaObject::invokeMethod(m_worker, &BackendWorker::shutdown, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
}

void KeyboardController::setBusy(bool busy) {
    if (m_busy == busy) return;
    m_busy = busy;
    emit busyChanged();
}

void KeyboardController::reconnect() {
    if (m_busy) return;
    setBusy(true);
    emit requestConnect();
}

void KeyboardController::apply(const QColor &color, int brightness) {
    const Pending p{color, brightness};
    if (m_busy) {
        m_pending = p;
        return;
    }
    dispatch(p);
}

void KeyboardController::dispatch(const Pending &p) {
    setBusy(true);
    emit requestApply(p.color, p.brightness);
}

void KeyboardController::updateConnection(bool connected, const QString &error) {
    if (m_connected != connected) {
        m_connected = connected;
        emit connectedChanged();
    }
    if (m_errorText != error) {
        m_errorText = error;
        emit errorTextChanged();
    }
}

// Skipped while the user's own request is in flight. It never touches `busy`,
// so the corner spinner does not flicker every poll.
void KeyboardController::pollTick() {
    if (!m_busy) emit requestProbe();
}

void KeyboardController::onProbed(bool connected, const QString &message) {
    updateConnection(connected, connected ? QString() : message);
}

void KeyboardController::onFinished(bool ok, bool connected, const QString &message) {
    updateConnection(connected, ok ? QString() : message);

    if (m_pending) {
        const Pending p = *m_pending;
        m_pending.reset();
        dispatch(p); // stays busy
        return;
    }
    setBusy(false);
}

} // namespace ccp

#include "KeyboardController.moc"
