#include <QtTest>

#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QSysInfo>
#include <QTemporaryDir>

#include <atomic>
#include <QThread>

#include "app/KeyboardController.h"
#include "app/PerKeyEditor.h"
#include "tests/support/FakeBackend.h"
#include "tests/Capture00c4.h"

using namespace ccp;

// A backend whose writes take a while, to exercise shutdown while a request is in flight.
class SlowBackend : public FakeBackend {
public:
    Status applyEffect(const proto::Effect &effect) override {
        QThread::msleep(300);
        return FakeBackend::applyEffect(effect);
    }
};

class TstKeyboardController : public QObject {
    Q_OBJECT

    std::atomic<FakeBackend *> m_fake{nullptr};
    std::atomic<bool> m_present{true};
    PerKeyEditor m_editor;
    std::atomic<int> m_pid{0x00C4}; // the product id the fake keyboard reports
    std::atomic<bool> m_withTable{false}; // does the fake keyboard answer the key table query?
    std::vector<DeviceInfo> m_available; // if not empty: the keyboards the fake offers
    std::vector<std::optional<KeyTable>> m_sequence; // if not empty: the successive answers to the key table query

    KeyboardController::BackendFactory factory() {
        return [this] {
            auto fake = std::make_unique<FakeBackend>();
            fake->setDevicePresent(m_present);
            fake->setDevice({0x046a, static_cast<std::uint16_t>(m_pid.load())});
            if (!m_available.empty()) fake->setAvailableDevices(m_available);
            if (!m_sequence.empty()) fake->script({fake::answerReads(m_sequence)});
            if (m_withTable) fake->setKeyTable(*parseKeyTable(testdata::kInfo00c4, testdata::kKeymap00c4, testdata::kIndexes00c4));
            m_fake = fake.get();
            return fake;
        };
    }

private slots:
    void init() { m_fake = nullptr; m_present = true; m_pid = 0x00C4; m_withTable = true; m_available.clear(); }

