#include <QtTest>

#include <cmath>

#include "core/Gradient.h"

using namespace ccp;

namespace {
PreviewKey key(double x, double y) { return {x, y, 1, 1, "t", 1, -1}; }
bool near(Rgb a, Rgb b, int tol = 1) {
    return std::abs(a.r - b.r) <= tol && std::abs(a.g - b.g) <= tol && std::abs(a.b - b.b) <= tol;
}
} // namespace

class TstGradient : public QObject {
    Q_OBJECT
private slots:
    void notANumberNeverEntersAStopOrTheAngle() {
        Gradient g;
        const double before = g.stops()[0].position;
        g.moveStop(0, std::nan(""));
        QCOMPARE(g.stops()[0].position, before);
        g.moveStop(0, std::numeric_limits<double>::infinity());
        QVERIFY(std::isfinite(g.stops()[0].position));
        g.setAngle(90);
        g.setAngle(std::nan(""));
        QCOMPARE(g.angle(), 90.0);
        g.setAngle(std::numeric_limits<double>::infinity());
        QCOMPARE(g.angle(), 90.0);
        QVERIFY(g.stops()[0].position <= g.stops()[1].position);
    }
    void aGradientOverAnEmptyBoxIsAMiddleValueNotNotANumber() {
        PreviewKey key;
        key.x = 3; key.y = 3;
        const double t = gradientParameter(key, 45, LayoutBounds{3, 3, 3, 3});
        QVERIFY(std::isfinite(t));
        QCOMPARE(t, 0.5);
    }
    void startsWithTwoStopsRedToBlue() {
        const Gradient g;
        QCOMPARE(g.stops().size(), std::size_t(2));
        QCOMPARE(g.stops().front().position, 0.0);
        QCOMPARE(g.stops().back().position, 1.0);
        QCOMPARE(g.colorAt(0.0), (Rgb{255, 0, 0}));
        QCOMPARE(g.colorAt(1.0), (Rgb{0, 0, 255}));
    }
    void blendsLinearlyBetweenStops() {
        const Gradient g;
        QVERIFY(near(g.colorAt(0.5), Rgb{128, 0, 128}));
        QVERIFY(near(g.colorAt(0.25), Rgb{191, 0, 64}));
    }
    void outsideTheStopsTheEndColoursHold() {
        Gradient g;
        g.moveStop(0, 0.3);
        g.moveStop(1, 0.7);
        QCOMPARE(g.colorAt(0.0), (Rgb{255, 0, 0}));
        QCOMPARE(g.colorAt(0.29), (Rgb{255, 0, 0}));
        QCOMPARE(g.colorAt(0.71), (Rgb{0, 0, 255}));
        QCOMPARE(g.colorAt(1.0), (Rgb{0, 0, 255}));
    }
    void parametersOutsideZeroToOneAreClamped() {
        const Gradient g;
        QCOMPARE(g.colorAt(-5), g.colorAt(0));
        QCOMPARE(g.colorAt(5), g.colorAt(1));
    }
    void addsUpToSixStopsInTheLargestGap() {
        Gradient g;
        QVERIFY(g.canAdd());
        const std::size_t i = g.addStop(); // gap 0..1 -> middle
        QCOMPARE(i, std::size_t(1));
        QCOMPARE(g.stops().size(), std::size_t(3));
        QCOMPARE(g.stops()[1].position, 0.5);
        QVERIFY(near(g.stops()[1].color, Rgb{128, 0, 128})); // the colour that was there, so nothing jumps
        g.moveStop(1, 0.2);                                  // gaps are now 0.2 and 0.8
        const std::size_t j = g.addStop();
        QCOMPARE(g.stops()[j].position, 0.6);                // middle of the larger gap
        while (g.canAdd()) g.addStop();
        QCOMPARE(g.stops().size(), std::size_t(6));
        QCOMPARE(g.addStop(), Gradient::npos);               // refused, nothing changes
        QCOMPARE(g.stops().size(), std::size_t(6));
    }
    void keepsAtLeastTwoStops() {
        Gradient g;
        g.addStop();
        QVERIFY(g.removeStop(1));
        QCOMPARE(g.stops().size(), std::size_t(2));
        QVERIFY(!g.canRemove());
        QVERIFY(!g.removeStop(0));
        QCOMPARE(g.stops().size(), std::size_t(2));
    }
    void stopsAreKeptInOrderWhileDragging() {
        Gradient g;
        g.addStop();                 // 0, 0.5, 1
        g.moveStop(1, 2.0);          // cannot pass its neighbour (or the end)
        QCOMPARE(g.stops()[1].position, 1.0);
        g.moveStop(1, -3.0);
        QCOMPARE(g.stops()[1].position, 0.0);
        g.moveStop(1, 0.4);
        QCOMPARE(g.stops()[1].position, 0.4);
        QVERIFY(std::is_sorted(g.stops().begin(), g.stops().end(),
                               [](const GradientStop &a, const GradientStop &b) { return a.position < b.position; }));
    }
    void aStopCannotBeDraggedPastAnInnerNeighbour() {
        Gradient g;
        g.addStop();
        g.moveStop(1, 0.3);
        g.addStop(); // 0, 0.3, 0.65, 1
        QCOMPARE(g.stops().size(), std::size_t(4));
        QCOMPARE(g.stops()[2].position, 0.65);
        g.moveStop(1, 0.9);   // wants to jump over the stop at 0.65
        QCOMPARE(g.stops()[1].position, 0.65);
        g.moveStop(2, 0.1);   // wants to jump back over the stop that is now at 0.65 on its left
        QCOMPARE(g.stops()[2].position, 0.65); // clamped to the neighbour on its left, which is at 0.65
        g.moveStop(1, 0.2);
        g.moveStop(2, 0.1);   // now its left neighbour is at 0.2
        QCOMPARE(g.stops()[2].position, 0.2);
        QVERIFY(std::is_sorted(g.stops().begin(), g.stops().end(),
                               [](const GradientStop &a, const GradientStop &b) { return a.position < b.position; }));
    }
    void aStopOnItsNeighbourMakesAHardEdge() {
        Gradient g;
        g.addStop();
        g.setStopColor(1, {0, 255, 0});
        g.moveStop(1, 1.0);          // sits on the last stop
        QVERIFY(g.colorAt(0.999).g > 250);           // just before the end it is (almost) the green stop
        QCOMPARE(g.colorAt(1.0), (Rgb{0, 0, 255})); // at the shared position the later stop wins
        g.moveStop(1, 0.5);
        g.moveStop(0, 0.5);          // first stop onto the middle one: red | green with a hard edge
        QCOMPARE(g.colorAt(0.49), (Rgb{255, 0, 0}));
        QCOMPARE(g.colorAt(0.5), (Rgb{0, 255, 0}));
    }
    void changingAStopColourChangesOnlyThatStop() {
        Gradient g;
        g.setStopColor(0, {9, 8, 7});
        QCOMPARE(g.stops()[0].color, (Rgb{9, 8, 7}));
        QCOMPARE(g.stops()[1].color, (Rgb{0, 0, 255}));
        g.setStopColor(99, {1, 1, 1}); // out of range: ignored
        QCOMPARE(g.stops().size(), std::size_t(2));
    }
    void theAngleWrapsIntoOneTurn() {
        Gradient g;
        g.setAngle(370);
        QCOMPARE(g.angle(), 10.0);
        g.setAngle(-90);
        QCOMPARE(g.angle(), 270.0);
    }
    // --- from gradient to keys --------------------------------------------------------------
    void horizontalAngleRunsLeftToRightAcrossTheWholeDrawing() {
        QVERIFY(gradientParameter(key(0, 3), 0) < 0.001);
        QVERIFY(gradientParameter(key(kPreviewWidth, 3), 0) > 0.999);
        QVERIFY(std::abs(gradientParameter(key(kPreviewWidth / 2, 0), 0) - 0.5) < 0.001);
        QCOMPARE(gradientParameter(key(5, 0), 0), gradientParameter(key(5, 6), 0)); // rows do not matter
    }
    void ninetyDegreesRunsTopToBottom() {
        QVERIFY(gradientParameter(key(10, 0), 90) < 0.001);
        QVERIFY(gradientParameter(key(10, kPreviewHeight), 90) > 0.999);
        QVERIFY(std::abs(gradientParameter(key(0, 3), 90) - gradientParameter(key(20, 3), 90)) < 1e-9);
    }
    void oneEightyIsTheReverseOfZero() {
        const PreviewKey k = key(4, 2);
        QVERIFY(std::abs(gradientParameter(k, 0) + gradientParameter(k, 180) - 1.0) < 1e-9);
    }
    void diagonalRunsCornerToCorner() {
        // The angle of the diagonal depends on the drawing's proportions, but 45 degrees is a true
        // diagonal direction: the top-left corner is the start and the bottom-right the end.
        QVERIFY(gradientParameter(key(0, 0), 45) < 0.001);
        QVERIFY(gradientParameter(key(kPreviewWidth, kPreviewHeight), 45) > 0.999);
        QVERIFY(gradientParameter(key(kPreviewWidth, 0), 45) > 0.2 && gradientParameter(key(kPreviewWidth, 0), 45) < 0.99);
    }
    void everyDrawnKeyGetsAParameterInsideZeroToOne() {
        for (double angle : {0.0, 30.0, 90.0, 135.0, 180.0, 270.0, 315.0})
            for (const PreviewKey &k : previewKeys()) {
                const double t = gradientParameter(k, angle);
                QVERIFY2(t >= 0.0 && t <= 1.0, k.name);
            }
    }
    void applyingColoursEveryKeyAndTheEndsMatchTheEndStops() {
        Gradient g; // red to blue, left to right
        KeyColors colors;
        applyGradient(g, colors);
        int dark = 0;
        for (const Rgb &c : colors.colors()) dark += (c == Rgb{}) ? 1 : 0;
        QCOMPARE(dark, 0);
        const auto &keys = previewKeys();
        std::size_t left = 0, right = 0;
        for (std::size_t i = 0; i < keys.size(); ++i) {
            if (keys[i].x < keys[left].x) left = i;
            if (keys[i].x > keys[right].x) right = i;
        }
        QVERIFY(colors.at(left).r > 200 && colors.at(left).b < 60);   // red end
        QVERIFY(colors.at(right).b > 200 && colors.at(right).r < 60); // blue end
    }
    void aThreeStopGradientPassesThroughItsMiddleColour() {
        Gradient g;
        g.addStop();
        g.setStopColor(1, {0, 255, 0}); // red, green (at 0.5), blue
        QCOMPARE(g.colorAt(0.5), (Rgb{0, 255, 0}));
        KeyColors colors;
        applyGradient(g, colors);
        // the key nearest the middle of the drawing is (about) green
        const auto &keys = previewKeys();
        std::size_t mid = 0;
        for (std::size_t i = 0; i < keys.size(); ++i)
            if (std::abs(keys[i].x - kPreviewWidth / 2) < std::abs(keys[mid].x - kPreviewWidth / 2)) mid = i;
        QVERIFY(colors.at(mid).g > 200);
    }
};

QTEST_APPLESS_MAIN(TstGradient)
#include "tst_gradient.moc"
