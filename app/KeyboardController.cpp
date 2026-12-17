#include "app/KeyboardController.h"

#include <QMetaObject>

#include "core/ModeInfo.h"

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

    void applyEffect(const ccp::proto::Effect &effect) {
        Status s = m_backend->open();
        if (s.ok()) s = m_backend->applyEffect(effect);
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
    qRegisterMetaType<ccp::proto::Effect>("ccp::proto::Effect");
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(this, &KeyboardController::requestConnect, m_worker, &BackendWorker::connectDevice);
    connect(this, &KeyboardController::requestApply, m_worker, &BackendWorker::applyEffect);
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

namespace {
Rgb toRgb(const QColor &c) {
    return Rgb{static_cast<std::uint8_t>(c.red()), static_cast<std::uint8_t>(c.green()),
               static_cast<std::uint8_t>(c.blue())};
}
} // namespace

void KeyboardController::submit(const proto::Effect &effect) {
    const Pending p{effect};
    if (m_busy) {
        m_pending = p;
        return;
    }
    dispatch(p);
}

void KeyboardController::apply(const QColor &color, int brightness) {
    proto::Effect e;
    e.mode = proto::Mode::Static;
    e.color = toRgb(color);
    e.brightness = static_cast<proto::Brightness>(qBound(0, brightness, 4));
    submit(e);
}

void KeyboardController::applyEffect(int mode, const QColor &color, bool rainbow, int speed,
                                     int brightness) {
    const auto m = static_cast<proto::Mode>(mode);
    if (!modeInfo(m)) {
        if (m_errorText != "Unknown effect mode") {
            m_errorText = "Unknown effect mode";
            emit errorTextChanged();
        }
        return;
    }
    proto::Effect e;
    e.mode = m;
    e.color = toRgb(color);
    e.rainbow = rainbow;
    e.speed = static_cast<proto::Speed>(qBound(0, speed, 4));
    e.brightness = static_cast<proto::Brightness>(qBound(0, brightness, 4));
    submit(e);
}

void KeyboardController::dispatch(const Pending &p) {
    setBusy(true);
    emit requestApply(p.effect);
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
