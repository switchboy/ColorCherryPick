#include <QtTest>

#include "app/EffectCatalog.h"
#include "app/PreviewAnimator.h"
#include "core/Layout.h"

using namespace ccp;

class TstPreviewAnimator : public QObject {
    Q_OBJECT
private slots:
    void aSmallerLayoutShrinksTheBoxAndBlanksHiddenKeys() {
        PreviewAnimator a;
        QCOMPARE(a.width(), kPreviewWidth);
        DrawnLayout l = fallbackLayout();
        l.visible[0] = false;
        l.bounds = LayoutBounds{0, 0, 18.25, kPreviewHeight};
        a.setLayout(l);
        QCOMPARE(a.width(), 18.25);
        QCOMPARE(a.visibleKeys().at(0).toBool(), false);
        QCOMPARE(a.visibleKeys().at(1).toBool(), true);
        QCOMPARE(a.colors().at(0).value<QColor>(), QColor::fromRgbF(0, 0, 0));
    }
    void aPressOnAKeyTheKeyboardDoesNotHaveIsIgnored() {
        PreviewAnimator a(33, 100000, 100000); // no automatic demo press
        a.setMode(int(proto::Mode::SingleKey));
        DrawnLayout l = fallbackLayout();
        const std::size_t w = *previewKeyIndexByHid(0x1A);
        l.visible[w] = false;
        a.setLayout(l);
        a.press(static_cast<int>(w));
        for (const QVariant &c : a.colors()) QCOMPARE(c.value<QColor>(), QColor::fromRgbF(0, 0, 0)); // nothing lit
        a.press(static_cast<int>(*previewKeyIndexByHid(0x04))); // a key it has
        bool anyLit = false;
        for (const QVariant &c : a.colors()) anyLit = anyLit || c.value<QColor>() != QColor::fromRgbF(0, 0, 0);
        QVERIFY(anyLit);
    }
    void exposesOneColourPerKey() {
        PreviewAnimator a;
        QCOMPARE(a.keys().size(), int(previewKeys().size()));
        QCOMPARE(a.colors().size(), a.keys().size());
    }
    void staticModeShowsTheColourScaledByBrightness() {
        PreviewAnimator a;
        a.setMode(int(proto::Mode::Static));
        a.setColor(QColor(200, 100, 0));
        a.setBrightness(4);
        QCOMPARE(a.colors().first().value<QColor>(), QColor(200, 100, 0));
        a.setBrightness(0);
        QCOMPARE(a.colors().first().value<QColor>(), QColor(0, 0, 0));
    }
    void invalidModeIsIgnored() {
        PreviewAnimator a;
        a.setMode(int(proto::Mode::Wave));
        a.setMode(int(proto::Mode::Custom));
        a.setMode(1234);
        QCOMPARE(a.mode(), int(proto::Mode::Wave));
    }
    void parameterChangesNotifyOnce() {
        PreviewAnimator a;
        QSignalSpy spy(&a, &PreviewAnimator::paramsChanged);
        a.setSpeed(3);
        a.setSpeed(3); // unchanged
        QCOMPARE(spy.count(), 1);
        a.setSpeed(99); // clamped to 4, a change
        QCOMPARE(a.speed(), 4);
    }
    void clickingAKeyInSingleKeyModeLightsIt() {
        PreviewAnimator a;
        a.setMode(int(proto::Mode::SingleKey));
        a.setColor(QColor(255, 0, 0));
        a.setBrightness(4);
        for (const QVariant &c : a.colors()) QCOMPARE(c.value<QColor>(), QColor(0, 0, 0));
        a.press(10);
        QCOMPARE(a.colors().at(10).value<QColor>().red(), 255);
        QCOMPARE(a.colors().at(11).value<QColor>(), QColor(0, 0, 0));
    }
    void pressesOutOfRangeAreIgnored() {
        PreviewAnimator a;
        a.setMode(int(proto::Mode::Ripples));
        a.press(-1);
        a.press(100000);
        for (const QVariant &c : a.colors()) QCOMPARE(c.value<QColor>(), QColor(0, 0, 0));
    }
    void switchingModeForgetsOldPresses() {
        PreviewAnimator a;
        a.setMode(int(proto::Mode::SingleKey));
        a.press(5);
        a.setMode(int(proto::Mode::Ripples));
        for (const QVariant &c : a.colors()) QCOMPARE(c.value<QColor>(), QColor(0, 0, 0));
    }
    void runningStartsAndStopsTheTimerAndAnimates() {
        PreviewAnimator a(10);
        a.setMode(int(proto::Mode::Spectrum));
        QVERIFY(!a.running());
        QSignalSpy frames(&a, &PreviewAnimator::colorsChanged);
        QTest::qWait(60);
        QCOMPARE(frames.count(), 0); // stopped: no frames
        a.setRunning(true);
        QVERIFY(a.running());
        QTRY_VERIFY(frames.count() >= 3);
        a.setRunning(false);
        const int n = frames.count();
        QTest::qWait(60);
        QCOMPARE(frames.count(), n);
    }
    void framesThatChangeNothingAreNotAnnounced() {
        PreviewAnimator a(10);
        a.setMode(int(proto::Mode::Static));
        a.setRunning(true);
        QSignalSpy spy(&a, &PreviewAnimator::colorsChanged);
        QTest::qWait(150); // a dozen frames of a solid colour
        QCOMPARE(spy.count(), 0);
        a.setColor(QColor(10, 20, 30)); // a real change is announced
        QVERIFY(spy.count() >= 1);
    }
    void reactiveModeIsIdleUntilSomethingHappens() {
        PreviewAnimator a(10, 5000, 5000); // demo far away
        a.setMode(int(proto::Mode::Ripples));
        a.setRunning(true);
        QSignalSpy spy(&a, &PreviewAnimator::colorsChanged);
        QTest::qWait(120);
        QCOMPARE(spy.count(), 0);
        a.press(3);
        QVERIFY(spy.count() >= 1);
    }

