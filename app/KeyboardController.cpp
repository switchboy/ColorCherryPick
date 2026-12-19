#include "app/KeyboardController.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QFile>
#include <QGuiApplication>
#include <QMetaObject>
#include <QSysInfo>
#include <QThread>

#include "app/PerKeyEditor.h"
#include "core/Layout.h"
#include "core/ModeInfo.h"
#include "backend/UsbInfo.h"
#include "core/Models.h"

namespace ccp {

class BackendWorker : public QObject {
    Q_OBJECT
public:
    explicit BackendWorker(KeyboardController::BackendFactory factory)
        : m_factory(std::move(factory)) {}

public slots:
    // Models the user confirmed (earlier runs, or just now). Only this thread reads the set.
    void confirmModels(const QList<int> &pids) {
        for (int pid : pids) m_confirmed.insert(pid);
    }

    // Created here so the backend lives and dies on the worker thread.
    void init() { m_backend = m_factory(); }

    void connectDevice() {
        if (!m_backend) return fail();
        const Status s = m_backend->open();
        if (s.ok()) announceDevice();
        else { m_layoutPid = -1; m_tableOk = false; }
        listDevices();
        emit finished(s.ok(), m_backend->isOpen(), QString::fromStdString(s.message()), static_cast<int>(s.code()));
    }

    // The user chose a keyboard: start over with that one. Everything learned about the previous connection is dropped.
    void selectDevice(const QString &port) {
        if (!m_backend) return fail();
        m_backend->close();
        m_backend->selectDevice(port.toStdString());
        m_layoutPid = -1;
        m_tableOk = false;
        connectDevice();
    }

    void applyEffect(const ccp::proto::Effect &effect) {
        if (!m_backend) return fail();
        Status s = m_backend->open();
        if (s.ok()) {
            announceDevice();
            if (refuse()) return;
            s = closeIfFailed(m_backend->applyEffect(effect));
        }
        emit finished(s.ok(), m_backend->isOpen(), QString::fromStdString(s.message()), static_cast<int>(s.code()));
    }

    void applyFrame(const ccp::FrameRequest &request) {
        if (!m_backend) return fail();
        Status s = Status::success();
        if (frameAttempt(request, s) == Attempt::Held) return; // refused or waiting for a yes: already reported

        // A per-key picture that failed after its data had started may leave the keyboard showing a mix of the old and the
        // new picture. While the keyboard is still there it is written again (the gate runs again every time, so a keyboard
        // that was swapped meanwhile is judged on its own); if it keeps failing the lights are switched off, so no mix stays.
        int retries = 0;
        while (!s.ok() && s.code() == ErrorCode::PartialFrame && retries < kMaxFrameRetries) {
            ++retries;
            QThread::msleep(kRetryPauseMs); // let the device settle after the failed connection
            if (!m_backend->open().ok()) {
                s = Status::failure(ErrorCode::DeviceNotFound,
                                    "The keyboard was disconnected while its picture was being written, so it may show a mix of "
                                    "two pictures. Reconnect it and apply again.");
                break;
            }
            if (frameAttempt(request, s) == Attempt::Held) return;
        }
        if (!s.ok() && s.code() == ErrorCode::PartialFrame) s = switchLightsOff(retries, s);
        emit finished(s.ok(), m_backend->isOpen(), QString::fromStdString(s.message()), static_cast<int>(s.code()));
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
        else { m_layoutPid = -1; m_tableOk = false; } // gone: read the table again when a keyboard comes back
        listDevices();
        emit probed(m_backend->isOpen(), QString::fromStdString(s.message()));
    }

    // The user's explicit, risky choice (KeyboardBackend::setLooseEcho). Takes effect with the next packet.
    void setLooseEcho(bool loose) {
        if (m_backend) m_backend->setLooseEcho(loose);
    }

