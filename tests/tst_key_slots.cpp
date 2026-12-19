#include <QtTest>

#include <set>
#include <string>

#include "core/KeySlots.h"

using namespace ccp;

namespace {
std::size_t slotOf(const char *name) {
    for (const PreviewKey &k : previewKeys())
        if (std::string(k.name) == name) return *keySlot(k);
    return 9999;
}
} // namespace

class TstKeySlots : public QObject {
    Q_OBJECT
private slots:
    // The drawing holds geometry and names only. The slots of the keys that have no HID usage live in one table, here.
    void theSpecialKeysHaveTheirSlotsInTheSlotTableNotInTheDrawing() {
        QCOMPARE(*specialKeySlot("Cherry"), std::size_t(6));
        QCOMPARE(*specialKeySlot("Fn"), std::size_t(71));
        QCOMPARE(*specialKeySlot("Calc"), std::size_t(102));
        QCOMPARE(*specialKeySlot("Prev"), std::size_t(108));
        QCOMPARE(*specialKeySlot("PlayPause"), std::size_t(114));
        QCOMPARE(*specialKeySlot("Next"), std::size_t(120));
        QVERIFY(!specialKeySlot("W").has_value());       // a key with a HID usage is not special
        QVERIFY(!specialKeySlot("Nonsense").has_value());
        QVERIFY(!specialKeySlot("").has_value());
    }
    void everySpecialSlotIsInsideTheFrameAndUnique() {
        std::set<std::size_t> seen;
        for (const char *name : {"Cherry", "Fn", "Calc", "Prev", "PlayPause", "Next"}) {
            const auto slot = specialKeySlot(name);
            QVERIFY2(slot.has_value(), name);
            QVERIFY2(*slot < proto::kKeySlots, name);
            QVERIFY2(seen.insert(*slot).second, name);
        }
    }
    void aDrawnKeyWithoutAUsageOrASpecialSlotHasNoSlot() {
        PreviewKey key;
        key.name = "Mystery";
        key.hid = 0;
        QVERIFY(!keySlot(key).has_value());
    }
    void everyDrawnKeyHasASlotInsideTheMatrix() {
        for (const PreviewKey &k : previewKeys()) {
            const auto slot = keySlot(k);
            QVERIFY2(slot.has_value(), k.name);
            QVERIFY2(*slot < proto::kKeySlots, k.name);
        }
    }
    void noTwoKeysShareASlot() {
        std::set<std::size_t> seen;
        for (const PreviewKey &k : previewKeys())
            QVERIFY2(seen.insert(*keySlot(k)).second, k.name);
    }
    void slotsWithoutAnLedAreNeverUsed() {
        // Seen on the real keyboard (docs/spike-2.md): index 0xff in the key-index table, or no light at all.
        // Slot 47 is listed as RWin by the table but lit nothing when driven alone (yellow, red and green
        // were tried); the calculator key is slot 102, which lit red when driven alone.
        const std::set<std::size_t> noLed = {23, 29, 88, 93, 99, 100, 107, 125, // no key
                                             10, 35, 53, 59, 75, 76, 87, 123,   // ISO/JIS, nothing lit
                                             47};                               // table says RWin, no LED
        for (const PreviewKey &k : previewKeys())
            QVERIFY2(noLed.count(*keySlot(k)) == 0, k.name);
    }
    // Pairs confirmed by the owner on a real 046a:00c4 by lighting the slot and looking.
    void hardwareConfirmedSlots() {
        const struct { const char *name; std::size_t slot; } confirmed[] = {
            {"W", 14}, {"A", 9}, {"S", 15}, {"D", 21},
            {"Left", 89}, {"Up", 94}, {"Down", 95}, {"Right", 101},
            {"Esc", 0}, {"KPEnter", 124}, {"Space", 41},
            {"Cherry", 6}, {"Fn", 71}, {"Calc", 102},
            {"Prev", 108}, {"PlayPause", 114}, {"Next", 120},
        };
        for (const auto &c : confirmed) QCOMPARE(slotOf(c.name), c.slot);
    }
    void theKeyNextToRightAltIsFnNotRWin() {
        QVERIFY(!previewKeyIndexByHid(0xE7).has_value()); // there is no RWin key on this keyboard
    }
    void consumerKeysAreIdentifiedByTheirKeymapEntries() {
        // The keyboard's own table marks these slots with flags 0x30 and a consumer-page usage in
        // (modifier, code): 0x0192 Calculator, 0xB6 Previous, 0xCD Play/Pause, 0xB5 Next. That is how
        // slot 102 was recognised as the calculator key after slot 47 turned out to have no LED.
        QCOMPARE(slotOf("Calc"), std::size_t(102));
        QCOMPARE(slotOf("Prev"), std::size_t(108));
        QCOMPARE(slotOf("PlayPause"), std::size_t(114));
        QCOMPARE(slotOf("Next"), std::size_t(120));
    }
    void specialKeysSitWhereTheOwnerSawThem() {
        // Calculator above NumLock; Previous, Play/Pause, Next above / * -.
        const auto &keys = previewKeys();
        auto find = [&](const char *n) -> const PreviewKey & {
            for (const PreviewKey &k : keys) if (std::string(k.name) == n) return k;
            QTest::qFail("missing key", __FILE__, __LINE__);
            return keys[0];
        };
        QCOMPARE(find("Calc").x, find("NumLk").x);
        QCOMPARE(find("Prev").x, find("KP/").x);
        QCOMPARE(find("PlayPause").x, find("KP*").x);
        QCOMPARE(find("Next").x, find("KP-").x);
        QVERIFY(find("Calc").y < find("NumLk").y);
        QCOMPARE(find("Cherry").y, find("Esc").y);
        QVERIFY(find("Cherry").x > find("Esc").x && find("Cherry").x < find("F1").x);
    }
};

QTEST_APPLESS_MAIN(TstKeySlots)
#include "tst_key_slots.moc"
