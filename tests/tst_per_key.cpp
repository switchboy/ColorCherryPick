#include <QtTest>

#include "core/KeySlots.h"
#include "core/PerKeyColors.h"

using namespace ccp;

namespace {
std::size_t indexOf(std::uint8_t hid) { return *previewKeyIndexByHid(hid); }
int countNonBlack(const KeyColors &k) {
    int n = 0;
    for (const Rgb &c : k.colors()) n += (c == Rgb{}) ? 0 : 1;
    return n;
}
} // namespace

class TstPerKey : public QObject {
    Q_OBJECT
private slots:
    void aFrameBuiltFromAMapNeverLetsTwoKeysShareASlot() {
        SlotMap map = slotMap00c4();
        map[0x1A] = map.at(0x04); // W and A claim the same slot
        KeyColors colors;
        colors.set(*previewKeyIndexByHid(0x1A), {1, 1, 1});
        colors.set(*previewKeyIndexByHid(0x04), {2, 2, 2});
        const FrameResult r = buildFrame(colors, map);
        QVERIFY(!r.unmapped.empty()); // the clash is reported, not silently resolved by "the last one wins"
    }
    void paintCountsEachKeyOnce() {
        KeyColors colors;
        QCOMPARE(colors.paint({0x1A, 0x1A, 0x04}, {5, 5, 5}), std::size_t(2));
    }
    void usageZeroMeansNoUsageAndMatchesNoKey() {
        QVERIFY(!previewKeyIndexByHid(0).has_value());
        KeyColors colors;
        QCOMPARE(colors.paint({0}, {5, 5, 5}), std::size_t(0));
    }
    void startsAllOff() {
        const KeyColors k;
        QCOMPARE(k.size(), previewKeys().size());
        QCOMPARE(countNonBlack(k), 0);
    }
    void paintsOneKey() {
        KeyColors k;
        k.set(5, {1, 2, 3});
        QCOMPARE(k.at(5), (Rgb{1, 2, 3}));
        QCOMPARE(countNonBlack(k), 1);
    }
    void outOfRangeEditsAreIgnored() {
        KeyColors k;
        k.set(100000, {9, 9, 9});
        QCOMPARE(countNonBlack(k), 0);
    }
    void fillAndClear() {
        KeyColors k;
        k.fill({0, 0, 200});
        QCOMPARE(countNonBlack(k), int(k.size()));
        k.clear();
        QCOMPARE(countNonBlack(k), 0);
    }
    void wasdGroupPaintsExactlyFourKeys() {
        KeyColors k;
        k.fill({0, 0, 80});
        QCOMPARE(k.paint(kWasdKeys, {255, 0, 0}), std::size_t(4));
        for (std::uint8_t hid : kWasdKeys) QCOMPARE(k.at(indexOf(hid)), (Rgb{255, 0, 0}));
        int red = 0;
        for (const Rgb &c : k.colors()) red += (c == Rgb{255, 0, 0}) ? 1 : 0;
        QCOMPARE(red, 4);                                   // everything else kept the base colour
        QCOMPARE(k.at(indexOf(0x29)), (Rgb{0, 0, 80}));     // Esc
    }
    void arrowGroupPaintsExactlyFourKeys() {
        KeyColors k;
        QCOMPARE(k.paint(kArrowKeys, {0, 255, 0}), std::size_t(4));
        QCOMPARE(countNonBlack(k), 4);
        QCOMPARE(k.at(indexOf(0x52)), (Rgb{0, 255, 0})); // Up
    }
    void unknownKeysInAGroupAreSkipped() {
        KeyColors k;
        QCOMPARE(k.paint({0x1A, 0xFF}, {1, 1, 1}), std::size_t(1));
    }
    // --- turning key colours into the keyboard's 126 slots -------------------------------
    void frameFollowsTheSlotMap() {
        KeyColors k;
        k.paint(kWasdKeys, {255, 0, 0});
        const SlotMap map = {{0x1A, 10}, {0x04, 11}, {0x16, 12}, {0x07, 13}};
        const FrameResult r = buildFrame(k, map);
        QCOMPARE(r.frame[10], (Rgb{255, 0, 0}));
        QCOMPARE(r.frame[13], (Rgb{255, 0, 0}));
        QCOMPARE(r.frame[0], (Rgb{}));
        QVERIFY(r.unmapped.empty());
    }
    void unmappedColouredKeysAreReported() {
        KeyColors k;
        k.paint(kWasdKeys, {255, 0, 0});
        const FrameResult r = buildFrame(k, {{0x1A, 10}}); // only W is known
        QCOMPARE(r.unmapped.size(), std::size_t(3));
        QCOMPARE(r.frame[10], (Rgb{255, 0, 0}));
    }
    void unmappedBlackKeysAreNotReported() {
        const FrameResult r = buildFrame(KeyColors{}, SlotMap{});
        QVERIFY(r.unmapped.empty());
    }
    void emptySlotMapSendsNothingUseful() {
        KeyColors k;
        k.fill({1, 2, 3});
        const FrameResult r = buildFrame(k, SlotMap{});
        // Keys that carry their own slot (Cherry, Fn, calculator, media) still land; the rest cannot.
        std::size_t own = 0;
        for (const PreviewKey &key : previewKeys()) own += specialKeySlot(key.name).has_value() ? 1 : 0;
        QCOMPARE(r.unmapped.size(), k.size() - own);
        int lit = 0;
        for (const Rgb &c : r.frame) lit += (c == Rgb{}) ? 0 : 1;
        QCOMPARE(lit, int(own));
    }
    void aFrameCanBeTurnedBackIntoKeyColours() {
        KeyColors k;
        k.paint(kWasdKeys, {255, 0, 0});
        k.paint(kArrowKeys, {0, 255, 0});
        const SlotMap map = slotMap00c4();
        const KeyColors back = keyColorsFromFrame(buildFrame(k, map).frame, map);
        QCOMPARE(back.size(), k.size());
        for (std::size_t i = 0; i < k.size(); ++i) QCOMPARE(back.at(i), k.at(i));
    }
    void slotsWithNoKeyInTheDrawingAreIgnoredWhenRestoring() {
        proto::Frame f{};
        f[23] = {9, 9, 9}; // a slot with no key
        const KeyColors back = keyColorsFromFrame(f, slotMap00c4());
        QCOMPARE(countNonBlack(back), 0);
    }
    void slotsOutsideTheFrameAreRejectedNotWritten() {
        KeyColors k;
        k.paint({0x1A}, {5, 5, 5});
        const FrameResult r = buildFrame(k, {{0x1A, proto::kKeySlots + 7}});
        QCOMPARE(r.unmapped.size(), std::size_t(1));
        for (const Rgb &c : r.frame) QCOMPARE(c, (Rgb{}));
    }
};

QTEST_APPLESS_MAIN(TstPerKey)
#include "tst_per_key.moc"
