#include "app/KeyboardController.h"

#include <QMetaObject>

#include "app/PerKeyEditor.h"
#include "core/Layout.h"
#include "core/ModeInfo.h"
#include "core/Models.h"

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
        if (s.ok()) announceDevice();
        else m_layoutPid = -1;
        emit finished(s.ok(), m_backend->isOpen(), QString::fromStdString(s.message()));
    }

    void applyEffect(const ccp::proto::Effect &effect) {
        if (!m_backend) return fail();
        Status s = m_backend->open();
        if (s.ok()) {
            announceDevice();
            if (refuse()) return;
            s = m_backend->applyEffect(effect);
        }
        emit finished(s.ok(), m_backend->isOpen(), QString::fromStdString(s.message()));
    }

    void applyFrame(const ccp::FrameRequest &request) {
        if (!m_backend) return fail();
        Status s = m_backend->open();
        if (s.ok()) {
            announceDevice();
            if (refuse()) return;
            s = m_backend->applyFrame(request.frame, request.brightness);
        }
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
        if (s.ok()) announceDevice();
        else m_layoutPid = -1; // gone: read the table again when a keyboard comes back
        emit probed(m_backend->isOpen(), QString::fromStdString(s.message()));
    }

    void shutdown() { m_backend.reset(); }

signals:
    void finished(bool ok, bool connected, const QString &message);
    void probed(bool connected, const QString &message);
    void refused(const QString &reason);          // the model is not one we may write to: nothing was sent
    void deviceSeen(int vendorId, int productId);
    void layoutRead(const ccp::DrawnLayout &layout);

private:
    void announceDevice() {
        const auto d = m_backend->device();
        if (!d) return;
        emit deviceSeen(d->vendorId, d->productId);
        readLayoutOnce(*d);
    }
    // Once per connection: ask the keyboard which keys it has (read-only), but only a model we may use at all.
    // Whatever goes wrong, the app keeps working with the full 00c4 drawing.
    void readLayoutOnce(const DeviceInfo &d) {
        if (m_layoutPid == d.productId) return;
        m_layoutPid = d.productId;
        DrawnLayout layout = fallbackLayout();
        if (!writeBlockReason(d.productId)) {
            KeyTable table;
            if (m_backend->readKeyTable(table).ok()) layout = layoutFromKeyTable(table, d.productId);
        }
        emit layoutRead(layout);
    }
    // Lighting is only ever written to supported models, never to a board in service mode.
    bool refuse() {
        const auto d = m_backend->device();
        if (!d) return false; // a backend that cannot tell (an injected opener) is trusted
        const auto why = writeBlockReason(d->productId);
        if (!why) return false;
        emit refused(QString::fromStdString(*why));
        return true;
    }

    static inline const QString kNoBackend = QStringLiteral("No keyboard backend available");
    void fail() { emit finished(false, false, kNoBackend); }

    KeyboardController::BackendFactory m_factory;
    std::unique_ptr<KeyboardBackend> m_backend;
    int m_layoutPid = -1; // product id whose key table was read on this connection
};

KeyboardController::KeyboardController(BackendFactory factory, int pollIntervalMs, QObject *parent)
    : QObject(parent), m_worker(new BackendWorker(std::move(factory))) {
    qRegisterMetaType<ccp::proto::Effect>("ccp::proto::Effect");
    qRegisterMetaType<ccp::FrameRequest>("ccp::FrameRequest");
    qRegisterMetaType<ccp::DrawnLayout>("ccp::DrawnLayout");
    m_worker->moveToThread(&m_thread);
    connect(this, &KeyboardController::requestConnect, m_worker, &BackendWorker::connectDevice);
    connect(this, &KeyboardController::requestApply, m_worker, &BackendWorker::applyEffect);
    connect(this, &KeyboardController::requestApplyFrame, m_worker, &BackendWorker::applyFrame);
    connect(this, &KeyboardController::requestProbe, m_worker, &BackendWorker::probeDevice);
    connect(m_worker, &BackendWorker::finished, this, &KeyboardController::onFinished);
    connect(m_worker, &BackendWorker::probed, this, &KeyboardController::onProbed);
    connect(m_worker, &BackendWorker::refused, this, &KeyboardController::onRefused);
    connect(m_worker, &BackendWorker::deviceSeen, this, &KeyboardController::onDeviceSeen);
    connect(m_worker, &BackendWorker::layoutRead, this, &KeyboardController::onLayoutRead);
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
    const FrameRequest request{result.frame, editor->frameBrightness()};
    if (m_deviceStatus == "not verified" && !m_confirmed.count(m_devicePid)) {
        m_awaitingConfirmation = request; // nothing is sent until the user says yes
        emit confirmationNeeded(m_deviceName);
        return;
    }
    submit(request);
}

void KeyboardController::confirmUnverified() {
    if (!m_awaitingConfirmation) return;
    const FrameRequest request = *m_awaitingConfirmation;
    m_awaitingConfirmation.reset();
    if (m_confirmed.insert(m_devicePid).second) emit modelConfirmed(m_devicePid);
    submit(request);
}

void KeyboardController::declineUnverified() { m_awaitingConfirmation.reset(); }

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

void KeyboardController::clearDevice() {
    m_awaitingConfirmation.reset(); // the question belonged to this connection
    m_devicePid = 0;
    if (m_deviceName.isEmpty() && m_deviceStatus.isEmpty() && m_deviceNote.isEmpty()) return;
    m_deviceName.clear();
    m_deviceStatus.clear();
    m_deviceNote.clear();
    emit deviceChanged();
}

void KeyboardController::onDeviceSeen(int vendorId, int productId) {
    Q_UNUSED(vendorId) // always Cherry: discovery only returns vendor 046a
    if (m_devicePid != productId) m_awaitingConfirmation.reset();
    m_devicePid = productId;
    const DeviceDescription d = describeDevice(static_cast<std::uint16_t>(productId));
    const QString name = QString::fromStdString(d.name), status = QString::fromStdString(d.status),
                  note = QString::fromStdString(d.note);
    if (name == m_deviceName && status == m_deviceStatus && note == m_deviceNote) return;
    m_deviceName = name;
    m_deviceStatus = status;
    m_deviceNote = note;
    emit deviceChanged();
}

void KeyboardController::updateConnection(bool connected, const QString &error, bool sticky) {
    if (m_connected != connected) {
        m_connected = connected;
        emit connectedChanged();
    }
    if (!connected) clearDevice();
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

void KeyboardController::onRefused(const QString &reason) {
    // Nothing was written, so there is nothing to retry: only tell the user why.
    m_inFlight.reset();
    updateConnection(true, reason, true);
    finishRequest();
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
    finishRequest();
}

// The next waiting request goes out, or the controller is idle again.
void KeyboardController::finishRequest() {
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
