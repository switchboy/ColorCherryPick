#include <QtTest>

#include "app/EffectCatalog.h"
#include "app/StartValues.h"

using namespace ccp;

class TstStartValues : public QObject {
    Q_OBJECT
    EffectCatalog catalog;

    static int indexOfMode(const EffectCatalog &c, proto::Mode m) {
        for (int i = 0; i < c.modes().size(); ++i)
            if (c.modes().at(i).toMap().value("mode").toInt() == int(m)) return i;
        return -1;
    }

private slots:
    void nothingSavedGivesTheDefaults() {
        const StartValues v = startValuesFrom(SavedState{}, catalog, 0, false);
        QCOMPARE(v.modeIndex, 0);
        QCOMPARE(v.color, QColor("#00ff00"));
        QVERIFY(!v.rainbow);
        QCOMPARE(v.speedSlider, 2);
        QCOMPARE(v.brightness, 3);
        QVERIFY(!v.perKey);
        QVERIFY(!v.restored);
    }
    void aSavedEffectFillsTheControls() {
        SavedState s;
        proto::Effect e;
        e.mode = proto::Mode::Ripples;
        e.color = {0x11, 0x22, 0x33};
        e.rainbow = true;
        e.speed = proto::Speed::Fast; // firmware value 1
        e.brightness = proto::Brightness::Full;
        s.effect = e;
        s.lastKind = "effect";
        const StartValues v = startValuesFrom(s, catalog, 0, false);
        QCOMPARE(v.modeIndex, indexOfMode(catalog, proto::Mode::Ripples));
        QCOMPARE(v.color, QColor(0x11, 0x22, 0x33));
        QVERIFY(v.rainbow);
        QCOMPARE(v.speedSlider, 3);     // the slider counts slow to fast: Fast (1) is 4 - 1
        QCOMPARE(v.brightness, 4);
        QVERIFY(!v.perKey);
        QVERIFY(v.restored);
    }
    void everySpeedRoundTripsThroughTheSliderInversion() {
        for (int firmware = 0; firmware <= 4; ++firmware) {
            SavedState s;
            proto::Effect e;
            e.speed = static_cast<proto::Speed>(firmware);
            s.effect = e;
            s.lastKind = "effect";
            QCOMPARE(startValuesFrom(s, catalog, 0, false).speedSlider, 4 - firmware);
        }
    }
    void aSavedPerKeyPictureStartsOnThePerKeyTabWithItsBrightness() {
        SavedState s;
        FrameRequest f;
        f.brightness = proto::Brightness::Low;
        s.frame = f;
        s.lastKind = "perkey";
        const StartValues v = startValuesFrom(s, catalog, 0, false);
        QVERIFY(v.perKey);
        QCOMPARE(v.brightness, 1);
        QVERIFY(v.restored);
    }
    void theLastKindDecidesWhenBothAreSaved() {
        SavedState s;
        proto::Effect e;
        e.brightness = proto::Brightness::High;
        s.effect = e;
        FrameRequest f;
        f.brightness = proto::Brightness::Low;
        s.frame = f;
        s.lastKind = "effect";
        const StartValues v = startValuesFrom(s, catalog, 0, false);
        QVERIFY(!v.perKey);
        QCOMPARE(v.brightness, 3); // the effect's, not the picture's
    }
    void theCommandLineCanForceThePerKeyTab() {
        QVERIFY(startValuesFrom(SavedState{}, catalog, 0, true).perKey);
    }
    void aRequestedModeIndexIsKeptWhenNothingIsSaved() {
        QCOMPARE(startValuesFrom(SavedState{}, catalog, 5, false).modeIndex, 5);
    }
};

QTEST_MAIN(TstStartValues)
#include "tst_start_values.moc"
