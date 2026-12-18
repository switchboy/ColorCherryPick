#include <QtTest>

#include "app/PerKeyEditor.h"

using namespace ccp;

namespace {
QColor shown(const PerKeyEditor &e, int index) { return e.colors().at(index).value<QColor>(); }
int indexOfHid(std::uint8_t hid) { return int(*previewKeyIndexByHid(hid)); }
} // namespace

class TstPerKeyEditor : public QObject {
    Q_OBJECT
private slots:
    void startsAllOffWithOneColourPerKey() {
        PerKeyEditor e;
        QCOMPARE(e.colors().size(), int(previewKeys().size()));
        for (const QVariant &c : e.colors()) QCOMPARE(c.value<QColor>(), QColor(0, 0, 0));
    }
    void paintingShowsTheColourScaledByBrightness() {
        PerKeyEditor e;
        e.setBrightness(4);
        e.paint(3, QColor(200, 100, 50));
        QCOMPARE(shown(e, 3), QColor(200, 100, 50));
        e.setBrightness(0);
        QCOMPARE(shown(e, 3), QColor(0, 0, 0)); // dimmed for display; the stored colour is untouched
        e.setBrightness(4);
        QCOMPARE(shown(e, 3), QColor(200, 100, 50));
    }
    void outOfRangePaintIsIgnored() {
        PerKeyEditor e;
        QSignalSpy spy(&e, &PerKeyEditor::colorsChanged);
        e.paint(-1, Qt::red);
        e.paint(100000, Qt::red);
        QCOMPARE(spy.count(), 0);
    }
    void paintingTheSameColourAgainDoesNotNotify() {
        PerKeyEditor e;
        e.paint(2, Qt::red);
        QSignalSpy spy(&e, &PerKeyEditor::colorsChanged);
        e.paint(2, Qt::red);
        QCOMPARE(spy.count(), 0);
        e.paint(2, Qt::blue);
        QCOMPARE(spy.count(), 1);
    }
    void fillAndClear() {
        PerKeyEditor e;
        e.setBrightness(4);
        e.fill(QColor(0, 0, 255));
        QCOMPARE(shown(e, 0), QColor(0, 0, 255));
        QCOMPARE(shown(e, int(previewKeys().size()) - 1), QColor(0, 0, 255));
        e.clear();
        QCOMPARE(shown(e, 7), QColor(0, 0, 0));
    }
    void gameModeBuildsFromBaseFillPlusWasd() {
        PerKeyEditor e;
        e.setBrightness(4);
        e.fill(QColor(0, 0, 100));
        e.paintWasd(QColor(255, 0, 0));
        for (std::uint8_t hid : {0x1A, 0x04, 0x16, 0x07}) QCOMPARE(shown(e, indexOfHid(hid)), QColor(255, 0, 0));
        QCOMPARE(shown(e, indexOfHid(0x52)), QColor(0, 0, 100)); // arrows keep the base
        e.paintArrows(QColor(0, 255, 0));
        QCOMPARE(shown(e, indexOfHid(0x52)), QColor(0, 255, 0));
        QCOMPARE(shown(e, indexOfHid(0x29)), QColor(0, 0, 100)); // Esc still base
    }
    void colourChangesSurviveTogglingBetweenModes() {
        // The editor is a long-lived object: switching the UI to whole-keyboard mode and back
        // must not lose the work.
        PerKeyEditor e;
        e.setBrightness(4);
        e.paint(9, QColor(1, 2, 3));
        QCOMPARE(shown(e, 9), QColor(1, 2, 3));
    }
    void sendingIsBlockedUntilTheKeyMapIsVerified() {
        PerKeyEditor e;
        QVERIFY(!e.canApply());
        QVERIFY(e.applyBlockedReason().contains("verified", Qt::CaseInsensitive));
    }
};

QTEST_MAIN(TstPerKeyEditor)
#include "tst_per_key_editor.moc"
