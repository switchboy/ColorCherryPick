#pragma once

#include <QColor>
#include <QList>
#include <QObject>
#include <QString>
#include <QThread>
#include <QVariantList>
#include <QTimer>

#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <variant>

#include "app/PerKeyEditor.h"
#include "backend/KeyboardBackend.h"
#include "core/Layout.h"
#include "core/Protocol.h"

namespace ccp {
// One colour per key slot plus the brightness: what a per-key Apply sends.
struct FrameRequest {
    proto::Frame frame{};
    proto::Brightness brightness = proto::Brightness::High;
};
} // namespace ccp

Q_DECLARE_METATYPE(ccp::proto::Effect)
Q_DECLARE_METATYPE(ccp::FrameRequest)
Q_DECLARE_METATYPE(ccp::DrawnLayout)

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
    // Which keyboard is connected and what we know about the model (docs/history/MULTI-MODEL-PROPOSAL.md).
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY deviceChanged)
    Q_PROPERTY(QString deviceStatus READ deviceStatus NOTIFY deviceChanged) // verified / not verified / unsupported
    Q_PROPERTY(QString deviceNote READ deviceNote NOTIFY deviceChanged)
    // Every keyboard that could be controlled, as [{name, port, pid, label}], and the one the user chose ("" = the first).
    // Loose checking of the keyboard's answers: the user's explicit, risky choice (see enableLooseEcho).
    Q_PROPERTY(bool looseEcho READ looseEcho NOTIFY looseChanged)
    Q_PROPERTY(bool canTryLoose READ canTryLoose NOTIFY looseChanged)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QString selectedPort READ selectedPort NOTIFY devicesChanged)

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
    QString deviceName() const { return m_deviceName; }
    QString deviceStatus() const { return m_deviceStatus; }
    QString deviceNote() const { return m_deviceNote; }
    bool looseEcho() const { return m_looseEcho; }
    // True when the last request failed because the keyboard answered, but not as strictly expected, and loose checking is off.
    bool canTryLoose() const {
        return m_lastFailed.has_value() && !m_looseEcho && m_lastErrorCode == static_cast<int>(ErrorCode::ProtocolError);
    }
    QVariantList devices() const { return m_devices; }
    QString selectedPort() const { return m_selectedPort; }

    // Static colour; brightness 0 (off) .. 4 (full). Opens the device first if needed.
    // If a request is already running, the newest one waits and replaces any older waiting one.
    Q_INVOKABLE void apply(const QColor &color, int brightness);

    // Any selectable firmware mode (see core/ModeInfo.h). mode is a proto::Mode value,
    // speed and brightness are 0..4 and clamped. Unknown modes set errorText and send nothing.
    Q_INVOKABLE void applyEffect(int mode, const QColor &color, bool rainbow, int speed,
                                 int brightness);
    // Sends the editor's colours as one per-key frame (one write per call). Keys without a lighting
    // slot block it with an error. A null editor is ignored.
    Q_INVOKABLE void applyPerKey(ccp::PerKeyEditor *editor);
    // The first per-key picture on a model that this app has not been verified on waits for a yes. The decision is
    // taken by the worker, next to the write, from the product id of the device that is really open: when it holds
    // the picture back, confirmationNeeded names the model. confirmUnverified() sends the waiting picture and
    // remembers the model, declineUnverified() drops it, and confirmationCancelled() says the question no longer
    // applies (the keyboard went away or changed).
    Q_INVOKABLE void confirmUnverified();
    Q_INVOKABLE void declineUnverified();
    // Models (product ids) the user confirmed in an earlier run.
    void setConfirmedModels(const std::set<int> &pids);
    // Switches loose checking on and sends what failed again. The UI asks the user to confirm first: it is risky. Lasts for this
    // session and this model only.
    Q_INVOKABLE void enableLooseEcho();
    Q_INVOKABLE void disableLooseEcho();
    // A ready-made text for a new issue, shaped like .github/ISSUE_TEMPLATE/keyboard-report.md: the model, the status, what was
    // tried, what went wrong, how the key table was read and the system version. No report contents, paths or names.
    Q_INVOKABLE QString issueReport() const;
    Q_INVOKABLE void copyIssueReport(); // puts issueReport() on the clipboard
    void setUsbSysfsRoot(const QString &root) { m_usbRoot = root; } // where the report reads the USB devices (tests point it elsewhere)
    Q_INVOKABLE void reconnect();
    // Chooses which keyboard is controlled and connects to it. The chosen keyboard is never silently replaced by another one:
    // if it is unplugged, nothing is written anywhere. Ignored while a request is running.
    Q_INVOKABLE void selectDevice(const QString &port);
    // Sends the last failed Apply again (opening the device first if needed). No-op if none.
    Q_INVOKABLE void retry();