    // --- automatic demo press for reactive effects -----------------------------------
    void reactiveModeDemosAPressOnTheGKeyAfterAChange() {
        PreviewAnimator a(10, 20, 5000);
        a.setMode(int(proto::Mode::SingleKey));
        a.setColor(QColor(255, 0, 0));
        a.setBrightness(4);
        a.setRunning(true);
        QTRY_VERIFY(a.demoCount() >= 1);
        QVERIFY(a.colors().at(int(previewDemoKeyIndex())).value<QColor>().red() > 0);
        QCOMPARE(a.colors().at(0).value<QColor>(), QColor(0, 0, 0)); // only the G key
    }
    void aBurstOfChangesGivesOneDemo() {
        PreviewAnimator a(10, 80, 5000);
        a.setMode(int(proto::Mode::Ripples));
        a.setRunning(true);
        for (int i = 0; i < 30; ++i) { // like dragging the colour picker
            a.setColor(QColor(i * 8, 0, 0));
            QTest::qWait(5);
        }
        QCOMPARE(a.demoCount(), 0); // each change restarted the wait
        QTRY_COMPARE(a.demoCount(), 1);
        QTest::qWait(150);
        QCOMPARE(a.demoCount(), 1); // and the long gap means no repeat yet
    }
    void noDemoForModesThatDoNotNeedKeys() {
        PreviewAnimator a(10, 20, 20);
        a.setMode(int(proto::Mode::Wave));
        a.setRunning(true);
        a.setSpeed(1);
        QTest::qWait(200);
        QCOMPARE(a.demoCount(), 0);
    }
    void noDemoWhileNotRunning() {
        PreviewAnimator a(10, 20, 20);
        a.setMode(int(proto::Mode::Radiation));
        a.setSpeed(1);
        QTest::qWait(150);
        QCOMPARE(a.demoCount(), 0);
        a.setRunning(true); // becoming visible starts the demo
        QTRY_VERIFY(a.demoCount() >= 1);
    }
    void stoppingCancelsAPendingDemo() {
        PreviewAnimator a(10, 80, 20);
        a.setMode(int(proto::Mode::Ripples));
        a.setRunning(true);
        a.setRunning(false);
        QTest::qWait(200);
        QCOMPARE(a.demoCount(), 0);
    }
    void demoRepeatsWhileTheModeStaysReactive() {
        PreviewAnimator a(10, 10, 0);
        a.setMode(int(proto::Mode::Ripples));
        a.setSpeed(0); // fastest, so a round is about 1.4 s
        a.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(a.demoCount() >= 2, 5000);
        const int n = a.demoCount();
        a.setMode(int(proto::Mode::Wave)); // no longer reactive: the repeating stops
        QTest::qWait(1800);
        QCOMPARE(a.demoCount(), n);
    }
    void catalogMirrorsTheCoreTable() {
        EffectCatalog c;
        QCOMPARE(c.modes().size(), 10);
        const QVariantMap first = c.modes().first().toMap();
        QCOMPARE(first["name"].toString(), QString("Static"));
        QVERIFY(first["usesColor"].toBool());
        bool sawReactive = false;
        for (const QVariant &v : c.modes()) sawReactive = sawReactive || v.toMap()["reactive"].toBool();
        QVERIFY(sawReactive);
    }
};

QTEST_MAIN(TstPreviewAnimator)
#include "tst_preview_animator.moc"
