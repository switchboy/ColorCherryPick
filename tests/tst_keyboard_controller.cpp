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
        KeyboardController c(factory());
        QTRY_VERIFY(c.connected());
        QVERIFY(!c.busy());
        QVERIFY(c.errorText().isEmpty());
    }
    void applySendsColorAndBrightness() {
        KeyboardController c(factory());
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
        KeyboardController c(factory());
        QTRY_VERIFY(c.connected());
        c.apply(Qt::red, 99);
        QTRY_VERIFY(!c.busy());
        QCOMPARE(m_fake.load()->applied().back().brightness, proto::Brightness::Full);
    }
    void missingDeviceReportsErrorAndRecovers() {
        m_present = false;
        KeyboardController c(factory());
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
        KeyboardController c(factory());
        QTRY_VERIFY(!c.busy());
        m_fake.load()->setDevicePresent(true);
        c.apply(Qt::green, 2);
        QTRY_VERIFY(!c.busy());
        QVERIFY(c.connected());
        QCOMPARE(m_fake.load()->applied().size(), std::size_t(1));
    }
    void ioErrorMarksDisconnected() {
        KeyboardController c(factory());
        QTRY_VERIFY(c.connected());
        m_fake.load()->failNextApply(ErrorCode::IoError);
        c.apply(Qt::blue, 1);
        QTRY_VERIFY(!c.busy());
        QVERIFY(!c.connected());
        QVERIFY(!c.errorText().isEmpty());
    }
    void requestsWhileBusyKeepOnlyTheNewest() {
        KeyboardController c(factory());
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
    void busySignalsToggle() {
        KeyboardController c(factory());
        QTRY_VERIFY(!c.busy());
        QSignalSpy spy(&c, &KeyboardController::busyChanged);
        c.apply(Qt::red, 4);
        QTRY_VERIFY(!c.busy());
        QCOMPARE(spy.count(), 2); // true, then false
    }
};

QTEST_MAIN(TstKeyboardController)
#include "tst_keyboard_controller.moc"
