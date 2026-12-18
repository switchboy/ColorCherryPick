#include "app/KeyboardController.h"

#include <QMetaObject>

#include "app/PerKeyEditor.h"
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
        if (!m_backend) return fail();
        const Status s = m_backend->open();
        emit finished(s.ok(), m_backend->isOpen(), QString::fromStdString(s.message()));
    }

    void applyEffect(const ccp::proto::Effect &effect) {
        if (!m_backend) return fail();
        Status s = m_backend->open();
        if (s.ok()) s = m_backend->applyEffect(effect);
        emit finished(s.ok(), m_backend->isOpen(), QString::fromStdString(s.message()));
    }

    void applyFrame(const ccp::FrameRequest &request) {
        if (!m_backend) return fail();
        Status s = m_backend->open();
        if (s.ok()) s = m_backend->applyFrame(request.frame, request.brightness);
        emit finished(s.ok(), m_backend->isOpen(), QString::fromStdString(s.message()));
    }

    // Re-opens the device node. Sends nothing to the keyboard; a failed open
    // means it is gone, a successful one means it is (back) there.
    void probeDevice() {
        if (!m_backend) {
            emit probed(false, kNoBackend);
            return;
        }
        m_backend->close();
        const Status s = m_backend->open();
        emit probed(m_backend->isOpen(), QString::fromStdString(s.message()));
    }

    void shutdown() { m_backend.reset(); }

signals:
    void finished(bool ok, bool connected, const QString &message);
    void probed(bool connected, const QString &message);

private:
    static inline const QString kNoBackend = QStringLiteral("No keyboard backend available");
    void fail() { emit finished(false, false, kNoBackend); }

    KeyboardController::BackendFactory m_factory;
    std::unique_ptr<KeyboardBackend> m_backend;
};

KeyboardController::KeyboardController(BackendFactory factory, int pollIntervalMs, QObject *parent)
    : QObject(parent), m_worker(new BackendWorker(std::move(factory))) {
    qRegisterMetaType<ccp::proto::Effect>("ccp::proto::Effect");
    qRegisterMetaType<ccp::FrameRequest>("ccp::FrameRequest");
    m_worker->moveToThread(&m_thread);
    connect(this, &KeyboardController::requestConnect, m_worker, &BackendWorker::connectDevice);
    connect(this, &KeyboardController::requestApply, m_worker, &BackendWorker::applyEffect);
    connect(this, &KeyboardController::requestApplyFrame, m_worker, &BackendWorker::applyFrame);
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
    // The thread has stopped, so the worker is deleted here, in a clear order, rather than by a
    // deleteLater() that races with the thread winding down. Its backend is already gone.
    delete m_worker;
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

void KeyboardController::refreshProblem() {
    if (problem() == m_lastProblem) return;
    m_lastProblem = problem();
    emit problemChanged();
}

void KeyboardController::submit(const Request &request) {
    const Pending p{request};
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
        setError("Unknown effect mode", true);
        refreshProblem();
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

void KeyboardController::applyPerKey(PerKeyEditor *editor) {
    if (!editor) return;
    const FrameResult result = editor->frameResult();
    if (!result.unmapped.empty()) {
        setError(editor->applyBlockedReason(), true);
        refreshProblem();
        return;
    }
    submit(FrameRequest{result.frame, editor->frameBrightness()});
}

void KeyboardController::setLastFailed(const std::optional<Request> &request) {
    const bool before = canRetry();
    m_lastFailed = request;
    if (before != canRetry()) emit canRetryChanged();
}

void KeyboardController::retry() {
    if (m_lastFailed) submit(*m_lastFailed);
}

void KeyboardController::dispatch(const Pending &p) {
    m_inFlight = p.request;
    setBusy(true);
    if (const auto *effect = std::get_if<proto::Effect>(&p.request)) emit requestApply(*effect);
    else emit requestApplyFrame(std::get<FrameRequest>(p.request));
}

void KeyboardController::setError(const QString &error, bool sticky) {
    m_errorSticky = sticky && !error.isEmpty();
    if (m_errorText != error) {
        m_errorText = error;
        emit errorTextChanged();
    }
}

void KeyboardController::updateConnection(bool connected, const QString &error, bool sticky) {
    if (m_connected != connected) {
        m_connected = connected;
        emit connectedChanged();
    }
    setError(error, sticky);
    if (problem() != m_lastProblem) {
        m_lastProblem = problem();
        emit problemChanged();
    }
}

// Skipped while the user's own request is in flight. It never touches `busy`,
// so the corner spinner does not flicker every poll.
void KeyboardController::pollTick() {
    if (!m_busy) emit requestProbe();
}

void KeyboardController::onProbed(bool connected, const QString &message) {
    // A working keyboard clears connection problems, but not the report of an action that
    // failed while the keyboard stayed connected: that stays until the next action.
    if (connected && m_errorSticky) return;
    updateConnection(connected, connected ? QString() : message, false);
}

void KeyboardController::onFinished(bool ok, bool connected, const QString &message) {
    // A finished write either succeeded (nothing to retry) or failed (remember it, so Retry
    // can send exactly the same thing). A plain Reconnect has no effect attached.
    if (m_inFlight) {
        setLastFailed(ok ? std::nullopt : m_inFlight);
        if (ok) {
            if (const auto *effect = std::get_if<proto::Effect>(&*m_inFlight)) emit effectApplied(*effect);
            else emit frameApplied(std::get<FrameRequest>(*m_inFlight));
        }
    }
    m_inFlight.reset();
    updateConnection(connected, ok ? QString() : message, !ok && connected);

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
