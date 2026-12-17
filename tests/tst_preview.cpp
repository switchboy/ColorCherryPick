#include <QtTest>

#include "core/PreviewAnimation.h"

using namespace ccp;
using proto::Mode;

namespace {

PreviewParams params(Mode mode, Rgb color = {255, 0, 0}) {
    PreviewParams p;
    p.mode = mode;
    p.color = color;
    return p;
}
PreviewKey key(double x, double y, double w = 1) { return {x, y, w, 1}; }
bool isDark(Rgb c) { return c.r == 0 && c.g == 0 && c.b == 0; }
int level(Rgb c) { return c.r + c.g + c.b; }
const std::vector<PreviewPress> kNone;

} // namespace

class TstPreview : public QObject {
    Q_OBJECT
private slots:
    void layoutIsSaneAndInsideTheDrawing() {
        const auto &keys = previewKeys();
        QCOMPARE(keys.size(), std::size_t(74));
        for (const PreviewKey &k : keys) {
            QVERIFY(k.x - k.w / 2 >= -1e-9);
            QVERIFY(k.x + k.w / 2 <= kPreviewWidth + 1e-9);
            QVERIFY(k.y >= 0 && k.y <= kPreviewHeight);
        }
    }
    void staticIgnoresTimeAndPosition() {
        const PreviewParams p = params(Mode::Static, {1, 2, 3});
        QCOMPARE(previewKeyColor(p, key(1, 1), 0, kNone), (Rgb{1, 2, 3}));
        QCOMPARE(previewKeyColor(p, key(9, 4), 7.3, kNone), (Rgb{1, 2, 3}));
    }
    void spectrumIsInSyncAndCycles() {
        const PreviewParams p = params(Mode::Spectrum);
        QCOMPARE(previewKeyColor(p, key(1, 1), 2, kNone), previewKeyColor(p, key(12, 5), 2, kNone));
        QVERIFY(!(previewKeyColor(p, key(1, 1), 0, kNone) == previewKeyColor(p, key(1, 1), 3, kNone)));
    }
    void breathingFadesWholeKeyboardTogether() {
        const PreviewParams p = params(Mode::Breathing, {200, 0, 0});
        const Rgb dim = previewKeyColor(p, key(1, 1), 0, kNone);
        const Rgb bright = previewKeyColor(p, key(1, 1), 2, kNone); // half period at medium
        QVERIFY(level(bright) > level(dim) * 5);
        QCOMPARE(previewKeyColor(p, key(1, 1), 1, kNone), previewKeyColor(p, key(13, 4), 1, kNone));
    }
    void rollingMovesDownAndIgnoresColumn() {
        const PreviewParams p = params(Mode::Rolling);
        QCOMPARE(previewKeyColor(p, key(1, 2.5), 1, kNone), previewKeyColor(p, key(11, 2.5), 1, kNone));
        QVERIFY(!(previewKeyColor(p, key(1, 0.5), 1, kNone) == previewKeyColor(p, key(1, 3.5), 1, kNone)));
    }
    void rainbowWaveVariesAcrossColumnsNotRows() {
        PreviewParams p = params(Mode::Wave);
        p.rainbow = true;
        QVERIFY(!(previewKeyColor(p, key(1, 1.5), 1, kNone) == previewKeyColor(p, key(8, 1.5), 1, kNone)));
        QCOMPARE(previewKeyColor(p, key(5, 0.5), 1, kNone), previewKeyColor(p, key(5, 4.5), 1, kNone));
        QVERIFY(!(previewKeyColor(p, key(5, 0.5), 0, kNone) == previewKeyColor(p, key(5, 0.5), 1, kNone)));
    }
    void colouredWaveStaysInItsColour() {
        const PreviewParams p = params(Mode::Wave, {0, 0, 255});
        for (double t : {0.0, 0.7, 1.9}) {
            const Rgb c = previewKeyColor(p, key(4, 2.5), t, kNone);
            QCOMPARE(c.r, std::uint8_t(0));
            QCOMPARE(c.g, std::uint8_t(0));
        }
    }
    void curveAndScanLightSomeButNotAllKeys() {
        for (Mode m : {Mode::Curve, Mode::Scan}) {
            const PreviewParams p = params(m);
            bool lit = false, dark = false;
            for (const PreviewKey &k : previewKeys()) {
                (isDark(previewKeyColor(p, k, 1.0, kNone)) ? dark : lit) = true;
            }
            QVERIFY(lit);
            QVERIFY(dark);
        }
    }
    void radiationOnlyTouchesTheRowOfThePressedKey() {
        const PreviewParams p = params(Mode::Radiation);
        const std::vector<PreviewPress> presses = {{3.5, 1.5, 0.0}};
        // age 0.5 s, medium speed: front is 3 units out.
        QVERIFY(!isDark(previewKeyColor(p, key(6.5, 1.5), 0.5, presses)));  // on the front
        QVERIFY(isDark(previewKeyColor(p, key(3.5, 1.5), 0.5, presses)));   // dark behind the front
        QVERIFY(isDark(previewKeyColor(p, key(6.5, 3.5), 0.5, presses)));   // other row
    }
    void ripplesCoverAllRowsAndStayLit() {
        const PreviewParams p = params(Mode::Ripples);
        const std::vector<PreviewPress> presses = {{7.5, 2.5, 0.0}};
        // age 0.2 s: front is 2.4 units out.
        QVERIFY(!isDark(previewKeyColor(p, key(8.5, 2.5), 0.2, presses)));
        QVERIFY(isDark(previewKeyColor(p, key(0.5, 0.5), 0.2, presses)));
        // age 1 s: the front has passed the whole keyboard and everything stays lit.
        QVERIFY(!isDark(previewKeyColor(p, key(0.5, 0.5), 1.0, presses)));
        QVERIFY(!isDark(previewKeyColor(p, key(14.5, 5.5), 2.0, presses)));
        // after the timeout it is dark again.
        QVERIFY(isDark(previewKeyColor(p, key(7.5, 2.5), 3.2, presses)));
    }
    void singleKeyLightsOnlyThePressedKeyAndFadesSlowly() {
        const PreviewParams p = params(Mode::SingleKey);
        const std::vector<PreviewPress> presses = {{4.5, 2.5, 0.0}};
        const int fresh = level(previewKeyColor(p, key(4.5, 2.5), 0.0, presses));
        const int later = level(previewKeyColor(p, key(4.5, 2.5), 0.9, presses));
        QVERIFY(fresh > later && later > 0);
        QVERIFY(isDark(previewKeyColor(p, key(5.5, 2.5), 0.0, presses)));
        QVERIFY(isDark(previewKeyColor(p, key(4.5, 2.5), 2.0, presses)));
    }
    void reactiveModesAreDarkWithoutPresses() {
        for (Mode m : {Mode::Radiation, Mode::Ripples, Mode::SingleKey})
            QVERIFY(isDark(previewKeyColor(params(m), key(5, 2.5), 1.0, kNone)));
    }
    void fasterSpeedAdvancesTheRippleFurther() {
        PreviewParams slow = params(Mode::Ripples), fast = slow;
        slow.speed = proto::Speed::VerySlow;
        fast.speed = proto::Speed::VeryFast;
        const std::vector<PreviewPress> presses = {{7.5, 2.5, 0.0}};
        QVERIFY(isDark(previewKeyColor(slow, key(12.5, 2.5), 0.3, presses)));
        QVERIFY(!isDark(previewKeyColor(fast, key(12.5, 2.5), 0.3, presses)));
    }
    void brightnessFactorIsMonotonic() {
        QCOMPARE(previewBrightnessFactor(proto::Brightness::Off), 0.0);
        QCOMPARE(previewBrightnessFactor(proto::Brightness::Full), 1.0);
        double last = -1;
        for (int i = 0; i <= 4; ++i) {
            const double v = previewBrightnessFactor(static_cast<proto::Brightness>(i));
            QVERIFY(v > last);
            last = v;
        }
    }
    void pressLifetimes() {
        QCOMPARE(previewPressLifetime(Mode::Static, proto::Speed::Medium), 0.0);
        QVERIFY(previewPressLifetime(Mode::Ripples, proto::Speed::Medium) > 2.5);
        QVERIFY(previewPressLifetime(Mode::SingleKey, proto::Speed::Medium) >= 1.8);
    }
};

QTEST_APPLESS_MAIN(TstPreview)
#include "tst_preview.moc"
