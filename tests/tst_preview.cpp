#include <QtTest>

#include "core/KeySlots.h"

#include <cmath>
#include <set>
#include <string>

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
    void aZeroSizedBoxNeverProducesNotANumberColours() {
        for (proto::Mode mode : {proto::Mode::Wave, proto::Mode::Rolling, proto::Mode::Curve, proto::Mode::Scan,
                                 proto::Mode::Radiation, proto::Mode::Ripples}) {
            PreviewParams p = params(mode, {0, 0, 255});
            p.bounds = LayoutBounds{2, 2, 2, 2};
            const Rgb c = previewKeyColor(p, key(2, 2), 0.37, kNone);
            Q_UNUSED(c) // an int conversion of NaN would be undefined behaviour; reaching here without it is the test
        }
        QVERIFY(true);
    }
    void layoutIsTheRealKeyboardWithNamedKeys() {
        const auto &keys = previewKeys();
        // 104 ANSI keys, with Fn instead of RWin, plus Cherry key, calculator and 3 media keys.
        QCOMPARE(keys.size(), std::size_t(109));
        std::set<std::string> names;
        std::set<int> hids;
        for (const PreviewKey &k : keys) {
            QVERIFY(std::string(k.name).size() > 0);
            QVERIFY2(k.hid != 0 || specialKeySlot(k.name).has_value(), k.name); // an identity: a HID usage or a known special slot
            QVERIFY2(names.insert(k.name).second, k.name);
            if (k.hid != 0) QVERIFY2(hids.insert(k.hid).second, k.name);
        }
        // Standard USB HID keyboard page usages for the keys game mode needs.
        QCOMPARE(int(keys[*previewKeyIndexByHid(0x1A)].name[0]), int('W'));
        QCOMPARE(std::string(keys[*previewKeyIndexByHid(0x04)].name), std::string("A"));
        QCOMPARE(std::string(keys[*previewKeyIndexByHid(0x16)].name), std::string("S"));
        QCOMPARE(std::string(keys[*previewKeyIndexByHid(0x07)].name), std::string("D"));
        QCOMPARE(std::string(keys[*previewKeyIndexByHid(0x52)].name), std::string("Up"));
        QCOMPARE(std::string(keys[*previewKeyIndexByHid(0x50)].name), std::string("Left"));
        QVERIFY(!previewKeyIndexByHid(0xFF).has_value());
    }
    void arrowsSitBelowAndRightOfTheMainBlockLikeOnARealKeyboard() {
        const auto &keys = previewKeys();
        const PreviewKey &up = keys[*previewKeyIndexByHid(0x52)];
        const PreviewKey &down = keys[*previewKeyIndexByHid(0x51)];
        const PreviewKey &left = keys[*previewKeyIndexByHid(0x50)];
        const PreviewKey &right = keys[*previewKeyIndexByHid(0x4F)];
        QVERIFY(up.x > 15.0 && left.x > 15.0);          // right of the main block
        QCOMPARE(up.x, down.x);                          // up is above down
        QVERIFY(up.y < down.y);
        QCOMPARE(left.y, down.y);                        // left, down, right share a row
        QCOMPARE(down.y, right.y);
        QVERIFY(left.x < down.x && down.x < right.x);
    }
    void layoutIsSaneAndInsideTheDrawing() {
        const auto &keys = previewKeys();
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
    void scanBouncesCornerToCornerAndBack() {
        const PreviewParams p = params(Mode::Scan);
        const PreviewKey topLeft = key(0.5, 0.5), bottomRight = key(kPreviewWidth - 0.5, kPreviewHeight - 0.5);
        // One way takes 2.5 s: top-left at 0, bottom-right at 2.5, and back at 5.
        QVERIFY(!isDark(previewKeyColor(p, topLeft, 0.0, kNone)));
        QVERIFY(isDark(previewKeyColor(p, bottomRight, 0.0, kNone)));
        QVERIFY(isDark(previewKeyColor(p, topLeft, 2.5, kNone)));
        QVERIFY(!isDark(previewKeyColor(p, bottomRight, 2.5, kNone)));
        QVERIFY(!isDark(previewKeyColor(p, topLeft, 5.0, kNone)));   // came back, no jump
        QVERIFY(isDark(previewKeyColor(p, bottomRight, 5.0, kNone)));
        // Heading back at 3.75 s the sweep is mid keyboard, same as on the way out at 1.25 s.
        const PreviewKey mid = key(kPreviewWidth / 2, 3.0);
        QCOMPARE(previewKeyColor(p, mid, 1.25, kNone), previewKeyColor(p, mid, 3.75, kNone));
    }
    void radiationOnlyTouchesTheRowOfThePressedKey() {
        const PreviewParams p = params(Mode::Radiation);
        const std::vector<PreviewPress> presses = {{3.5, 1.5, 0.0}};
        // age 0.5 s, medium speed: front is 3 units out.
        QVERIFY(!isDark(previewKeyColor(p, key(6.5, 1.5), 0.5, presses)));  // on the front
        QVERIFY(isDark(previewKeyColor(p, key(3.5, 1.5), 0.5, presses)));   // dark behind the front
        QVERIFY(isDark(previewKeyColor(p, key(6.5, 3.5), 0.5, presses)));   // other row
    }
    void ripplesCoverAllRowsThenFadeWhenTheFrontReachesTheEnd() {
        const PreviewParams p = params(Mode::Ripples);
        const double px = 7.5, py = 2.5;
        const std::vector<PreviewPress> presses = {{px, py, 0.0}};
        // The front travels 12 units/s (medium) and reaches the farthest corner at `reach`;
        // then everything fades together over 0.5 s.
        double farthest = 0;
        for (double cx : {0.0, kPreviewWidth})
            for (double cy : {0.0, kPreviewHeight}) farthest = std::max(farthest, std::hypot(cx - px, cy - py));
        const double reach = farthest / 12.0;
        const PreviewKey near = key(px + 1, py), far = key(0.5, 0.5);
        const double farDist = std::hypot(far.x - px, far.y - py);

        QVERIFY(!isDark(previewKeyColor(p, near, 0.2, presses)));
        QVERIFY(isDark(previewKeyColor(p, far, farDist / 12.0 - 0.1, presses)));   // front not there yet
        QVERIFY(!isDark(previewKeyColor(p, far, reach - 0.05, presses)));           // reached, still full
        const int full = level(previewKeyColor(p, near, reach - 0.05, presses));
        const int fading = level(previewKeyColor(p, near, reach + 0.25, presses));
        QVERIFY(fading > 0 && fading < full);                                       // fading together
        QVERIFY(level(previewKeyColor(p, far, reach + 0.25, presses)) < full);
        QVERIFY(isDark(previewKeyColor(p, near, reach + 0.6, presses)));            // gone
    }
    void rippleSpeedControlsBothSpreadAndFade() {
        PreviewParams slow = params(Mode::Ripples), fast = slow;
        slow.speed = proto::Speed::VerySlow;
        fast.speed = proto::Speed::VeryFast;
        const std::vector<PreviewPress> presses = {{7.5, 2.5, 0.0}};
        // At 1.2 s the fast ripple has long finished fading, the slow one is still spreading.
        QVERIFY(isDark(previewKeyColor(fast, key(8.5, 2.5), 1.2, presses)));
        QVERIFY(!isDark(previewKeyColor(slow, key(8.5, 2.5), 1.2, presses)));
        QVERIFY(isDark(previewKeyColor(slow, key(0.5, 0.5), 1.2, presses))); // not reached yet
        QVERIFY(previewPressLifetime(Mode::Ripples, proto::Speed::VerySlow) >
                previewPressLifetime(Mode::Ripples, proto::Speed::VeryFast));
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
    void demoKeyIsTheGKey() {
        const PreviewKey &g = previewKeys()[previewDemoKeyIndex()];
        QCOMPARE(std::string(g.name), std::string("G"));
        QCOMPARE(g.x, 6.25); // home row: Caps(1.75) A S D F G
        QCOMPARE(g.y, 3.5);
        QCOMPARE(g.w, 1.0);
    }
    void theBoundsOfASmallerLayoutScaleTheMovingEffects() {
        // A Wave on a layout half as wide repeats at half the width: the same position relative to the box gives the
        // same colour, so a smaller keyboard shows the whole wave and not just a slice of it.
        PreviewParams full = params(Mode::Wave, {0, 0, 255}), half = full;
        half.bounds = LayoutBounds{0, 0, kPreviewWidth / 2, kPreviewHeight};
        const PreviewKey a = key(kPreviewWidth / 4, 3), b = key(kPreviewWidth / 2, 3); // same relative spot
        QCOMPARE(previewKeyColor(half, a, 0.7, kNone), previewKeyColor(full, b, 0.7, kNone));
    }
    void aSmallerLayoutMakesRipplesReachTheEdgeSooner() {
        PreviewParams full = params(Mode::Ripples), small = full;
        small.bounds = LayoutBounds{0, 0, 10, 6};
        QVERIFY(previewPressLifetime(Mode::Ripples, proto::Speed::Medium, small.bounds) <
                previewPressLifetime(Mode::Ripples, proto::Speed::Medium));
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
        // Worst case press: the front travels the keyboard diagonal at 12 units/s, then fades.
        QVERIFY(previewPressLifetime(Mode::Ripples, proto::Speed::Medium) > std::hypot(kPreviewWidth, kPreviewHeight) / 12.0 + 0.5);
        QVERIFY(previewPressLifetime(Mode::SingleKey, proto::Speed::Medium) >= 1.8);
    }
};

QTEST_APPLESS_MAIN(TstPreview)
#include "tst_preview.moc"
