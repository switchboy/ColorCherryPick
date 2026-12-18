#include <QtTest>

#include "app/GradientEditor.h"

using namespace ccp;

namespace {
int count(const QVariantList &l) { return l.size(); }
QColor shown(const PerKeyEditor *e, int i) { return e->colors().at(i).value<QColor>(); }
int leftmostKey() {
    const auto &k = previewKeys();
    std::size_t best = 0;
    for (std::size_t i = 0; i < k.size(); ++i) if (k[i].x < k[best].x) best = i;
    return int(best);
}
int rightmostKey() {
    const auto &k = previewKeys();
    std::size_t best = 0;
    for (std::size_t i = 0; i < k.size(); ++i) if (k[i].x > k[best].x) best = i;
    return int(best);
}
} // namespace

class TstGradientEditor : public QObject {
    Q_OBJECT
private slots:
    void startsWithTwoStopsAndAColouredPreview() {
        GradientEditor g;
        g.result()->setBrightness(4);
        QCOMPARE(count(g.stops()), 2);
        QVERIFY(g.canAdd());
        QVERIFY(!g.canRemove());
        QVERIFY(shown(g.result(), leftmostKey()).red() > 200);
        QVERIFY(shown(g.result(), rightmostKey()).blue() > 200);
        for (const QVariant &c : g.result()->colors()) QVERIFY(c.value<QColor>() != QColor(0, 0, 0));
    }
    void stopsAreExposedAsPositionAndColour() {
        GradientEditor g;
        const QVariantMap first = g.stops().first().toMap();
        QCOMPARE(first.value("position").toDouble(), 0.0);
        QCOMPARE(first.value("color").value<QColor>(), QColor(255, 0, 0));
    }
    void addingAndRemovingStopsAnnouncesAndUpdatesThePreview() {
        GradientEditor g;
        g.result()->setBrightness(4);
        QSignalSpy stopsSpy(&g, &GradientEditor::stopsChanged);
        QSignalSpy colours(g.result(), &PerKeyEditor::colorsChanged);
        const int index = g.addStop();
        QCOMPARE(index, 1);
        QCOMPARE(count(g.stops()), 3);
        QVERIFY(stopsSpy.count() >= 1);
        g.setStopColor(index, QColor(0, 255, 0));
        QVERIFY(colours.count() >= 1);
        // the key in the middle of the drawing is now green
        const auto &keys = previewKeys();
        std::size_t mid = 0;
        for (std::size_t i = 0; i < keys.size(); ++i)
            if (std::abs(keys[i].x - kPreviewWidth / 2) < std::abs(keys[mid].x - kPreviewWidth / 2)) mid = i;
        QVERIFY(shown(g.result(), int(mid)).green() > 200);
        QVERIFY(g.removeStop(index));
        QCOMPARE(count(g.stops()), 2);
    }
    void atSixStopsAddingIsRefused() {
        GradientEditor g;
        while (g.canAdd()) g.addStop();
        QCOMPARE(count(g.stops()), 6);
        QVERIFY(!g.canAdd());
        QCOMPARE(g.addStop(), -1);
        QCOMPARE(count(g.stops()), 6);
    }
    void movingAStopChangesThePreviewAndStaysOrdered() {
        GradientEditor g;
        g.result()->setBrightness(4);
        g.moveStop(0, 0.9); // the red stop slides far right: most of the keyboard is now red
        const auto stops = g.stops();
        QVERIFY(stops.at(0).toMap().value("position").toDouble() <= stops.at(1).toMap().value("position").toDouble());
        QVERIFY(shown(g.result(), leftmostKey()).red() > 200);
        // a key near the middle that used to be purple is red now
        const auto &keys = previewKeys();
        std::size_t mid = 0;
        for (std::size_t i = 0; i < keys.size(); ++i)
            if (std::abs(keys[i].x - kPreviewWidth / 2) < std::abs(keys[mid].x - kPreviewWidth / 2)) mid = i;
        QVERIFY(shown(g.result(), int(mid)).blue() < 40);
    }
    void theAngleTurnsTheGradient() {
        GradientEditor g;
        g.result()->setBrightness(4);
        QSignalSpy spy(&g, &GradientEditor::angleChanged);
        g.setAngle(180);
        QCOMPARE(spy.count(), 1);
        QVERIFY(shown(g.result(), leftmostKey()).blue() > 200); // reversed: blue on the left now
        QVERIFY(shown(g.result(), rightmostKey()).red() > 200);
        g.setAngle(180);                                       // unchanged: no signal
        QCOMPARE(spy.count(), 1);
    }
    void theBarShowsTheGradientEvenly() {
        GradientEditor g;
        const QVariantList bar = g.barColors();
        QVERIFY(bar.size() >= 50);
        QVERIFY(bar.first().value<QColor>().red() > 200);
        QVERIFY(bar.last().value<QColor>().blue() > 200);
    }
    void thePreviewIsAFullyMappedFrameReadyToSend() {
        GradientEditor g;
        const FrameResult r = g.result()->frameResult();
        QVERIFY(r.unmapped.empty());
        int lit = 0;
        for (const Rgb &c : r.frame) lit += (c == Rgb{}) ? 0 : 1;
        QCOMPARE(lit, int(previewKeys().size())); // every drawn key lights its slot
    }
    void copyingIntoThePerKeyEditorCarriesTheColours() {
        GradientEditor g;
        g.result()->setBrightness(4);
        PerKeyEditor target;
        target.setBrightness(4);
        target.copyFrom(g.result());
        for (int i : {0, 5, 40, 80}) QCOMPARE(shown(&target, i), shown(g.result(), i));
        // and it is a copy: editing the gradient afterwards does not touch the per-key picture
        g.setStopColor(0, QColor(0, 255, 0));
        QVERIFY(shown(&target, leftmostKey()) != shown(g.result(), leftmostKey()));
    }
};

QTEST_MAIN(TstGradientEditor)
#include "tst_gradient_editor.moc"