signals:
    void busyChanged();
    void connectedChanged();
    void errorTextChanged();
    void problemChanged();
    void canRetryChanged();
    void deviceChanged();
    void devicesChanged();
    void looseChanged();
    void confirmationNeeded(const QString &modelName);
    void confirmationCancelled();
    void modelConfirmed(int productId); // remember it (the app stores the id)
    // The keys this keyboard has, derived from its own key table once per connection (or the full 00c4 drawing when
    // it cannot be read). Editors and previews follow it.
    void layoutChanged(const ccp::DrawnLayout &layout);
    // A write the keyboard accepted, so listeners (the app's state store) may remember it.
    void effectApplied(const ccp::proto::Effect &effect);
    void frameApplied(const ccp::FrameRequest &request);

    // Internal, to the worker thread.
    void requestConnect();
    void requestApply(const ccp::proto::Effect &effect);
    void requestApplyFrame(const ccp::FrameRequest &request);
    void requestProbe();
    void requestSelectDevice(const QString &port);
    void requestLooseEcho(bool loose);
    void requestConfirmModels(const QList<int> &pids);

private slots:
    void onFinished(bool ok, bool connected, const QString &message, int errorCode);
    void onProbed(bool connected, const QString &message);
    void onRefused(const QString &reason);
    void onConfirmationRequested(int productId, const QString &modelName, const ccp::FrameRequest &request);
    void onDeviceSeen(int vendorId, int productId);
    void onDevicesSeen(const QVariantList &devices);
    void onLayoutRead(const ccp::DrawnLayout &layout, const QString &note) {
        m_tableNote = note;
        emit layoutChanged(layout);
    }
    void pollTick();

private:
    using Request = std::variant<proto::Effect, FrameRequest>;
    struct Pending {
        Request request;
    };

    void submit(const Request &request);
    void refreshProblem();
    void finishRequest();
    void clearDevice();
    void cancelConfirmation();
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
    QString m_deviceName, m_deviceStatus, m_deviceNote;
    QVariantList m_devices;
    QString m_usbRoot = QStringLiteral("/sys/bus/usb/devices");
    QString m_lastAction; // what the user last asked for, in words, for the issue report
    QString m_tableNote;  // how the key table was read, for the issue report
    bool m_looseEcho = false;
    int m_loosePid = 0;       // the model loose checking was allowed for
    int m_lastErrorCode = 0;  // ErrorCode of the last finished request
    QString m_selectedPort;
    int m_devicePid = 0;     // the model of the connected keyboard (0: none)
    int m_awaitingPid = 0;   // the model the waiting picture is for
    int m_lastSeenPid = 0;   // the last model seen, kept across a disconnect, to drop a stale Retry
    std::optional<FrameRequest> m_awaitingConfirmation;
    std::optional<Pending> m_pending;
    std::optional<Request> m_inFlight;   // what the worker is writing right now
    std::optional<Request> m_lastFailed; // kept so Retry can replay it
    void setLastFailed(const std::optional<Request> &request);
};

} // namespace ccp
