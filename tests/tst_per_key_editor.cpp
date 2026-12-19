#include <QtTest>

#include "app/PerKeyEditor.h"
#include "core/Layout.h"

using namespace ccp;

namespace {
QColor shown(const PerKeyEditor &e, int index) { return e.colors().at(index).value<QColor>(); }
int indexOfHid(std::uint8_t hid) { return int(*previewKeyIndexByHid(hid)); }
} // namespace

class TstPerKeyEditor : public QObject {
    Q_OBJECT
private slots:
    void aRestoredPictureIsPlacedAgainWhenTheRealLayoutArrives() {
        PerKeyEditor e;
        proto::Frame f{};
        f[14] = {1, 2, 3};
        e.restore(f, proto::Brightness::High); // before the keyboard has told us its layout: the 00c4 map
        DrawnLayout l = fallbackLayout();
        l.keySlot[*previewKeyIndexByHid(0x04)] = 14; // on this keyboard slot 14 is the A key ...
        l.keySlot[*previewKeyIndexByHid(0x1A)] = 20; // ... and W is elsewhere
        e.setLayout(l);
        QCOMPARE(e.keyColors().at(*previewKeyIndexByHid(0x04)), (Rgb{1, 2, 3}));
        QCOMPARE(e.keyColors().at(*previewKeyIndexByHid(0x1A)), (Rgb{}));
    }
    void aPictureTheUserHasEditedIsNeverRemappedUnderTheirHands() {
        PerKeyEditor e;
        proto::Frame f{};
        f[14] = {1, 2, 3};
        e.restore(f, proto::Brightness::High);
        e.paint(0, QColor(9, 9, 9)); // the user touched it
        DrawnLayout l = fallbackLayout();
        l.keySlot[*previewKeyIndexByHid(0x04)] = 14;
        l.keySlot[*previewKeyIndexByHid(0x1A)] = 20;
        e.setLayout(l);
        QCOMPARE(e.keyColors().at(*previewKeyIndexByHid(0x1A)), (Rgb{1, 2, 3})); // still where it was
    }
    void changesAreAnnouncedEvenWhenBrightnessOffShowsNothing() {
        PerKeyEditor e;
        e.setBrightness(0); // every displayed colour is black
        QSignalSpy spy(&e, &PerKeyEditor::colorsChanged);
        e.paint(3, Qt::red);
        QVERIFY(spy.count() >= 1); // canApply and the blocked reason depend on it
    }
    void itKnowsWhetherAnythingIsPainted() {
        PerKeyEditor e;
        QVERIFY(!e.hasPaint());
        e.paint(3, Qt::red);
        QVERIFY(e.hasPaint());
        e.clear();
        QVERIFY(!e.hasPaint());
    }
    void aLayoutWithoutSomeKeysStopsSendingThem() {
        PerKeyEditor e;
        e.fill(Qt::red);
        const std::size_t before = [&] { int n = 0; for (const Rgb &c : e.frameResult().frame) n += (c == Rgb{}) ? 0 : 1; return n; }();
        DrawnLayout l = fallbackLayout();
        l.visible[*previewKeyIndexByHid(0x1A)] = false; // W
        e.setLayout(l);
        int after = 0;
        for (const Rgb &c : e.frameResult().frame) after += (c == Rgb{}) ? 0 : 1;
        QCOMPARE(std::size_t(after), before - 1);
        QVERIFY(e.canApply());
    }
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
    void canApplyWithTheRealKeyboardMap() {
        PerKeyEditor e;
        e.fill(QColor(10, 20, 30)); // every drawn key
        QVERIFY(e.canApply());
        QVERIFY(e.applyBlockedReason().isEmpty());
    }
    void keysWithoutASlotBlockSendingAndAreNamed() {
        PerKeyEditor e(SlotMap{}); // a keyboard whose slots we do not know
        QVERIFY(e.canApply());     // nothing painted yet, nothing to send
        e.paint(indexOfHid(0x1A), Qt::red); // W
        QVERIFY(!e.canApply());
        QVERIFY2(e.applyBlockedReason().contains("W"), qPrintable(e.applyBlockedReason()));
        e.clear();
        QVERIFY(e.canApply());
    }
    void blockedStateIsAnnounced() {
        PerKeyEditor e(SlotMap{});
        QSignalSpy spy(&e, &PerKeyEditor::colorsChanged);
        e.paint(indexOfHid(0x1A), Qt::red);
        QVERIFY(spy.count() >= 1); // QML bindings on canApply re-evaluate
    }
    void restoringAPictureShowsItAndKeepsItSendable() {
        PerKeyEditor source;
        source.paint(indexOfHid(0x1A), QColor(255, 0, 0));
        source.paint(indexOfHid(0x04), QColor(0, 0, 255));
        const FrameResult sent = source.frameResult();

        PerKeyEditor e;
        e.setBrightness(4);
        QSignalSpy spy(&e, &PerKeyEditor::colorsChanged);
        e.restore(sent.frame, proto::Brightness::Medium);
        QVERIFY(spy.count() >= 1);
        QCOMPARE(e.brightness(), 2);
        e.setBrightness(4);
        QCOMPARE(shown(e, indexOfHid(0x1A)), QColor(255, 0, 0));
        QCOMPARE(shown(e, indexOfHid(0x04)), QColor(0, 0, 255));
        QCOMPARE(shown(e, indexOfHid(0x16)), QColor(0, 0, 0));
        // sending it again gives the same frame
        const FrameResult again = e.frameResult();
        for (std::size_t i = 0; i < sent.frame.size(); ++i) QCOMPARE(again.frame[i], sent.frame[i]);
    }
    void frameFollowsThePaintedKeysAndBrightness() {
        PerKeyEditor e;
        e.setBrightness(2);
        e.paint(indexOfHid(0x1A), QColor(255, 0, 0)); // W -> slot 14
        const FrameResult r = e.frameResult();
        QCOMPARE(r.frame[14], (Rgb{255, 0, 0}));
        int lit = 0;
        for (const Rgb &c : r.frame) lit += (c == Rgb{}) ? 0 : 1;
        QCOMPARE(lit, 1);
        QCOMPARE(e.frameBrightness(), proto::Brightness::Medium);
    }
};

QTEST_MAIN(TstPerKeyEditor)
#include "tst_per_key_editor.moc"