    void shutdown() { m_backend.reset(); }

signals:
    void finished(bool ok, bool connected, const QString &message, int errorCode);
    void probed(bool connected, const QString &message);
    void refused(const QString &reason);          // the model is not one we may write to: nothing was sent
    void deviceSeen(int vendorId, int productId);
    void layoutRead(const ccp::DrawnLayout &layout, const QString &note);
    void devicesSeen(const QVariantList &devices);
    // A per-key picture for a model that has not been confirmed: held back, nothing written.
    void confirmationRequested(int productId, const QString &modelName, const ccp::FrameRequest &request);

private:
    // Which keyboards are there right now (read-only discovery): the UI offers a choice when there are several.
    void listDevices() {
        QVariantList list;
        for (const DeviceInfo &d : m_backend->availableDevices()) {
            QVariantMap m;
            m["name"] = QString::fromStdString(describeDevice(d.productId).name);
            m["port"] = QString::fromStdString(d.port);
            m["pid"] = d.productId;
            list.append(m);
        }
        emit devicesSeen(list);
    }

    // THE RULE FOR FAILURES (backend/KeyboardBackend.h): a backend never closes itself, so after any failed call it is closed
    // here. The next attempt starts from a fresh open.
    Status closeIfFailed(Status s) {
        if (s.ok()) return s;
        m_backend->close();
        // A protocol error means the device DID answer, only wrongly: it is still there, so the next attempt gets a fresh
        // connection right away and the UI keeps showing it as connected. After an I/O error or a timeout it stays closed
        // (not connected) until the poll or the next attempt opens it again.
        if (s.code() == ErrorCode::ProtocolError) m_backend->open();
        return s;
    }

    enum class Attempt { Wrote, Held }; // Held: nothing was written (refused, or waiting for the user's yes); already signalled

    // One try at writing a per-key picture: open, identify, gate, write. `s` is the result of the write when Wrote.
    Attempt frameAttempt(const ccp::FrameRequest &request, Status &s) {
        s = m_backend->open();
        if (!s.ok()) return Attempt::Wrote;
        announceDevice();
        if (refuse()) return Attempt::Held;
        // refuse() passed, so the device is known here.
        const int pid = m_backend->device()->productId;
        // A per-key picture is placed by the keyboard's own key table. Only the 00c4's slots were confirmed by eye
        // without it; for any other board whose table could not be read, writing 00c4 slots would be a guess.
        if (!m_tableOk && pid != kVerifiedSlotsPid) {
            emit refused(QStringLiteral("This keyboard's key table could not be read, so per-key colours are not "
                                        "available for it (the keyboard's own effects still work)."));
            return Attempt::Held;
        }
        if (needsConfirmation(static_cast<std::uint16_t>(pid)) && !m_confirmed.count(pid)) {
            emit confirmationRequested(pid, QString::fromStdString(describeDevice(static_cast<std::uint16_t>(pid)).name), request);
            return Attempt::Held; // nothing was written
        }
        s = closeIfFailed(m_backend->applyFrame(request.frame, request.brightness));
        return Attempt::Wrote;
    }

    // The picture could not be written completely: switch every light off with an ordinary effect (static, black,
    // brightness off: a 4 packet transaction that cannot half-write) so the keyboard does not keep a mix of two pictures.
    Status switchLightsOff(int retries, const Status &failure) {
        proto::Effect off;
        off.mode = proto::Mode::Static;
        off.brightness = proto::Brightness::Off;
        const QString why = QString::fromStdString(failure.message());
        const QString tried = QObject::tr("Writing the per-key picture failed %1 times (%2).").arg(retries + 1).arg(why);
        if (m_backend->open().ok() && closeIfFailed(m_backend->applyEffect(off)).ok())
            return Status::failure(ErrorCode::PartialFrame,
                                   (tried + QObject::tr(" The keyboard's lights were switched off so that it does not show a mix of two "
                                                       "pictures. Press Apply to try again.")).toStdString());
        return Status::failure(ErrorCode::PartialFrame,
                               (tried + QObject::tr(" The keyboard could not be switched off either: it may show a mix of two pictures. "
                                                   "Reconnect it and apply again.")).toStdString());
    }