    void connectsOnStartup() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        QVERIFY(!c.busy());
        QVERIFY(c.errorText().isEmpty());
    }
    void applySendsColorAndBrightness() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        c.apply(QColor(10, 20, 30), 3);
        QVERIFY(c.busy());
        QTRY_VERIFY(!c.busy());
        const auto &applied = m_fake.load()->applied();
        QCOMPARE(applied.size(), std::size_t(1));
        QCOMPARE(applied[0].color, (Rgb{10, 20, 30}));
        QCOMPARE(applied[0].brightness, proto::Brightness::High);
    }
    void brightnessIsClamped() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        c.apply(Qt::red, 99);
        QTRY_VERIFY(!c.busy());
        QCOMPARE(m_fake.load()->applied().back().brightness, proto::Brightness::Full);
    }
    void missingDeviceReportsErrorAndRecovers() {
        m_present = false;
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(!c.busy());
        QVERIFY(!c.connected());
        QVERIFY(!c.errorText().isEmpty());

        m_fake.load()->setDevicePresent(true); // keyboard plugged in; worker idle
        c.reconnect();
        QTRY_VERIFY(c.connected());
        QVERIFY(c.errorText().isEmpty());
    }
    void applyOpensDeviceWhenNotConnected() {
        m_present = false;
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(!c.busy());
        m_fake.load()->setDevicePresent(true);
        c.apply(Qt::green, 2);
        QTRY_VERIFY(!c.busy());
        QVERIFY(c.connected());
        QCOMPARE(m_fake.load()->applied().size(), std::size_t(1));
    }
    void ioErrorMarksDisconnected() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::IoError)});
        c.apply(Qt::blue, 1);
        QTRY_VERIFY(!c.busy());
        QVERIFY(!c.connected());
        QVERIFY(!c.errorText().isEmpty());
    }
    void requestsWhileBusyKeepOnlyTheNewest() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        c.apply(Qt::red, 0);
        c.apply(Qt::green, 1); // replaced by the next one
        c.apply(Qt::blue, 2);
        QTRY_VERIFY(!c.busy());
        const auto &applied = m_fake.load()->applied();
        QCOMPARE(applied.size(), std::size_t(2));
        QCOMPARE(applied[0].color, (Rgb{255, 0, 0}));
        QCOMPARE(applied[1].color, (Rgb{0, 0, 255}));
    }
    void pollingNoticesUnplug() {
        KeyboardController c(factory(), 30);
        QTRY_VERIFY(c.connected());
        m_fake.load()->setDevicePresent(false);
        QTRY_VERIFY(!c.connected());
        QVERIFY(!c.errorText().isEmpty());
    }
    void pollingReconnectsAutomatically() {
        m_present = false;
        KeyboardController c(factory(), 30);
        QTRY_VERIFY(!c.busy());
        QVERIFY(!c.connected());
        m_fake.load()->setDevicePresent(true);
        QTRY_VERIFY(c.connected());
        QVERIFY(c.errorText().isEmpty());
    }
    void pollingNeverTogglesBusy() {
        KeyboardController c(factory(), 20);
        QTRY_VERIFY(c.connected());
        QSignalSpy busy(&c, &KeyboardController::busyChanged);
        QTest::qWait(250); // many poll ticks
        QCOMPARE(busy.count(), 0);
        QVERIFY(c.connected());
    }
    void pollingDisabledWithZeroInterval() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        m_fake.load()->setDevicePresent(false);
        QTest::qWait(150);
        QVERIFY(c.connected()); // nobody looked
    }
    void applyStillWorksAfterPollsReopenedTheDevice() {
        KeyboardController c(factory(), 20);
        QTRY_VERIFY(c.connected());
        QTest::qWait(100);
        c.apply(Qt::red, 4);
        QTRY_VERIFY(!c.busy());
        QVERIFY(c.connected());
        QVERIFY(!m_fake.load()->applied().empty());
    }
    void applyEffectSendsEveryParameter() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        c.applyEffect(int(proto::Mode::Ripples), QColor(1, 2, 3), true, 1, 3);
        QTRY_VERIFY(!c.busy());
        const proto::Effect e = m_fake.load()->applied().back();
        QCOMPARE(e.mode, proto::Mode::Ripples);
        QCOMPARE(e.color, (Rgb{1, 2, 3}));
        QVERIFY(e.rainbow);
        QCOMPARE(e.speed, proto::Speed::Fast);
        QCOMPARE(e.brightness, proto::Brightness::High);
    }
    void applyEffectClampsSpeedAndBrightness() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        c.applyEffect(int(proto::Mode::Wave), Qt::red, false, 99, -5);
        QTRY_VERIFY(!c.busy());
        QCOMPARE(m_fake.load()->applied().back().speed, proto::Speed::VerySlow);
        QCOMPARE(m_fake.load()->applied().back().brightness, proto::Brightness::Off);
    }
    void unknownOrCustomModeIsRejectedWithoutSending() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        c.applyEffect(int(proto::Mode::Custom), Qt::red, false, 2, 2);
        c.applyEffect(0x7f, Qt::red, false, 2, 2);
        QVERIFY(!c.busy());
        QVERIFY(!c.errorText().isEmpty());
        QVERIFY(m_fake.load()->applied().empty());
    }
    // --- error visibility (code review) ---------------------------------------------
    void protocolErrorKeepsConnectedButIsReported() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        QVERIFY(!c.problem());
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::ProtocolError)});
        c.apply(Qt::red, 2);
        QTRY_VERIFY(!c.busy());
        QVERIFY(c.connected()); // the node is still open...
        QVERIFY(!c.errorText().isEmpty());
        QVERIFY(c.problem());   // ...but the user must be told it did not work
    }
    void anApplyErrorSurvivesBackgroundPolls() {
        KeyboardController c(factory(), 20);
        QTRY_VERIFY(c.connected());
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::ProtocolError)});
        c.apply(Qt::red, 2);
        QTRY_VERIFY(!c.busy());
        QTest::qWait(250); // a dozen polls, all of them successful
        QVERIFY(c.connected());
        QVERIFY(!c.errorText().isEmpty());
        QVERIFY(c.problem());
    }
    void theNextSuccessfulApplyClearsTheError() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::ProtocolError)});
        c.apply(Qt::red, 2);
        QTRY_VERIFY(c.problem());
        c.apply(Qt::green, 2);
        QTRY_VERIFY(!c.problem());
        QVERIFY(c.errorText().isEmpty());
    }
    void unknownModeErrorStaysUntilTheNextApply() {
        KeyboardController c(factory(), 20);
        QTRY_VERIFY(c.connected());
        c.applyEffect(0x7f, Qt::red, false, 2, 2);
        QVERIFY(c.problem());
        QTest::qWait(150);
        QVERIFY(c.problem());
        c.applyEffect(int(proto::Mode::Wave), Qt::red, false, 2, 2);
        QTRY_VERIFY(!c.problem());
    }
    void aConnectionProblemStillClearsItselfWhenTheKeyboardReturns() {
        m_present = false;
        KeyboardController c(factory(), 20);
        QTRY_VERIFY(m_fake.load() != nullptr); // the worker has created its backend
        QTRY_VERIFY(!c.busy());
        QVERIFY(c.problem());
        QVERIFY(!c.connected());
        m_fake.load()->setDevicePresent(true);
        QTRY_VERIFY(!c.problem());
    }
    void problemChangesAreAnnounced() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        QSignalSpy spy(&c, &KeyboardController::problemChanged);
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::ProtocolError)});
        c.apply(Qt::red, 2);
        QTRY_VERIFY(c.problem());
        QCOMPARE(spy.count(), 1);
    }
    void aFactoryThatReturnsNothingDoesNotCrash() {
        KeyboardController c([]() -> std::unique_ptr<KeyboardBackend> { return nullptr; }, 20);
        QTRY_VERIFY(!c.busy());
        QVERIFY(c.problem());
        QVERIFY(!c.connected());
        c.apply(Qt::red, 2);
        QTRY_VERIFY(!c.busy());
        QVERIFY(!c.errorText().isEmpty());
        QTest::qWait(100); // polls must not crash either
    }
    void destroyingTheControllerWhileAWriteIsRunningDoesNotHangOrCrash() {
        QElapsedTimer timer;
        {
            KeyboardController c([] { return std::make_unique<SlowBackend>(); }, 0);
            QTRY_VERIFY(c.connected());
            c.apply(Qt::red, 2);
            QVERIFY(c.busy());
            timer.start();
        } // destructor runs with the 300 ms write still in flight
        QVERIFY2(timer.elapsed() < 3000, qPrintable(QString::number(timer.elapsed())));
    }
    void applyAndApplyEffectNeverSendAFrame() {
        // Flash wear: a per-key frame goes out only through applyPerKey; apply() and applyEffect() never send one.
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        for (int i = 0; i < 4; ++i) {
            c.apply(QColor(i * 20, 0, 0), i);
            QTRY_VERIFY(!c.busy());
            c.applyEffect(int(proto::Mode::Wave), Qt::blue, i % 2 == 0, i, i);
            QTRY_VERIFY(!c.busy());
        }
        QCOMPARE(m_fake.load()->applied().size(), std::size_t(8)); // one write per call
        QVERIFY(m_fake.load()->frames().empty());
    }
    // --- retry ---------------------------------------------------------------------------
    void aFailedApplyCanBeRetriedWithTheSameSettings() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        QVERIFY(!c.canRetry());
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::ProtocolError)});
        c.applyEffect(int(proto::Mode::Ripples), QColor(1, 2, 3), false, 1, 3);
        QTRY_VERIFY(c.canRetry());
        QVERIFY(m_fake.load()->applied().empty());
        c.retry();
        QTRY_VERIFY(!c.canRetry());
        QVERIFY(!c.problem());
        QCOMPARE(m_fake.load()->applied().size(), std::size_t(1));
        const proto::Effect e = m_fake.load()->applied().back();
        QCOMPARE(e.mode, proto::Mode::Ripples);
        QCOMPARE(e.color, (Rgb{1, 2, 3}));
        QCOMPARE(e.speed, proto::Speed::Fast);
        QCOMPARE(e.brightness, proto::Brightness::High);
    }
    void retryAfterALostConnectionReopensTheDevice() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::IoError)});
        c.apply(Qt::red, 2);
        QTRY_VERIFY(c.canRetry());
        QVERIFY(!c.connected());
        c.retry();
        QTRY_VERIFY(!c.canRetry());
        QVERIFY(c.connected());
        QCOMPARE(m_fake.load()->applied().size(), std::size_t(1));
    }
    void retryWithNothingToRetryDoesNothing() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        c.retry();
        QVERIFY(!c.busy());
        QVERIFY(m_fake.load()->applied().empty());
    }
    void aConnectionFailureAloneIsNotRetryable() {
        m_present = false;
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load() != nullptr);
        QTRY_VERIFY(!c.busy());
        QVERIFY(c.problem());
        QVERIFY(!c.canRetry()); // nothing was ever applied; Reconnect is the right action
    }
    void aNewSuccessfulApplyClearsTheRetry() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::ProtocolError)});
        c.apply(Qt::red, 2);
        QTRY_VERIFY(c.canRetry());
        c.apply(Qt::green, 2);
        QTRY_VERIFY(!c.canRetry());
    }
    void retryChangesAreAnnounced() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        QSignalSpy spy(&c, &KeyboardController::canRetryChanged);
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::ProtocolError)});
        c.apply(Qt::red, 2);
        QTRY_VERIFY(c.canRetry());
        c.retry();
        QTRY_VERIFY(!c.canRetry());
        QCOMPARE(spy.count(), 2);
    }
    // --- per-key frames --------------------------------------------------------------------
    void applyPerKeyWritesExactlyOneFrameAndNoEffect() {
        PerKeyEditor editor;
        editor.setBrightness(3);
        editor.paint(int(*previewKeyIndexByHid(0x1A)), QColor(255, 0, 0)); // W -> slot 14
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        c.applyPerKey(&editor);
        QVERIFY(c.busy());
        QTRY_VERIFY(!c.busy());
        QCOMPARE(m_fake.load()->frames().size(), std::size_t(1)); // one write per Apply
        QVERIFY(m_fake.load()->applied().empty());               // and it is not an effect
        const auto sent = m_fake.load()->frames()[0];
        QCOMPARE(sent.frame[14], (Rgb{255, 0, 0}));
        int lit = 0;
        for (const Rgb &col : sent.frame) lit += (col == Rgb{}) ? 0 : 1;
        QCOMPARE(lit, 1);
        QCOMPARE(sent.brightness, proto::Brightness::High);
        QVERIFY(!c.problem());
    }
    void everyApplyIsOneWrite() {
        PerKeyEditor editor;
        editor.fill(QColor(1, 2, 3));
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        for (int i = 0; i < 3; ++i) {
            c.applyPerKey(&editor);
            QTRY_VERIFY(!c.busy());
        }
        QCOMPARE(m_fake.load()->frames().size(), std::size_t(3));
    }
    void keysWithoutASlotAreNotSentAndTheUserIsTold() {
        PerKeyEditor editor(SlotMap{});
        editor.paint(int(*previewKeyIndexByHid(0x1A)), Qt::red);
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        c.applyPerKey(&editor);
        QVERIFY(!c.busy());
        QVERIFY(m_fake.load()->frames().empty());
        QVERIFY(c.problem());
        QVERIFY(c.errorText().contains("W"));
    }
    void aFailedFrameCanBeRetried() {
        PerKeyEditor editor;
        editor.paint(int(*previewKeyIndexByHid(0x04)), QColor(0, 255, 0)); // A -> slot 9
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::ProtocolError)});
        c.applyPerKey(&editor);
        QTRY_VERIFY(c.canRetry());
        QVERIFY(m_fake.load()->frames().empty());
        editor.clear(); // the user changes their mind; Retry must resend what was tried, not the new state
        c.retry();
        QTRY_VERIFY(!c.canRetry());
        QCOMPARE(m_fake.load()->frames().size(), std::size_t(1));
        QCOMPARE(m_fake.load()->frames()[0].frame[9], (Rgb{0, 255, 0}));
    }
    void aMissingEditorIsIgnored() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        c.applyPerKey(nullptr);
        QVERIFY(!c.busy());
        QVERIFY(m_fake.load()->frames().empty());
    }
    // --- announcing what was really sent (the app saves it) ----------------------------------
    void successfulEffectsAreAnnounced() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        QSignalSpy spy(&c, &KeyboardController::effectApplied);
        c.applyEffect(int(proto::Mode::Ripples), QColor(1, 2, 3), true, 1, 3);
        QTRY_COMPARE(spy.count(), 1);
        const auto e = spy.at(0).at(0).value<proto::Effect>();
        QCOMPARE(e.mode, proto::Mode::Ripples);
        QCOMPARE(e.color, (Rgb{1, 2, 3}));
        QVERIFY(e.rainbow);
    }
    void successfulFramesAreAnnounced() {
        PerKeyEditor editor;
        editor.paint(int(*previewKeyIndexByHid(0x1A)), Qt::red);
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        QSignalSpy spy(&c, &KeyboardController::frameApplied);
        c.applyPerKey(&editor);
        QTRY_COMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).value<FrameRequest>().frame[14], (Rgb{255, 0, 0}));
    }
    void failedWritesAndReconnectsAreNeverAnnounced() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        QSignalSpy effects(&c, &KeyboardController::effectApplied);
        QSignalSpy frames(&c, &KeyboardController::frameApplied);
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::ProtocolError)});
        c.apply(Qt::red, 2);
        QTRY_VERIFY(c.canRetry());
        c.reconnect();
        QTRY_VERIFY(!c.busy());
        QCOMPARE(effects.count(), 0);   // the keyboard did not get it, so it must not be remembered
        QCOMPARE(frames.count(), 0);
        c.retry();                       // the retry succeeds and is announced once
        QTRY_COMPARE(effects.count(), 1);
    }
    // --- which keyboard is this, and may we write to it? ------------------------------------------
    void aVerifiedModelIsNamedAndNotFlagged() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        QTRY_COMPARE(c.deviceName(), QString("MX BOARD 2.0S FL RGB"));
        QCOMPARE(c.deviceStatus(), QString("verified"));
        QVERIFY(c.deviceNote().isEmpty());
    }
    void anUnverifiedModelIsAllowedWithANotice() {
        m_pid = 0x00B7; // MX BOARD 8.0 TKL RGB: probable
        KeyboardController c(factory(), 0);
        QTRY_COMPARE(c.deviceStatus(), QString("not verified"));
        QVERIFY(!c.deviceNote().isEmpty());
        c.apply(Qt::red, 2);
        QTRY_VERIFY(!c.busy());
        QCOMPARE(m_fake.load()->applied().size(), std::size_t(1)); // it may be written to
    }
    void anUnsupportedModelIsNeverWrittenToAndTheUserIsTold() {
        m_pid = 0x00B8; // the legacy streaming board: a protocol the app does not implement (yet)
        KeyboardController c(factory(), 0);
        QTRY_COMPARE(c.deviceStatus(), QString("not implemented"));
        c.apply(Qt::red, 2);
        QTRY_VERIFY(!c.busy());
        c.applyEffect(int(proto::Mode::Wave), Qt::red, false, 2, 2);
        QTRY_VERIFY(!c.busy());
        PerKeyEditor editor;
        editor.fill(Qt::red);
        c.applyPerKey(&editor);
        QTRY_VERIFY(!c.busy());
        QVERIFY(m_fake.load()->applied().empty());
        QVERIFY(m_fake.load()->frames().empty());
        QVERIFY(c.problem());
        QVERIFY(c.errorText().contains("stream"));
        QVERIFY(!c.canRetry()); // retrying a refusal would only refuse again
    }
    void aBoardInServiceModeIsNeverWrittenTo() {
        m_pid = 0x00E0; // alternate id of the G80 3000N TKL RGB: service/bootloader mode
        KeyboardController c(factory(), 0);
        c.apply(Qt::red, 2);
        QTRY_VERIFY(!c.busy());
        QVERIFY(m_fake.load()->applied().empty());
        QVERIFY(c.errorText().contains("service"));
    }
    void anUnlistedDeviceIsRefused() {
        m_pid = 0x1234;
        KeyboardController c(factory(), 0);
        c.apply(Qt::red, 2);
        QTRY_VERIFY(!c.busy());
        QVERIFY(m_fake.load()->applied().empty());
        QVERIFY(c.errorText().contains("046a:1234"));
        QCOMPARE(c.deviceStatus(), QString("unsupported"));
        QVERIFY(c.deviceName().contains("046a:1234"));
    }
    void aRefusedWriteDoesNotBreakTheNextOneOnASupportedBoard() {
        m_pid = 0x00B8;
        KeyboardController c(factory(), 0);
        c.apply(Qt::red, 2);
        QTRY_VERIFY(!c.busy());
        QVERIFY(c.problem());
        m_pid = 0x00C4;       // a supported keyboard is plugged in instead
        m_fake.load()->setDevice({0x046a, 0x00C4});
        c.apply(Qt::green, 2);
        QTRY_VERIFY(!c.busy());
        QVERIFY(!c.problem());
        QCOMPARE(m_fake.load()->applied().size(), std::size_t(1));
    }
    void theDeviceDisappearsFromTheUiWhenTheKeyboardDoes() {
        KeyboardController c(factory(), 20);
        QTRY_COMPARE(c.deviceStatus(), QString("verified"));
        m_fake.load()->setDevicePresent(false);
        QTRY_VERIFY(!c.connected());
        QTRY_VERIFY(c.deviceName().isEmpty());
    }
    // --- the layout follows the keyboard's own table ----------------------------------------------
    void theLayoutIsReadFromTheKeyboardOncePerConnection() {
        m_withTable = true;
        KeyboardController c(factory(), 20);
        QSignalSpy spy(&c, &KeyboardController::layoutChanged);
        QTRY_VERIFY(spy.count() >= 1);
        QTest::qWait(150); // several polls later it must still have been read only once
        QCOMPARE(spy.count(), 1);
        const auto layout = spy.at(0).at(0).value<DrawnLayout>();
        QVERIFY(layout.fromKeyboard);
        QCOMPARE(layout.hiddenKeys, std::size_t(0));
    }
    void aKeyboardThatCannotBeReadGivesTheFullDrawing() {
        m_withTable = false; // the fake does not answer the key table query
        KeyboardController c(factory(), 0);
        QSignalSpy spy(&c, &KeyboardController::layoutChanged);
        QTRY_VERIFY(spy.count() >= 1);
        QVERIFY(!spy.at(0).at(0).value<DrawnLayout>().fromKeyboard);
    }
    void anUnsupportedModelsKeyTableIsNeverQueried() {
        m_withTable = true;
        m_pid = 0x0077; // no backlight
        KeyboardController c(factory(), 0);
        QSignalSpy spy(&c, &KeyboardController::layoutChanged);
        QTRY_VERIFY(spy.count() >= 1);
        QVERIFY(!spy.at(0).at(0).value<DrawnLayout>().fromKeyboard);
    }
    void theLayoutIsReadAgainAfterTheKeyboardCameBack() {
        m_withTable = true;
        KeyboardController c(factory(), 20);
        QSignalSpy spy(&c, &KeyboardController::layoutChanged);
        QTRY_VERIFY(spy.count() >= 1);
        m_fake.load()->setDevicePresent(false);
        QTRY_VERIFY(!c.connected());
        m_fake.load()->setDevicePresent(true);
        QTRY_COMPARE(spy.count(), 2);
    }
    // --- the one-time confirmation before the first per-key write on an unverified model -------------
    // The gate lives in the worker, next to the write, keyed on the product id of the device that is really open.
    PerKeyEditor &redEditor() {
        m_editor.fill(Qt::red);
        return m_editor;
    }
    void anUnverifiedModelAsksBeforeTheFirstPerKeyWriteAndSendsNothingYet() {
        m_pid = 0x00B7;
        KeyboardController c(factory(), 0);
        QTRY_COMPARE(c.deviceStatus(), QString("not verified"));
        QSignalSpy asked(&c, &KeyboardController::confirmationNeeded);
        c.applyPerKey(&redEditor());
        QTRY_COMPARE(asked.count(), 1);
        QCOMPARE(asked.at(0).at(0).toString(), QString("MX BOARD 8.0 TKL RGB"));
        QTRY_VERIFY(!c.busy());
        QVERIFY(m_fake.load()->frames().empty());
        QVERIFY(!c.problem()); // asking is not an error
    }
    void confirmingSendsTheWaitingPictureAndRemembersTheModel() {
        m_pid = 0x00B7;
        KeyboardController c(factory(), 0);
        QTRY_COMPARE(c.deviceStatus(), QString("not verified"));
        QSignalSpy confirmed(&c, &KeyboardController::modelConfirmed);
        QSignalSpy asked(&c, &KeyboardController::confirmationNeeded);
        c.applyPerKey(&redEditor());
        QTRY_COMPARE(asked.count(), 1);
        c.confirmUnverified();
        QTRY_COMPARE(m_fake.load()->frames().size(), std::size_t(1));
        QCOMPARE(confirmed.count(), 1);
        QCOMPARE(confirmed.at(0).at(0).toInt(), 0x00B7);
        QTRY_VERIFY(!c.busy());
        c.applyPerKey(&redEditor()); // the second time goes straight through
        QTRY_COMPARE(m_fake.load()->frames().size(), std::size_t(2));
        QCOMPARE(asked.count(), 1);
    }
    void decliningDropsThePictureAndAsksAgainNextTime() {
        m_pid = 0x00B7;
        KeyboardController c(factory(), 0);
        QTRY_COMPARE(c.deviceStatus(), QString("not verified"));
        QSignalSpy asked(&c, &KeyboardController::confirmationNeeded);
        c.applyPerKey(&redEditor());
        QTRY_COMPARE(asked.count(), 1);
        c.declineUnverified();
        c.confirmUnverified(); // nothing is waiting any more
        c.applyPerKey(&redEditor());
        QTRY_COMPARE(asked.count(), 2);
        QTRY_VERIFY(!c.busy());
        QVERIFY(m_fake.load()->frames().empty());
    }
    void aModelConfirmedEarlierDoesNotAskAgain() {
        m_pid = 0x00B7;
        KeyboardController c(factory(), 0);
        c.setConfirmedModels({0x00B7});
        QTRY_VERIFY(m_fake.load()); // the worker creates the fake
        QSignalSpy asked(&c, &KeyboardController::confirmationNeeded);
        c.applyPerKey(&redEditor());
        QTRY_COMPARE(m_fake.load()->frames().size(), std::size_t(1));
        QCOMPARE(asked.count(), 0);
    }
    void verifiedModelsAndEffectsNeverAsk() {
        KeyboardController v(factory(), 0); // 00c4, verified
        QTRY_VERIFY(m_fake.load());
        QSignalSpy askedV(&v, &KeyboardController::confirmationNeeded);
        v.applyPerKey(&redEditor());
        QTRY_COMPARE(m_fake.load()->frames().size(), std::size_t(1));
        QCOMPARE(askedV.count(), 0);

        m_pid = 0x00B7;
        FakeBackend *first = m_fake.load();
        KeyboardController u(factory(), 0);
        QTRY_VERIFY(m_fake.load() != first);
        QSignalSpy askedU(&u, &KeyboardController::confirmationNeeded);
        u.applyEffect(int(proto::Mode::Wave), Qt::red, false, 2, 2); // the keyboard's own effects are fine
        QTRY_COMPARE(m_fake.load()->applied().size(), std::size_t(1));
        QCOMPARE(askedU.count(), 0);
    }
    // ---- a ready-made report for an issue ----------------------------------------------------------------
    // The text follows the sections of .github/ISSUE_TEMPLATE/keyboard-report.md and says nothing about the user's machine
    // beyond the system version: no paths, no names, no report contents.
    void theIssueReportFillsEverySectionOfTheIssueTemplate() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(!c.deviceName().isEmpty());
        c.apply(Qt::red, 2);
        QTRY_VERIFY(!c.busy());
        const QString report = c.issueReport();
        // every bold heading of the template appears, so the template and the generator cannot drift apart
        QFile templateFile(QStringLiteral(CCP_SOURCE_DIR "/.github/ISSUE_TEMPLATE/keyboard-report.md"));
        QVERIFY(templateFile.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(templateFile.readAll());
        const QRegularExpression heading(R"(^\*\*([^*]+?)\*\*)", QRegularExpression::MultilineOption); // a section starts a line
        QStringList headings;
        for (auto it = heading.globalMatch(text); it.hasNext();) headings << it.next().captured(1).trimmed();
        QVERIFY(headings.size() >= 5);
        for (const QString &h : headings) {
            QVERIFY2(report.contains("**" + h.split(" (").first().trimmed()), qPrintable("missing section: " + h));
        }
        QVERIFY(report.contains("MX BOARD 2.0S FL RGB"));
        QVERIFY(report.contains("046a:00c4"));
        QVERIFY(report.contains("verified"));
        QVERIFY(report.contains(QCoreApplication::applicationVersion()));
    }
    void theReportSaysWhatWasTriedAndWhatWentWrong() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::ProtocolError)});
        c.applyEffect(int(proto::Mode::Wave), Qt::red, false, 2, 2);
        QTRY_VERIFY(c.problem());
        const QString report = c.issueReport();
        QVERIFY2(report.contains("Wave"), qPrintable(report));
        QVERIFY(report.contains(c.errorText()));
        QVERIFY(report.contains("ProtocolError"));
        QVERIFY(report.contains("Loose checking: off"));
        c.enableLooseEcho();
        QTRY_VERIFY(!c.busy());
        QVERIFY(c.issueReport().contains("Loose checking: on"));
    }
    void theReportListsTheCherryUsbDevicesLikeLsusbSoTheUserNeedsToRunNothing() {
        QTemporaryDir tmp;
        const QString dev = tmp.path() + "/1-2";
        QDir().mkpath(dev);
        for (const auto &[name, value] : std::vector<std::pair<QString, QString>>{{"idVendor", "046a"}, {"idProduct", "00c4"}, {"busnum", "1"},
                                                                                {"devnum", "5"}, {"manufacturer", "Cherry GmbH"},
                                                                                {"product", "CHERRY MX BOARD 2.0S FL RGB"}, {"serial", "SECRET-0042"}}) {
            QFile f(dev + "/" + name);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(value.toUtf8() + "\n");
        }
        KeyboardController c(factory(), 0);
        c.setUsbSysfsRoot(tmp.path());
        QTRY_VERIFY(!c.deviceName().isEmpty());
        const QString report = c.issueReport();
        QVERIFY2(report.contains("Bus 001 Device 005: ID 046a:00c4 Cherry GmbH CHERRY MX BOARD 2.0S FL RGB"), qPrintable(report));
        QVERIFY(!report.contains("SECRET-0042")); // serial numbers identify one unit
        QVERIFY(!report.contains("please paste it here")); // nothing is left for the user to do
    }
    void ifNothingCanBeReadTheReportSaysWhatToRunInstead() {
        KeyboardController c(factory(), 0);
        c.setUsbSysfsRoot("/definitely/not/there");
        QTRY_VERIFY(!c.deviceName().isEmpty());
        QVERIFY(c.issueReport().contains("lsusb -d 046a:"));
        QVERIFY(c.issueReport().contains("could not be read"));
    }
    void theReportTellsHowTheKeyTableWasRead() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(!c.deviceName().isEmpty());
        QTRY_VERIFY(c.issueReport().contains("Key table: read once"));
    }
    void theReportNeverContainsTheUsersHomeFolderOrMachineName() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(!c.deviceName().isEmpty());
        const QString report = c.issueReport();
        QVERIFY(!report.contains(QDir::homePath()));
        QVERIFY(!report.contains(QSysInfo::machineHostName()));
        QVERIFY(!report.contains(qgetenv("USER")) || qgetenv("USER").isEmpty());
    }
    void theReportCanBeCopiedToTheClipboard() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(!c.deviceName().isEmpty());
        c.copyIssueReport();
        QCOMPARE(QGuiApplication::clipboard()->text(), c.issueReport());
    }
    // ---- strict by default; loose checking is the user's explicit, risky choice ---------------------------
    void anUnexpectedAnswerOffersLooseCheckingButOtherFailuresDoNot() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::ProtocolError)});
        c.apply(Qt::red, 2);
        QTRY_VERIFY(c.problem());
        QVERIFY(c.canTryLoose());
        QVERIFY(!c.looseEcho()); // never on by itself
        QTRY_VERIFY(!c.busy());
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::IoError)});
        c.apply(Qt::red, 2);
        QTRY_VERIFY(!c.canTryLoose()); // a broken connection is not an echo problem
    }
    void enablingLooseCheckingRetriesWhatFailedAndSaysItIsOn() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        m_fake.load()->script({fake::failWhileStrict()}); // a keyboard whose echo is not byte for byte what was sent
        c.apply(Qt::red, 2);
        QTRY_VERIFY(c.canTryLoose());
        QVERIFY(m_fake.load()->applied().empty());
        QSignalSpy changed(&c, &KeyboardController::looseChanged);
        c.enableLooseEcho();
        QVERIFY(c.looseEcho());
        QTRY_COMPARE(m_fake.load()->applied().size(), std::size_t(1)); // the failed request went out again
        QTRY_VERIFY(!c.problem());
        QVERIFY(!c.canTryLoose());
        QVERIFY(changed.count() >= 1);
    }
    void switchingBackToStrictAppliesAgain() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        m_fake.load()->script({fake::failWhileStrict()});
        c.apply(Qt::red, 2);
        QTRY_VERIFY(c.canTryLoose());
        c.enableLooseEcho();
        QTRY_COMPARE(m_fake.load()->applied().size(), std::size_t(1));
        QTRY_VERIFY(!c.busy());
        c.disableLooseEcho();
        QVERIFY(!c.looseEcho());
        c.apply(Qt::green, 2);
        QTRY_VERIFY(c.problem()); // strict again: the mismatch is refused
        QCOMPARE(m_fake.load()->applied().size(), std::size_t(1));
    }
    void looseCheckingBelongsToTheModelItWasAllowedFor() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        m_fake.load()->script({fake::failWhileStrict()});
        c.apply(Qt::red, 2);
        QTRY_VERIFY(c.canTryLoose());
        c.enableLooseEcho();
        QTRY_VERIFY(!c.busy());
        QVERIFY(c.looseEcho());
        m_fake.load()->setDevice({0x046a, 0x00B7}); // another model appears
        c.reconnect();
        QTRY_VERIFY(!c.looseEcho()); // it does not inherit the risky setting
    }
    // ---- more than one keyboard ------------------------------------------------------------------------
    void oneKeyboardIsListedAndNoChoiceIsNeeded() {
        KeyboardController c(factory(), 0);
        QTRY_COMPARE(c.devices().size(), 1);
        QCOMPARE(c.devices().at(0).toMap().value("name").toString(), QString("MX BOARD 2.0S FL RGB"));
    }
    void severalKeyboardsAreListedByModelNameAndPort() {
        m_available = {{0x046a, 0x00C4, "port-a"}, {0x046a, 0x00B7, "port-b"}};
        KeyboardController c(factory(), 0);
        QTRY_COMPARE(c.devices().size(), 2);
        const QVariantMap second = c.devices().at(1).toMap();
        QCOMPARE(second.value("name").toString(), QString("MX BOARD 8.0 TKL RGB"));
        QCOMPARE(second.value("port").toString(), QString("port-b"));
        QVERIFY(second.value("label").toString().contains("port-b")); // two of one model stay distinguishable
    }
    void selectingAKeyboardConnectsToThatOneAndReadsItsLayoutAgain() {
        m_available = {{0x046a, 0x00C4, "port-a"}, {0x046a, 0x00B7, "port-b"}};
        KeyboardController c(factory(), 0);
        QSignalSpy layouts(&c, &KeyboardController::layoutChanged);
        QTRY_COMPARE(c.deviceName(), QString("MX BOARD 2.0S FL RGB")); // the first, until chosen otherwise
        QTRY_COMPARE(layouts.count(), 1);
        c.selectDevice("port-b");
        QTRY_COMPARE(c.deviceName(), QString("MX BOARD 8.0 TKL RGB"));
        QCOMPARE(c.selectedPort(), QString("port-b"));
        QTRY_COMPARE(layouts.count(), 2); // another keyboard: its own key table
    }
    void aWriteGoesToTheSelectedKeyboard() {
        m_available = {{0x046a, 0x00C4, "port-a"}, {0x046a, 0x00B7, "port-b"}};
        KeyboardController c(factory(), 0);
        QTRY_COMPARE(c.devices().size(), 2);
        c.selectDevice("port-b");
        QTRY_COMPARE(c.deviceName(), QString("MX BOARD 8.0 TKL RGB"));
        c.setConfirmedModels({0x00B7}); // not what this test is about
        c.applyPerKey(&redEditor());
        QTRY_COMPARE(m_fake.load()->frames().size(), std::size_t(1));
        QCOMPARE(m_fake.load()->device()->port, std::string("port-b"));
    }
    void ifTheSelectedKeyboardIsUnpluggedNothingIsWrittenToTheOtherOne() {
        m_available = {{0x046a, 0x00C4, "port-a"}, {0x046a, 0x00B7, "port-b"}};
        KeyboardController c(factory(), 0);
        QTRY_COMPARE(c.devices().size(), 2);
        c.selectDevice("port-b");
        QTRY_COMPARE(c.deviceName(), QString("MX BOARD 8.0 TKL RGB"));
        m_fake.load()->setAvailableDevices({{0x046a, 0x00C4, "port-a"}}); // b is unplugged, a is still there
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::IoError)}); // the open connection to b breaks
        c.applyEffect(int(proto::Mode::Wave), Qt::red, false, 2, 2);
        QTRY_VERIFY(!c.busy());
        c.applyEffect(int(proto::Mode::Wave), Qt::blue, false, 2, 2); // retried: must not land on keyboard a
        QTRY_VERIFY(!c.busy());
        QVERIFY(m_fake.load()->applied().empty());
        QVERIFY2(c.errorText().contains("selected") || !c.connected(), qPrintable(c.errorText()));
    }
    // ---- a key table that looks odd for a known model is read a second time ------------------------------
    static KeyTable realTable() { return *parseKeyTable(testdata::kInfo00c4, testdata::kKeymap00c4, testdata::kIndexes00c4); }
    static KeyTable withWChangedTo(std::uint8_t code) {
        KeyTable t = realTable();
        t.entries[14].code = code; // slot 14 is the W key on the 00c4: now a usage we do not know
        return t;
    }
    DrawnLayout firstLayoutOf(std::vector<std::optional<KeyTable>> reads, int *readCount = nullptr) {
        m_sequence = std::move(reads); // given to the fake as it is created, before the first connection reads anything
        KeyboardController c(factory(), 0);
        QSignalSpy spy(&c, &KeyboardController::layoutChanged);
        (void)QTest::qWaitFor([&] { return spy.count() >= 1; }, 5000);
        if (readCount && m_fake.load()) *readCount = m_fake.load()->keyTableReads();
        m_sequence.clear();
        return spy.isEmpty() ? DrawnLayout{} : spy.at(0).at(0).value<DrawnLayout>();
    }
    void aCleanTableOfAKnownModelIsReadOnce() {
        int reads = 0;
        const DrawnLayout l = firstLayoutOf({realTable()}, &reads);
        QVERIFY(l.fromKeyboard);
        QCOMPARE(reads, 1);
    }
    // Odd (or failed) first read: up to three reads in all, and the first table that comes up TWICE is the truth.
    void anOddTableIsReadAgainAndTwoEqualReadsWin() {
        int reads = 0;
        const DrawnLayout l = firstLayoutOf({withWChangedTo(0x99), realTable(), realTable()}, &reads);
        QCOMPARE(reads, 3);
        QVERIFY(l.fromKeyboard);
        QCOMPARE(l.hiddenKeys, std::size_t(0)); // the good table came up twice
    }
    void twoEqualReadsWinEvenWhenTheyAreTheOddOne() {
        int reads = 0;
        const DrawnLayout l = firstLayoutOf({withWChangedTo(0x99), realTable(), withWChangedTo(0x99)}, &reads);
        QCOMPARE(reads, 3);
        QVERIFY(l.fromKeyboard);
        QCOMPARE(l.hiddenKeys, std::size_t(1)); // the keyboard says it twice: believed
    }
    void ifTheSecondReadAgreesWithTheFirstThereIsNoThirdRead() {
        int reads = 0;
        const DrawnLayout l = firstLayoutOf({withWChangedTo(0x99), withWChangedTo(0x99)}, &reads);
        QCOMPARE(reads, 2);
        QVERIFY(l.fromKeyboard);
        QCOMPARE(l.hiddenKeys, std::size_t(1));
    }
    void ifNoTwoOfThreeReadsAgreeTheTableCannotBeTrusted() {
        int reads = 0;
        const DrawnLayout l = firstLayoutOf({withWChangedTo(0x99), withWChangedTo(0x98), withWChangedTo(0x97)}, &reads);
        QCOMPARE(reads, 3);
        QVERIFY(!l.fromKeyboard); // the full 00c4 drawing, not a guess
    }
    void aFailedFirstReadNeedsTwoEqualReadsAfterwards() {
        int reads = 0;
        const DrawnLayout l = firstLayoutOf({std::nullopt, realTable(), realTable()}, &reads);
        QCOMPARE(reads, 3);
        QVERIFY(l.fromKeyboard);
        reads = 0;
        const DrawnLayout once = firstLayoutOf({std::nullopt, realTable(), std::nullopt}, &reads); // only one good read
        QCOMPARE(reads, 3);
        QVERIFY(!once.fromKeyboard);
    }
    void aModelWithoutAReferenceIsNotReadTwiceWhenItLooksFine() {
        m_pid = 0x00B7;
        int reads = 0;
        const DrawnLayout l = firstLayoutOf({withWChangedTo(0x99)}, &reads); // nothing to compare it with
        QCOMPARE(reads, 1);
        QVERIFY(l.fromKeyboard);
    }
    // ---- per-key pictures need to know the keyboard's own slots --------------------------------------------
    void anUnverifiedBoardWhoseKeyTableCannotBeReadGetsNoPerKeyPicture() {
        m_pid = 0x00B7;
        m_withTable = false;
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        QSignalSpy asked(&c, &KeyboardController::confirmationNeeded);
        c.applyPerKey(&redEditor());
        QTRY_VERIFY(!c.busy());
        QTRY_VERIFY(c.errorText().contains("key table"));
        QVERIFY(m_fake.load()->frames().empty());
        QCOMPARE(asked.count(), 0); // nothing to confirm: it would not be sent anyway
        c.applyEffect(int(proto::Mode::Wave), Qt::red, false, 2, 2); // the keyboard's own effects do not need slots
        QTRY_COMPARE(m_fake.load()->applied().size(), std::size_t(1));
    }
    void theVerified00c4NeedsNoTableForItsConfirmedSlots() {
        m_withTable = false; // 00c4: its slots were confirmed by eye, a failed table read does not matter
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        c.applyPerKey(&redEditor());
        QTRY_COMPARE(m_fake.load()->frames().size(), std::size_t(1));
    }
    // ---- a picture that fails half way (the keyboard may show a mix of two pictures) ------------------------
    // Retried while the keyboard is still there; then the lights are switched off with a known effect packet and the user
    // is told. All of this is simulated: nobody makes a real keyboard fail half way on purpose.
    void aHalfWrittenPictureIsRetriedAndThenSucceeds() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        m_fake.load()->script({fake::failNext(fake::Op::ApplyFrame, 1, ErrorCode::PartialFrame)});
        c.applyPerKey(&redEditor());
        QTRY_COMPARE(m_fake.load()->frames().size(), std::size_t(1));
        QTRY_VERIFY(!c.busy());
        QVERIFY(!c.problem());
        QVERIFY(m_fake.load()->applied().empty()); // nothing was switched off
        QVERIFY(!c.canRetry());
    }
    void threeRetriesAreAllowed() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        m_fake.load()->script({fake::failNext(fake::Op::ApplyFrame, 3, ErrorCode::PartialFrame)}); // the first try and two retries fail, the third retry works
        c.applyPerKey(&redEditor());
        QTRY_COMPARE(m_fake.load()->frames().size(), std::size_t(1));
        QTRY_VERIFY(!c.busy());
        QVERIFY(!c.problem());
        QVERIFY(m_fake.load()->applied().empty());
    }
    void whenTheRetriesFailTheLightsAreSwitchedOffAndTheUserIsTold() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        m_fake.load()->script({fake::failNext(fake::Op::ApplyFrame, 4, ErrorCode::PartialFrame)}); // the first try and all three retries
        c.applyPerKey(&redEditor());
        QTRY_VERIFY(c.problem());
        QTRY_VERIFY(!c.busy());
        QVERIFY(m_fake.load()->frames().empty());
        const auto applied = m_fake.load()->applied();
        QCOMPARE(applied.size(), std::size_t(1));      // exactly one off effect, not a pile of them
        QCOMPARE(applied[0].mode, proto::Mode::Static);
        QCOMPARE(applied[0].brightness, proto::Brightness::Off);
        QVERIFY(applied[0].color == Rgb{});
        QVERIFY2(c.errorText().contains("switched off"), qPrintable(c.errorText()));
        QVERIFY(c.canRetry()); // the user can press Retry
    }
    void ifTheLightsCannotBeSwitchedOffEitherTheUserIsToldThat() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        m_fake.load()->script({fake::failNext(fake::Op::ApplyFrame, 4, ErrorCode::PartialFrame),
                               fake::failAlways(fake::Op::ApplyEffect, ErrorCode::IoError)});
        c.applyPerKey(&redEditor());
        QTRY_VERIFY(c.problem());
        QTRY_VERIFY(!c.busy());
        QVERIFY(m_fake.load()->applied().empty());
        QVERIFY2(c.errorText().contains("could not be switched off"), qPrintable(c.errorText()));
    }
    void aKeyboardThatDisappearsMidwayIsNotRetriedAndNothingIsWritten() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        m_fake.load()->script({fake::failNext(fake::Op::ApplyFrame, 1, ErrorCode::PartialFrame, [](FakeBackend &b) { b.setDevicePresent(false); })}); // unplugged right after
        c.applyPerKey(&redEditor());
        QTRY_VERIFY(c.problem());
        QTRY_VERIFY(!c.busy());
        QVERIFY(m_fake.load()->frames().empty());
        QVERIFY(m_fake.load()->applied().empty());
        QVERIFY2(c.errorText().contains("disconnected"), qPrintable(c.errorText()));
    }
    void aRetryOnAnotherModelIsRefusedAndNothingMoreIsWrittenToIt() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        m_fake.load()->script({fake::failNext(fake::Op::ApplyFrame, 1, ErrorCode::PartialFrame, [](FakeBackend &b) { b.setDevice({0x046a, 0x00B8}); })}); // swapped meanwhile
        c.applyPerKey(&redEditor());
        QTRY_VERIFY(c.problem());
        QTRY_VERIFY(!c.busy());
        QVERIFY(m_fake.load()->frames().empty());
        QVERIFY(m_fake.load()->applied().empty()); // not even the "lights off": that is another board now
        QVERIFY2(c.errorText().contains("not implemented"), qPrintable(c.errorText()));
    }
    void aRetryOnAnUnverifiedModelStopsAndAsks() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        QSignalSpy asked(&c, &KeyboardController::confirmationNeeded);
        m_fake.load()->script({fake::failNext(fake::Op::ApplyFrame, 1, ErrorCode::PartialFrame, [](FakeBackend &b) { b.setDevice({0x046a, 0x00B7}); })});
        c.applyPerKey(&redEditor());
        QTRY_COMPARE(asked.count(), 1);
        QTRY_VERIFY(!c.busy());
        QVERIFY(m_fake.load()->frames().empty());
        QVERIFY(m_fake.load()->applied().empty());
    }
    // ---- the paths that used to get past a UI-side check ------------------------------------------------
    void applyingBeforeTheModelIsKnownStillAsksWhenTheBoardAppears() {
        m_pid = 0x00B7;
        m_present = false; // nothing plugged in yet: the controller does not know the model
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(!c.connected());
        QSignalSpy asked(&c, &KeyboardController::confirmationNeeded);
        c.applyPerKey(&redEditor());
        QTRY_VERIFY(!c.busy());
        QVERIFY(c.canRetry());
        m_fake.load()->setDevicePresent(true); // the unverified board is plugged in
        c.retry();
        QTRY_COMPARE(asked.count(), 1);
        QTRY_VERIFY(!c.busy());
        QVERIFY(m_fake.load()->frames().empty());
    }
    void aBoardSwappedForAnUnverifiedOneBetweenTwoAppliesAsks() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(m_fake.load());
        c.applyPerKey(&redEditor()); // a verified 00c4
        QTRY_COMPARE(m_fake.load()->frames().size(), std::size_t(1));
        QTRY_VERIFY(!c.busy());
        m_fake.load()->setDevice({0x046a, 0x00B7}); // swapped: the controller still shows the old model
        QSignalSpy asked(&c, &KeyboardController::confirmationNeeded);
        c.applyPerKey(&redEditor());
        QTRY_COMPARE(asked.count(), 1);
        QTRY_VERIFY(!c.busy());
        QCOMPARE(m_fake.load()->frames().size(), std::size_t(1)); // nothing new was written
    }
    void aDeviceThatCannotBeIdentifiedIsRefused() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        m_fake.load()->setDeviceKnown(false);
        c.applyPerKey(&redEditor());
        c.applyEffect(int(proto::Mode::Wave), Qt::red, false, 2, 2);
        QTRY_VERIFY(!c.busy());
        QTRY_VERIFY(c.errorText().contains("identif"));
        QVERIFY(m_fake.load()->frames().empty());
        QVERIFY(m_fake.load()->applied().empty());
    }
    void aFailedWriteIsNotRetriedOntoADifferentModel() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::IoError)});
        c.applyPerKey(&redEditor());
        QTRY_VERIFY(c.canRetry());
        m_fake.load()->setDevice({0x046a, 0x00B7});
        c.reconnect();
        QTRY_VERIFY(!c.canRetry()); // the old picture belonged to the other board
    }
    void aRefusedWriteLeavesNothingToRetry() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(c.connected());
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::IoError)});
        c.apply(Qt::red, 2);
        QTRY_VERIFY(c.canRetry());
        m_fake.load()->setDevice({0x046a, 0x00B8}); // now a board that is refused
        c.apply(Qt::green, 2);
        QTRY_VERIFY(!c.busy());
        QVERIFY(!c.canRetry());
    }
    void aWaitingPictureIsDroppedAndTheDialogToldWhenTheKeyboardGoesAway() {
        m_pid = 0x00B7;
        KeyboardController c(factory(), 20);
        QTRY_COMPARE(c.deviceStatus(), QString("not verified"));
        QSignalSpy asked(&c, &KeyboardController::confirmationNeeded);
        QSignalSpy cancelled(&c, &KeyboardController::confirmationCancelled);
        c.applyPerKey(&redEditor());
        QTRY_COMPARE(asked.count(), 1);
        m_fake.load()->setDevicePresent(false);
        QTRY_VERIFY(!c.connected());
        QTRY_COMPARE(cancelled.count(), 1);
        m_fake.load()->setDevicePresent(true);
        QTRY_VERIFY(c.connected());
        c.confirmUnverified(); // the question belonged to the old connection
        QTRY_VERIFY(!c.busy());
        QVERIFY(m_fake.load()->frames().empty());
    }
    void busySignalsToggle() {
        KeyboardController c(factory(), 0);
        QTRY_VERIFY(!c.busy());
        QSignalSpy spy(&c, &KeyboardController::busyChanged);
        c.apply(Qt::red, 4);
        QTRY_VERIFY(!c.busy());
        QCOMPARE(spy.count(), 2); // true, then false
    }
};

QTEST_MAIN(TstKeyboardController)
#include "tst_keyboard_controller.moc"
