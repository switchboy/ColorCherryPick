#include <QtTest>

#include <atomic>

#include "app/KeyboardController.h"
#include "backend/FakeBackend.h"

using namespace ccp;

class TstKeyboardController : public QObject {
    Q_OBJECT

    std::atomic<FakeBackend *> m_fake{nullptr};
    std::atomic<bool> m_present{true};

    KeyboardController::BackendFactory factory() {
        return [this] {
            auto fake = std::make_unique<FakeBackend>();
            fake->setDevicePresent(m_present);
            m_fake = fake.get();
            return fake;
        };
    }

private slots:
    void init() { m_fake = nullptr; m_present = true; }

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
        m_fake.load()->failNextApply(ErrorCode::IoError);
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