    void announceDevice() {
        const auto d = m_backend->device();
        if (!d) return;
        emit deviceSeen(d->vendorId, d->productId);
        readLayoutOnce(*d);
    }
    // Once per connection: ask the keyboard which keys it has (read-only), but only a model we may use at all.
    // Whatever goes wrong, the app keeps working with the full 00c4 drawing.
    // For a model whose table we know what to expect of (the 00c4: the slot map confirmed on hardware), a table that does
    // not match it is odd. A bit that flipped on the way is far more likely than a keyboard that describes itself
    // differently, so an odd or failed first read is not believed on its own: the table is read up to three times in all
    // and the first one that comes up twice is taken as the truth (even if it is the odd one: then the keyboard says so).
    // Three different answers means the table cannot be trusted. A first read that looks normal is taken at once.
    static bool looksOdd(int pid, const KeyTable &table) {
        if (pid != kVerifiedSlotsPid) return false; // no reference for any other model
        // The table also lists keys we do not draw, so it is not compared whole: every key of the confirmed map must be
        // in the table, in the slot the map says.
        const SlotMap fromTable = slotMapFromKeyTable(table);
        for (const auto &[usage, slot] : slotMap00c4()) {
            const auto it = fromTable.find(usage);
            if (it == fromTable.end() || it->second != slot) return true;
        }
        return false;
    }
    bool readTrustedTable(int pid, KeyTable &out, QString &note) {
        constexpr int kMaxReads = 3;
        std::vector<KeyTable> seen; // successful reads so far
        for (int i = 0; i < kMaxReads; ++i) {
            KeyTable table;
            if (!closeIfFailed(m_backend->readKeyTable(table)).ok()) {
                if (!m_backend->open().ok()) {
                    note = QObject::tr("the keyboard went away while it was being read");
                    return false; // closed after the failure: reopen for the next read, or give up
                }
                continue;
            }
            if (i == 0 && !looksOdd(pid, table)) {
                out = table;
                note = QObject::tr("read once, accepted");
                return true;
            }
            for (const KeyTable &earlier : seen)
                if (earlier == table) {
                    out = table;
                    note = QObject::tr("first read failed or looked odd; read %1 times, two reads agreed").arg(i + 1);
                    return true;
                }
            seen.push_back(table);
        }
        note = QObject::tr("unreadable: three reads did not give two equal tables (the full drawing is used)");
        return false;
    }

    void readLayoutOnce(const DeviceInfo &d) {
        if (m_layoutPid == d.productId) return;
        m_layoutPid = d.productId;
        DrawnLayout layout = fallbackLayout();
        QString note = QObject::tr("not read (this model is not driven by the app)");
        if (!writeBlockReason(d.productId)) {
            KeyTable table;
            if (readTrustedTable(d.productId, table, note)) layout = layoutFromKeyTable(table, d.productId);
        }
        m_tableOk = layout.fromKeyboard;
        emit layoutRead(layout, note);
    }
    // Lighting is only ever written to supported models, never to a board in service mode.
    bool refuse() {
        const auto d = m_backend->device();
        if (!d) { // fail closed: a device that cannot be identified is never written to
            emit refused(QStringLiteral("The keyboard could not be identified, so nothing was written."));
            return true;
        }
        const auto why = writeBlockReason(d->productId);
        if (!why) return false;
        emit refused(QString::fromStdString(*why));
        return true;
    }

    static inline const QString kNoBackend = QStringLiteral("No keyboard backend available");
    void fail() { emit finished(false, false, kNoBackend, static_cast<int>(ErrorCode::NotConnected)); }

