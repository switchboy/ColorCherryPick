#include <QtTest>

#include <algorithm>

#include "core/KeySlots.h"
#include "core/KeyTable.h"
#include "tests/Capture00c4.h"

using namespace ccp;
using namespace ccp::testdata;

namespace {
std::string hex(const proto::Report &r, std::size_t n = 7) {
    static const char d[] = "0123456789abcdef";
    std::string s;
    for (std::size_t i = 0; i < n; ++i) { s += d[r[i] >> 4]; s += d[r[i] & 15]; }
    return s;
}
KeyTable realTable() { return *parseKeyTable(kInfo00c4, kKeymap00c4, kIndexes00c4); }
} // namespace

class TstKeyTable : public QObject {
    Q_OBJECT
private slots:
    // ---- the queries: the vendor tool's own "fetch device info" packets (cherryrgb-rs unit tests) ----
    void queriesAreTheVendorToolsFetchPackets() {
        const char *expected[] = {
            "04250003220000",                                                     // info
            "043f0007380000", "04770007383800", "04af0007387000", "04e7000738a800", // GetKeymap
            "041f010738e000", "04580007381801", "048200072a5001",
            "0453001b380000", "048b001b383800", "0499001b0e7000"};               // GetKeyIndexes
        const auto &queries = proto::keyTableQueries();
        QCOMPARE(queries.size(), std::size_t(11));
        for (std::size_t i = 0; i < queries.size(); ++i) {
            QCOMPARE(hex(proto::readQuery(queries[i])), std::string(expected[i]));
        }
    }
    void queriesCoverTheWholeTables() {
        std::size_t keymap = 0, indexes = 0;
        for (const auto &q : proto::keyTableQueries()) {
            if (q.command == proto::kCmdGetKeymap) keymap += q.length;
            if (q.command == proto::kCmdGetKeyIndexes) indexes += q.length;
        }
        QCOMPARE(keymap, proto::kKeySlots * 3);
        QCOMPARE(indexes, proto::kKeySlots);
    }
    // ---- replies: the checksum covers the header only -----------------------------------------------
    void aReplyIsValidWithAHeaderOnlyChecksum() {
        // Real reply to the first GetKeymap query: header 04 3f 00 07 38 00 00 00, then the data.
        proto::Report r{};
        r[0] = 0x04; r[1] = 0x3f; r[2] = 0x00; r[3] = 0x07; r[4] = 0x38;
        for (int i = 0; i < 0x38; ++i) r[8 + i] = kKeymap00c4[i];
        QVERIFY(proto::isValidReadReply(r));
        QVERIFY(!proto::isValid(r)); // our write-packet rule (checksum over everything) rejects it, as it must
        r[30] ^= 0xff;               // the data is not covered...
        QVERIFY(proto::isValidReadReply(r));
        r[4] = 0x37;                 // ...the header is
        QVERIFY(!proto::isValidReadReply(r));
    }
    void aReplyClaimingMoreDataThanFitsTheReportIsRefusedEvenWithAMatchingChecksum() {
        proto::Report r{};
        r[0] = 0x04; r[3] = 0x07; r[4] = 57; // 8 + 57 > 64
        std::uint16_t sum = 0;
        for (int i = 3; i <= 7; ++i) sum = std::uint16_t(sum + r[i]);
        r[1] = std::uint8_t(sum & 0xff); r[2] = std::uint8_t(sum >> 8);
        QVERIFY(!proto::isValidReadReply(r));
        r[4] = 56; // exactly fits
        sum = 0;
        for (int i = 3; i <= 7; ++i) sum = std::uint16_t(sum + r[i]);
        r[1] = std::uint8_t(sum & 0xff); r[2] = std::uint8_t(sum >> 8);
        QVERIFY(proto::isValidReadReply(r));
    }
    void aReplyOnAnotherReportIdIsRefused() {
        proto::Report r{};
        r[0] = 0x05;
        QVERIFY(!proto::isValidReadReply(r));
    }
    // ---- the table's own numbering ----------------------------------------------------------------------
    // The app places a colour by the position of an entry in the table. That equals the entry's "index" byte on the
    // 00c4 (checked here on the real capture); a table that numbers its keys differently was not verified, so it is
    // not used rather than guessed at.
    void theRealCaptureNumbersItsKeysByPosition() {
        for (std::size_t i = 0; i < proto::kKeySlots; ++i) {
            const auto idx = testdata::kIndexes00c4[i];
            QVERIFY2(idx == 0xff || idx == i, "slot position and index differ on the 00c4");
        }
    }
    void aTableWhoseIndexBytesDisagreeWithTheirPositionIsNotUsed() {
        std::vector<std::uint8_t> keymap(378, 0), indexes(126, 0xff), info(34, 0);
        keymap[0] = 0x20; keymap[2] = 0x29; indexes[0] = 7; // slot 0 claims to be LED 7
        QVERIFY(!parseKeyTable(info, keymap, indexes).has_value());
        indexes[0] = 0;
        QVERIFY(parseKeyTable(info, keymap, indexes).has_value());
    }
    void wrongSizedInputsAreRefused() {
        QVERIFY(!parseKeyTable(std::vector<std::uint8_t>(35), std::vector<std::uint8_t>(378), std::vector<std::uint8_t>(126)));
        QVERIFY(!parseKeyTable(std::vector<std::uint8_t>(34), std::vector<std::uint8_t>(379), std::vector<std::uint8_t>(126)));
        QVERIFY(!parseKeyTable(std::vector<std::uint8_t>(34), std::vector<std::uint8_t>(378), std::vector<std::uint8_t>(127)));
    }
    void twoReadsOfTheSameTableAreEqualAndOneChangedByteIsNot() {
        const KeyTable a = realTable();
        KeyTable b = realTable();
        QVERIFY(a == b);
        b.entries[14].code ^= 0x01;
        QVERIFY(!(a == b));
        KeyTable c = realTable();
        c.info[3] ^= 0x01;
        QVERIFY(!(a == c));
    }
    // ---- parsing the real table -----------------------------------------------------------------------
    void parsesTheRealCapture() {
        const KeyTable t = realTable();
        QCOMPARE(t.entries.size(), proto::kKeySlots);
        QCOMPARE(t.hid(0).value_or(0), std::uint8_t(0x29));      // Esc
        QCOMPARE(t.hid(14).value_or(0), std::uint8_t(0x1A));     // W
        QCOMPARE(t.hid(4).value_or(0), std::uint8_t(0xE1));      // LShift is a modifier entry
        QCOMPARE(t.hid(65).value_or(0), std::uint8_t(0xE6));     // RAlt
    }
    void knowsWhichSlotsHaveAKey() {
        const KeyTable t = realTable();
        for (std::size_t s : {23, 29, 88, 93, 99, 100, 107, 125}) QVERIFY2(!t.hasKey(s), std::to_string(s).c_str());
        for (std::size_t s : {0, 14, 41, 102, 124}) QVERIFY2(t.hasKey(s), std::to_string(s).c_str());
    }
    void recognisesConsumerKeysFromTheirUsages() {
        const KeyTable t = realTable();
        // flags 0x30 entries carry a consumer page usage: calculator 0x0192, previous 0xB6, play/pause 0xCD, next 0xB5
        QCOMPARE(slotForConsumerUsage(t, 0x0192).value_or(9999), std::size_t(102));
        QCOMPARE(slotForConsumerUsage(t, 0x00B6).value_or(9999), std::size_t(108));
        QCOMPARE(slotForConsumerUsage(t, 0x00CD).value_or(9999), std::size_t(114));
        QCOMPARE(slotForConsumerUsage(t, 0x00B5).value_or(9999), std::size_t(120));
        QVERIFY(!slotForConsumerUsage(t, 0x1234).has_value());
    }
    // THE equivalence test: what the keyboard says about itself equals the map we confirmed by eye.
    void theMapFromTheKeyboardEqualsTheMapConfirmedOnHardware() {
        const SlotMap derived = slotMapFromKeyTable(realTable());
        for (const auto &[hid, slot] : slotMap00c4()) {
            const auto it = derived.find(hid);
            QVERIFY2(it != derived.end(), std::to_string(int(hid)).c_str());
            QCOMPARE(it->second, slot);
        }
    }
    void duplicateUsagesKeepTheFirstTypingSlot() {
        // LCtrl (0xE0) is listed at slot 5 (flags 0x20) and slot 71 (flags 0xa0, the Fn key): the typing key wins.
        QCOMPARE(slotMapFromKeyTable(realTable()).at(0xE0), std::size_t(5));
    }
    void ifAUsageAppearsTwiceAmongTypingKeysTheFirstSlotWins() {
        std::vector<std::uint8_t> keymap(378), indexes(126, 0xff);
        auto set = [&](std::size_t slot, std::uint8_t code) {
            keymap[3 * slot] = 0x20; keymap[3 * slot + 2] = code; indexes[slot] = std::uint8_t(slot);
        };
        set(7, 0x1A);
        set(40, 0x1A); // the same usage again, later
        const auto t = parseKeyTable(std::vector<std::uint8_t>(34), keymap, indexes);
        QCOMPARE(slotMapFromKeyTable(*t).at(0x1A), std::size_t(7));
    }
    void entriesWithoutAKeyAreNotMapped() {
        const SlotMap m = slotMapFromKeyTable(realTable());
        for (const auto &[hid, slot] : m) QVERIFY(realTable().hasKey(slot));
    }
    // ---- bad input ------------------------------------------------------------------------------------
    void refusesTablesOfTheWrongSize() {
        auto shortMap = kKeymap00c4;
        shortMap.pop_back();
        QVERIFY(!parseKeyTable(kInfo00c4, shortMap, kIndexes00c4).has_value());
        auto shortIdx = kIndexes00c4;
        shortIdx.pop_back();
        QVERIFY(!parseKeyTable(kInfo00c4, kKeymap00c4, shortIdx).has_value());
        QVERIFY(!parseKeyTable({}, {}, {}).has_value());
    }
    void aTableWithoutAnyKeyHasNoUsableKeys() {
        const auto t = parseKeyTable(std::vector<std::uint8_t>(34), std::vector<std::uint8_t>(378),
                                     std::vector<std::uint8_t>(126, 0xff)); // 0xff everywhere: no slot has a key
        QVERIFY(t.has_value());
        QVERIFY(slotMapFromKeyTable(*t).empty());
    }
    void aTableOfZeroIndexesIsNotANumberingAndIsRefused() {
        QVERIFY(!parseKeyTable(std::vector<std::uint8_t>(34), std::vector<std::uint8_t>(378), std::vector<std::uint8_t>(126)));
    }
};

QTEST_APPLESS_MAIN(TstKeyTable)
#include "tst_key_table.moc"
