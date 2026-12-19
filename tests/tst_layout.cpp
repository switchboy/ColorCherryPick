#include <QtTest>

#include <algorithm>
#include <set>
#include <string>

#include "core/KeySlots.h"
#include "core/Gradient.h"
#include "core/Layout.h"
#include "tests/Capture00c4.h"

using namespace ccp;
using namespace ccp::testdata;

namespace {

KeyTable realTable() { return *parseKeyTable(kInfo00c4, kKeymap00c4, kIndexes00c4); }

// The 00c4 table with some slots removed (index 0xff = no key), like a smaller board would report.
KeyTable withoutSlots(const std::set<std::size_t> &gone) {
    KeyTable t = realTable();
    for (std::size_t s : gone) t.entries[s].index = 0xff;
    return t;
}

int slotOfKey(const DrawnLayout &l, const char *name) {
    const auto &keys = previewKeys();
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (std::string(keys[i].name) == name) return l.keySlot[i];
    return -2;
}

bool visibleKey(const DrawnLayout &l, const char *name) {
    const auto &keys = previewKeys();
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (std::string(keys[i].name) == name) return l.isVisible(i);
    return false;
}

} // namespace

class TstLayout : public QObject {
    Q_OBJECT
private slots:
    void theFallbackIsTheFullDrawingWithTheConfirmedMap() {
        const DrawnLayout l = fallbackLayout();
        QVERIFY(!l.fromKeyboard);
        QCOMPARE(l.visible.size(), previewKeys().size());
        QCOMPARE(l.hiddenKeys, std::size_t(0));
        QCOMPARE(l.bounds.maxX, kPreviewWidth);
        QCOMPARE(l.bounds.maxY, kPreviewHeight);
        for (std::size_t i = 0; i < previewKeys().size(); ++i) {
            QVERIFY(l.isVisible(i));
            QCOMPARE(l.keySlot[i], int(*keySlot(previewKeys()[i])));
        }
    }
    // THE equivalence test: what the keyboard says about itself gives the layout confirmed by eye on the same keyboard.
    void theRealTableGivesExactlyTheConfirmedLayout() {
        const DrawnLayout l = layoutFromKeyTable(realTable(), 0x00C4);
        QVERIFY(l.fromKeyboard);
        QCOMPARE(l.hiddenKeys, std::size_t(0));
        const auto &keys = previewKeys();
        for (std::size_t i = 0; i < keys.size(); ++i) {
            QVERIFY2(l.isVisible(i), keys[i].name);
            QCOMPARE(l.keySlot[i], int(*keySlot(keys[i])));
        }
        QCOMPARE(l.bounds.minX, 0.0);
        QCOMPARE(l.bounds.maxX, kPreviewWidth);
    }
    void tableKeysWeDoNotDrawAreCountedNotGuessed() {
        const DrawnLayout l = layoutFromKeyTable(realTable(), 0x00C4);
        // ISO/JIS positions and the table's right-Windows entry: keys in the table without an LED or a place in our drawing.
        QCOMPARE(std::set<std::size_t>(l.undrawnSlots.begin(), l.undrawnSlots.end()),
                 (std::set<std::size_t>{10, 35, 47, 53, 59, 75, 76, 87, 123}));
    }
    void aSmallerBoardLosesItsNumpadAndTheDrawingRefits() {
        std::set<std::size_t> gone;
        const KeyTable full = realTable();
        for (std::size_t s = 0; s < proto::kKeySlots; ++s) {
            const auto h = full.hid(s);
            if (h && *h >= 0x53 && *h <= 0x63 && *h != 0x4F && *h != 0x50 && *h != 0x51 && *h != 0x52) gone.insert(s); // keypad
            if (full.consumerUsage(s)) gone.insert(s);                                                                    // calculator, media
        }
        const DrawnLayout l = layoutFromKeyTable(withoutSlots(gone), 0x00B7);
        QVERIFY(l.fromKeyboard);
        QVERIFY(!visibleKey(l, "KP7"));
        QVERIFY(!visibleKey(l, "KPEnter"));
        QVERIFY(!visibleKey(l, "Calc"));
        QVERIFY(visibleKey(l, "W"));
        QVERIFY(visibleKey(l, "Up"));
        QCOMPARE(l.hiddenKeys, std::size_t(17 + 4 + 2)); // 17 keypad keys, 4 consumer keys, Cherry and Fn (unverified model)
        QCOMPARE(l.bounds.maxX, 18.25);                  // the drawing now ends at the navigation cluster
        QVERIFY(l.bounds.maxX < kPreviewWidth);
    }
    void keysAreHiddenWhenTheirUsageIsNotInTheTable() {
        const KeyTable full = realTable();
        std::set<std::size_t> gone;
        for (std::size_t s = 0; s < proto::kKeySlots; ++s)
            if (full.hid(s) == std::optional<std::uint8_t>(0x1A)) gone.insert(s); // W
        const DrawnLayout l = layoutFromKeyTable(withoutSlots(gone), 0x00C4);
        QVERIFY(!visibleKey(l, "W"));
        QCOMPARE(slotOfKey(l, "W"), -1);
        QVERIFY(visibleKey(l, "A"));
        QCOMPARE(l.hiddenKeys, std::size_t(1));
    }
    void cherryAndFnAreOnlyTrustedOnTheModelTheyWereConfirmedOn() {
        const DrawnLayout on00c4 = layoutFromKeyTable(realTable(), 0x00C4);
        QVERIFY(visibleKey(on00c4, "Cherry"));
        QVERIFY(visibleKey(on00c4, "Fn"));
        QCOMPARE(slotOfKey(on00c4, "Cherry"), 6);
        QCOMPARE(slotOfKey(on00c4, "Fn"), 71);
        const DrawnLayout other = layoutFromKeyTable(realTable(), 0x00B7);
        QVERIFY(!visibleKey(other, "Cherry"));  // an unconfirmed guess about another model is not drawn
        QVERIFY(!visibleKey(other, "Fn"));
        QVERIFY(visibleKey(other, "Calc"));      // consumer keys are recognised from the table on any model
        QCOMPARE(slotOfKey(other, "Calc"), 102);
        QCOMPARE(slotOfKey(other, "PlayPause"), 114);
    }
    void anUnusableTableFallsBackToTheFullDrawing() {
        const auto empty = parseKeyTable(std::vector<std::uint8_t>(34), std::vector<std::uint8_t>(378), std::vector<std::uint8_t>(126, 0xff));
        QVERIFY(empty.has_value());
        const DrawnLayout l = layoutFromKeyTable(*empty, 0x00C4);
        QVERIFY(!l.fromKeyboard);
        QCOMPARE(l.hiddenKeys, std::size_t(0));
    }
    void everyVisibleKeyHasAUniqueValidSlot() {
        for (std::uint16_t pid : {0x00C4, 0x00B7}) {
            const DrawnLayout l = layoutFromKeyTable(realTable(), pid);
            std::set<int> seen;
            for (std::size_t i = 0; i < previewKeys().size(); ++i) {
                if (!l.isVisible(i)) continue;
                QVERIFY(l.keySlot[i] >= 0 && l.keySlot[i] < int(proto::kKeySlots));
                QVERIFY(seen.insert(l.keySlot[i]).second);
            }
        }
    }
    // ---- frames follow the layout ----------------------------------------------------------------------
    void aFrameUsesTheLayoutsSlotsAndIgnoresKeysTheKeyboardDoesNotHave() {
        std::set<std::size_t> gone;
        const KeyTable full = realTable();
        for (std::size_t s = 0; s < proto::kKeySlots; ++s)
            if (full.hid(s) && *full.hid(s) >= 0x53 && *full.hid(s) <= 0x63) gone.insert(s); // keypad
        const DrawnLayout l = layoutFromKeyTable(withoutSlots(gone), 0x00C4);
        KeyColors colors;
        colors.fill({9, 9, 9}); // every drawn key, including the hidden keypad
        const FrameResult r = buildFrame(colors, l);
        QVERIFY(r.unmapped.empty());                 // hidden keys are neither written nor reported
        int lit = 0;
        for (const Rgb &c : r.frame) lit += (c == Rgb{}) ? 0 : 1;
        QCOMPARE(lit, int(previewKeys().size()) - 17);
        QCOMPARE(r.frame[14], (Rgb{9, 9, 9}));       // W
    }
    void aVisibleKeyWithoutASlotIsStillReported() {
        DrawnLayout l = layoutFromKeyTable(realTable(), 0x00C4);
        const std::size_t w = *previewKeyIndexByHid(0x1A);
        l.keySlot[w] = -1; // visible but unplaceable: a bug, must not pass silently
        KeyColors colors;
        colors.set(w, {1, 1, 1});
        const FrameResult r = buildFrame(colors, l);
        QCOMPARE(r.unmapped.size(), std::size_t(1));
    }
    void restoringAFrameIgnoresHiddenKeys() {
        const DrawnLayout l = layoutFromKeyTable(realTable(), 0x00B7); // Cherry key and Fn hidden here
        proto::Frame f{};
        f[6] = {7, 7, 7}; // the Cherry key's slot on the 00c4
        f[14] = {1, 2, 3};
        const KeyColors back = keyColorsFromFrame(f, l);
        QCOMPARE(back.at(*previewKeyIndexByHid(0x1A)), (Rgb{1, 2, 3}));
        int lit = 0;
        for (const Rgb &c : back.colors()) lit += (c == Rgb{}) ? 0 : 1;
        QCOMPARE(lit, 1); // nothing was placed on the hidden key
    }
    void aGradientSpansTheVisibleKeysNotTheWholeDrawing() {
        std::set<std::size_t> gone;
        const KeyTable full = realTable();
        for (std::size_t s = 0; s < proto::kKeySlots; ++s)
            if ((full.hid(s) && *full.hid(s) >= 0x53 && *full.hid(s) <= 0x63) || full.consumerUsage(s)) gone.insert(s);
        const DrawnLayout l = layoutFromKeyTable(withoutSlots(gone), 0x00B7);
        // The rightmost visible key (Pause / arrows end at x = 18.25) must get the END of the gradient.
        const PreviewKey &pause = previewKeys()[*previewKeyIndexByHid(0x48)];
        QVERIFY(gradientParameter(pause, 0, l.bounds) > 0.9);
        QVERIFY(gradientParameter(pause, 0) < 0.8); // with the whole drawing's box it would stop short
        QVERIFY(gradientParameter(previewKeys()[*previewKeyIndexByHid(0x29)], 0, l.bounds) < 0.1); // Esc, the start
    }
    void aTableWithNoKeyWeDrawIsUnusableAndGivesTheFullDrawing() {
        KeyTable t = realTable();
        for (std::size_t s = 0; s < proto::kKeySlots; ++s) {
            t.entries[s].index = 0xff; // nothing has a key ...
        }
        t.entries[10].index = 10;      // ... except one slot with a usage we do not draw
        t.entries[10].flags = 0x20; t.entries[10].code = 0x87;
        const DrawnLayout l = layoutFromKeyTable(t, 0x00B7);
        QVERIFY(!l.fromKeyboard);
        QCOMPARE(l.hiddenKeys, std::size_t(0));
        QVERIFY(l.bounds.width() > 1.0);
    }
    void boundsAlwaysCoverTheVisibleKeys() {
        const DrawnLayout l = layoutFromKeyTable(withoutSlots({}), 0x00C4);
        for (std::size_t i = 0; i < previewKeys().size(); ++i) {
            const PreviewKey &k = previewKeys()[i];
            QVERIFY(k.x - k.w / 2 >= l.bounds.minX - 1e-9 && k.x + k.w / 2 <= l.bounds.maxX + 1e-9);
            QVERIFY(k.y - k.h / 2 >= l.bounds.minY - 1e-9 && k.y + k.h / 2 <= l.bounds.maxY + 1e-9);
        }
    }
};

QTEST_APPLESS_MAIN(TstLayout)
#include "tst_layout.moc"
