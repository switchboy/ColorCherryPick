#include <QtTest>

#include "app/EffectCatalog.h"
#include "app/PreviewAnimator.h"

using namespace ccp;

class TstPreviewAnimator : public QObject {
    Q_OBJECT
private slots:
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