    KeyboardController::BackendFactory m_factory;
    std::unique_ptr<KeyboardBackend> m_backend;
    int m_layoutPid = -1; // product id whose key table was read on this connection
    bool m_tableOk = false; // that table was read and is usable
    static constexpr int kVerifiedSlotsPid = 0x00C4; // the one model whose slot map was confirmed on hardware
    static constexpr int kMaxFrameRetries = 3;       // writes of a half written picture, after the first try
    static constexpr int kRetryPauseMs = 150;
    std::set<int> m_confirmed; // models whose per-key question was answered yes
};

KeyboardController::KeyboardController(BackendFactory factory, int pollIntervalMs, QObject *parent)
    : QObject(parent), m_worker(new BackendWorker(std::move(factory))) {
    qRegisterMetaType<ccp::proto::Effect>("ccp::proto::Effect");
    qRegisterMetaType<ccp::FrameRequest>("ccp::FrameRequest");
    qRegisterMetaType<ccp::DrawnLayout>("ccp::DrawnLayout");
    qRegisterMetaType<QList<int>>("QList<int>");
    qRegisterMetaType<QVariantList>("QVariantList");
    m_worker->moveToThread(&m_thread);
    connect(this, &KeyboardController::requestConnect, m_worker, &BackendWorker::connectDevice);
    connect(this, &KeyboardController::requestApply, m_worker, &BackendWorker::applyEffect);
    connect(this, &KeyboardController::requestApplyFrame, m_worker, &BackendWorker::applyFrame);
    connect(this, &KeyboardController::requestProbe, m_worker, &BackendWorker::probeDevice);
    connect(this, &KeyboardController::requestSelectDevice, m_worker, &BackendWorker::selectDevice);
    connect(this, &KeyboardController::requestLooseEcho, m_worker, &BackendWorker::setLooseEcho);
    connect(m_worker, &BackendWorker::devicesSeen, this, &KeyboardController::onDevicesSeen);
    connect(this, &KeyboardController::requestConfirmModels, m_worker, &BackendWorker::confirmModels);
    connect(m_worker, &BackendWorker::confirmationRequested, this, &KeyboardController::onConfirmationRequested);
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
    m_lastAction = QObject::tr("reconnect");
    setBusy(true);
    emit requestConnect();
}

void KeyboardController::selectDevice(const QString &port) {
    if (m_busy) return;
    m_lastAction = QObject::tr("choose another keyboard");
    m_selectedPort = port;
    cancelConfirmation();       // the question belonged to the other keyboard
    setLastFailed(std::nullopt); // and so did a failed picture
    m_lastSeenPid = 0;
    setBusy(true);
    emit devicesChanged();
    emit requestSelectDevice(port);
}

void KeyboardController::onDevicesSeen(const QVariantList &devices) {
    // With several keyboards the label carries the port, so two of one model can be told apart.
    QVariantList list;
    for (const QVariant &v : devices) {
        QVariantMap m = v.toMap();
        m["label"] = devices.size() > 1 ? QString("%1 (%2)").arg(m.value("name").toString(), m.value("port").toString())
                                        : m.value("name").toString();
        list.append(m);
    }
    if (list == m_devices) return;
    m_devices = list;
    emit devicesChanged();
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

static QString describe(const std::variant<proto::Effect, FrameRequest> &request) {
    if (const auto *effect = std::get_if<proto::Effect>(&request)) {
        const ModeInfo *info = modeInfo(effect->mode);
        return QObject::tr("apply the effect \"%1\"").arg(info ? QString::fromUtf8(info->name) : QObject::tr("(unknown)"));
    }
    const auto &frame = std::get<FrameRequest>(request);
    int lit = 0;
    for (const Rgb &c : frame.frame) lit += (c == Rgb{}) ? 0 : 1;
    return QObject::tr("apply a per-key picture (%1 keys coloured)").arg(lit);
}

void KeyboardController::submit(const Request &request) {
    m_lastAction = describe(request);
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
    // The worker decides whether this model must be confirmed first (see confirmationNeeded).
    submit(FrameRequest{result.frame, editor->frameBrightness()});
}

void KeyboardController::setConfirmedModels(const std::set<int> &pids) {
    emit requestConfirmModels(QList<int>(pids.begin(), pids.end()));
}

void KeyboardController::onConfirmationRequested(int productId, const QString &modelName, const FrameRequest &request) {
    // Nothing was written. Keep the picture until the user answers; the device is fine, so this is not an error.
    m_inFlight.reset();
    m_awaitingConfirmation = request;
    m_awaitingPid = productId;
    updateConnection(true, QString(), false);
    emit confirmationNeeded(modelName);
    finishRequest();
}

void KeyboardController::confirmUnverified() {
    if (!m_awaitingConfirmation) return;
    const FrameRequest request = *m_awaitingConfirmation;
    const int pid = m_awaitingPid;
    m_awaitingConfirmation.reset();
    emit requestConfirmModels(QList<int>{pid}); // queued before the picture, so the worker knows by then
    emit modelConfirmed(pid);
    submit(request);
}

void KeyboardController::declineUnverified() { m_awaitingConfirmation.reset(); }

void KeyboardController::cancelConfirmation() {
    if (!m_awaitingConfirmation) return;
    m_awaitingConfirmation.reset();
    emit confirmationCancelled();
}

void KeyboardController::setLastFailed(const std::optional<Request> &request) {
    const bool before = canRetry();
    const bool looseBefore = canTryLoose();
    m_lastFailed = request;
    if (before != canRetry()) emit canRetryChanged();
    if (looseBefore != canTryLoose()) emit looseChanged();
}

// ---- the report for an issue ---------------------------------------------------------------------------------------------
// Shaped like .github/ISSUE_TEMPLATE/keyboard-report.md so that it can be pasted into a new issue as it is. It states what the
// app knows (model, status, what was tried, what went wrong, how the key table was read) and the system version. It never holds
// report contents, paths from the user's home folder, the user's name or the machine's name (the system's udev rule path is
// included: it is what a permission problem needs). The USB lines `lsusb -d 046a:` would show are read from sysfs by the app
// (no program is run; serial numbers are never read).
static QString udevRuleNote() {
    for (const char *path : {"/etc/udev/rules.d/70-cherry-rgb.rules", "/usr/lib/udev/rules.d/70-cherry-rgb.rules",
                             "/usr/local/lib/udev/rules.d/70-cherry-rgb.rules", "/lib/udev/rules.d/70-cherry-rgb.rules"})
        if (QFile::exists(QString::fromLatin1(path))) return QObject::tr("found at %1").arg(QString::fromLatin1(path));
    return QObject::tr("not found in the usual places");
}

static QString errorCodeName(int code) {
    switch (static_cast<ErrorCode>(code)) {
    case ErrorCode::Ok: return QStringLiteral("none");
    case ErrorCode::DeviceNotFound: return QStringLiteral("DeviceNotFound");
    case ErrorCode::PermissionDenied: return QStringLiteral("PermissionDenied");
    case ErrorCode::NotConnected: return QStringLiteral("NotConnected");
    case ErrorCode::IoError: return QStringLiteral("IoError");
    case ErrorCode::Timeout: return QStringLiteral("Timeout");
    case ErrorCode::ProtocolError: return QStringLiteral("ProtocolError");
    case ErrorCode::InvalidArgument: return QStringLiteral("InvalidArgument");
    case ErrorCode::Unsupported: return QStringLiteral("Unsupported");
    case ErrorCode::PartialFrame: return QStringLiteral("PartialFrame");
    }
    return QStringLiteral("unknown");
}

QString KeyboardController::issueReport() const {
    const QString model = m_deviceName.isEmpty() ? tr("(no keyboard connected)") : m_deviceName;
    const QString ids = m_devicePid != 0 ? QString(" (046a:%1)").arg(m_devicePid, 4, 16, QChar('0')) : QString();
    const QString footer = m_deviceName.isEmpty() ? tr("(nothing)") : m_deviceName + " \u00b7 " + m_deviceStatus;
    const QString happened = m_errorText.isEmpty() ? tr("(no error is showing; describe what you saw)") : m_errorText;
    QString r;
    r += "**Keyboard model:** " + model + ids + "\n\n";
    // What `lsusb -d 046a:` would print, read from sysfs by the app itself (no program is run, serial numbers are not read).
    r += tr("**Output of `lsusb -d 046a:`**") + "\n";
    const auto usb = listUsbDevices(kCherryVendorId, m_usbRoot.toStdString());
    if (usb.empty()) {
        r += tr("_could not be read by the app: please run `lsusb -d 046a:` and paste the output here_") + "\n\n";
    } else {
        r += "```\n";
        for (const UsbDeviceInfo &d : usb) r += QString::fromStdString(formatLsusbLine(d)) + "\n";
        r += "```\n\n";
    }
    r += tr("**What the app's footer says:** ") + footer + (m_deviceNote.isEmpty() ? QString() : " \u2014 " + m_deviceNote) + "\n\n";
    r += tr("**What did you try?** ") + (m_lastAction.isEmpty() ? tr("(nothing yet)") : m_lastAction) + "\n\n";
    r += tr("**What happened?** ") + happened + "\n\n";
    r += tr("**App version:** ") + QCoreApplication::applicationVersion() + "\n\n";
    r += tr("<details><summary>Details collected by the app</summary>") + "\n\n";
    r += tr("- System: %1, kernel %2, Qt %3").arg(QSysInfo::prettyProductName(), QSysInfo::kernelVersion(), QString::fromLatin1(qVersion())) + "\n";
    r += tr("- Error code: %1").arg(errorCodeName(m_lastErrorCode)) + "\n";
    r += tr("- Loose checking: %1").arg(m_looseEcho ? tr("on") : tr("off")) + "\n";
    r += tr("- Keyboards connected: %1").arg(m_devices.size()) + "\n";
    r += tr("- Key table: %1").arg(m_tableNote.isEmpty() ? tr("not read yet") : m_tableNote) + "\n";
    r += tr("- udev rule: %1").arg(udevRuleNote()) + "\n\n";
    r += tr("</details>") + "\n\n";
    r += tr("_Nothing from your keystroke reports, no paths from your home folder and no names are included._") + "\n";
    return r;
}

void KeyboardController::copyIssueReport() { QGuiApplication::clipboard()->setText(issueReport()); }

// Strict checking is the default: the keyboard's answer to every packet must equal the packet. When a keyboard answers, but
// not like that, the user can choose to accept looser answers. That is risky (the app can then no longer tell whether the
// keyboard understood a packet), so it is never automatic, never saved, and belongs to the one model it was allowed for.
void KeyboardController::enableLooseEcho() {
    if (m_looseEcho) return;
    m_looseEcho = true;
    m_loosePid = m_devicePid;
    emit requestLooseEcho(true);
    emit looseChanged();
    retry(); // send what failed again, now with the looser check
}

void KeyboardController::disableLooseEcho() {
    if (!m_looseEcho) return;
    m_looseEcho = false;
    m_loosePid = 0;
    emit requestLooseEcho(false);
    emit looseChanged();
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
    cancelConfirmation(); // the question belonged to this connection
    m_devicePid = 0;
    if (m_deviceName.isEmpty() && m_deviceStatus.isEmpty() && m_deviceNote.isEmpty()) return;
    m_deviceName.clear();
    m_deviceStatus.clear();
    m_deviceNote.clear();
    emit deviceChanged();
}

void KeyboardController::onDeviceSeen(int vendorId, int productId) {
    Q_UNUSED(vendorId) // always Cherry: discovery only returns vendor 046a
    if (m_devicePid != productId) cancelConfirmation();
    // A picture that failed on one model is not offered again on another one.
    if (m_lastSeenPid != 0 && m_lastSeenPid != productId) setLastFailed(std::nullopt);
    m_lastSeenPid = productId;
    m_devicePid = productId;
    if (m_looseEcho && productId != m_loosePid) disableLooseEcho(); // another model does not inherit a risky setting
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
    setLastFailed(std::nullopt);
    updateConnection(true, reason, true);
    finishRequest();
}

void KeyboardController::onFinished(bool ok, bool connected, const QString &message, int errorCode) {
    m_lastErrorCode = ok ? static_cast<int>(ErrorCode::Ok) : errorCode;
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
