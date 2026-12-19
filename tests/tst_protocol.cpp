#include <QtTest>

#include <algorithm>
#include <string>

#include "core/Protocol.h"
#include "tests/StaticHelpers.h"

using namespace ccp;
using namespace ccp::proto;

namespace {

std::string toHex(const Report &r) {
    static const char d[] = "0123456789abcdef";
    std::string s;
    for (auto b : r) {
        s += d[b >> 4];
        s += d[b & 0xf];
    }
    return s;
}

// Golden packets are captured prefixes; the rest of the 64-byte report is zero.
std::string golden(const std::string &prefix) {
    return prefix + std::string(kReportSize * 2 - prefix.size(), '0');
}

} // namespace

struct VendorVector {
    const char *prefix; // captured prefix, remaining bytes are zero
    Mode mode;
    Brightness brightness;
    Speed speed;
    bool rainbow;
    Rgb color;
};

// Packets from the Cherry vendor tool, as recorded in cherryrgb-rs unit tests.
// NOT captured on our hardware: they prove the encoder matches the vendor's layout.
const VendorVector kVendorVectors[] = {
    {"04 69 01 06 09 00 00 55 00 00 03 02 00 01 ff", Mode::Wave, Brightness::High, Speed::Medium, true, {255, 0, 0}}, // wave - regular
    {"04 6b 01 06 09 00 00 55 00 00 03 04 00 01 ff", Mode::Wave, Brightness::High, Speed::VerySlow, true, {255, 0, 0}}, // wave - slow
    {"04 67 01 06 09 00 00 55 00 00 03 00 00 01 ff", Mode::Wave, Brightness::High, Speed::VeryFast, true, {255, 0, 0}}, // wave - fast
    {"04 68 01 06 09 00 00 55 00 00 03 01 00 01 ff", Mode::Wave, Brightness::High, Speed::Fast, true, {255, 0, 0}}, // wave - another speed
    {"04 69 01 06 09 00 00 55 00 01 03 01 00 01 ff", Mode::Spectrum, Brightness::High, Speed::Fast, true, {255, 0, 0}}, // spectrum - fast
    {"04 68 01 06 09 00 00 55 00 01 03 00 00 01 ff", Mode::Spectrum, Brightness::High, Speed::VeryFast, true, {255, 0, 0}}, // spectrum - fastest
    {"04 6c 01 06 09 00 00 55 00 01 03 04 00 01 ff", Mode::Spectrum, Brightness::High, Speed::VerySlow, true, {255, 0, 0}}, // spectrum - slow
    {"04 6b 01 06 09 00 00 55 00 01 03 03 00 01 ff", Mode::Spectrum, Brightness::High, Speed::Slow, true, {255, 0, 0}}, // breathing
    {"04 6c 01 06 09 00 00 55 00 02 03 03 00 01 ff", Mode::Breathing, Brightness::High, Speed::Slow, true, {255, 0, 0}}, // breathing - slow
    {"04 74 01 06 09 00 00 55 00 0a 03 03 00 01 ff", Mode::Rolling, Brightness::High, Speed::Slow, true, {255, 0, 0}}, // Rolling
    {"04 76 01 06 09 00 00 55 00 0c 03 03 00 01 ff", Mode::Curve, Brightness::High, Speed::Slow, true, {255, 0, 0}}, // Curve
    {"04 79 01 06 09 00 00 55 00 0f 03 03 00 01 ff", Mode::Scan, Brightness::High, Speed::Slow, true, {255, 0, 0}}, // Scan
    {"04 7c 01 06 09 00 00 55 00 12 03 03 00 01 ff", Mode::Radiation, Brightness::High, Speed::Slow, true, {255, 0, 0}}, // Radiation
    {"04 ee 01 06 09 00 00 55 00 12 03 03 00 00 7e 00 f4", Mode::Radiation, Brightness::High, Speed::Slow, false, {126, 0, 244}}, // Radiation
    {"04 ef 01 06 09 00 00 55 00 13 03 03 00 00 7e 00 f4", Mode::Ripples, Brightness::High, Speed::Slow, false, {126, 0, 244}}, // Ripples - slow
    {"04 ec 01 06 09 00 00 55 00 13 03 00 00 00 7e 00 f4", Mode::Ripples, Brightness::High, Speed::VeryFast, false, {126, 0, 244}}, // Rippples - fast
    {"04 ee 01 06 09 00 00 55 00 15 03 00 00 00 7e 00 f4", Mode::SingleKey, Brightness::High, Speed::VeryFast, false, {126, 0, 244}}, // Single Key
    {"04 dc 01 06 09 00 00 55 00 03 03 00 00 00 7e 00 f4", Mode::Static, Brightness::High, Speed::VeryFast, false, {126, 0, 244}}, // Static - Purple
    {"04 4d 01 06 09 00 00 55 00 03 03 00 00 00 e0 03 00", Mode::Static, Brightness::High, Speed::VeryFast, false, {224, 3, 0}}, // Static - Red
    {"04 52 01 06 09 00 00 55 00 08 03 00 00 00 e0 03 00", Mode::Custom, Brightness::High, Speed::VeryFast, false, {224, 3, 0}}, // Custom
};

std::string stripSpaces(std::string s) {
    s.erase(std::remove(s.begin(), s.end(), ' '), s.end());
    return s;
}

class TstProtocol : public QObject {
    Q_OBJECT
private slots:
    // Captured from cherryrgb_cli 0.2.10 on a 046a:00c4.
    void transactionFraming() {
        QCOMPARE(toHex(transactionStart()), golden("04010001"));
        QCOMPARE(toHex(transactionEnd()), golden("04020002"));
    }
    void trailerMatchesCapture() {
        QCOMPARE(toHex(setTrailer()), golden("04750006011800550100"));
    }
    void staticColorsLowBrightness_data() {
        QTest::addColumn<quint8>("r");
        QTest::addColumn<quint8>("g");
        QTest::addColumn<quint8>("b");
        QTest::addColumn<QString>("prefix");
        QTest::newRow("red") << quint8(255) << quint8(0) << quint8(0)
                             << "04690106090000550003010200" "00ff0000";
        QTest::newRow("green") << quint8(0) << quint8(255) << quint8(0)
                               << "04690106090000550003010200" "0000ff00";
        QTest::newRow("blue") << quint8(0) << quint8(0) << quint8(255)
                              << "04690106090000550003010200" "000000ff";
    }
    void staticColorsLowBrightness() {
        QFETCH(quint8, r);
        QFETCH(quint8, g);
        QFETCH(quint8, b);
        QFETCH(QString, prefix);
        QCOMPARE(toHex(setStatic({r, g, b}, Brightness::Low)), golden(prefix.toStdString()));
    }
    void brightnessLevelsGreen_data() {
        QTest::addColumn<int>("level");
        QTest::addColumn<QString>("prefix");
        // Byte 10 is brightness, byte 11 speed (medium), green at byte 15.
        QTest::newRow("off") << 0 << QString("046801060900005500030002000000ff00");
        QTest::newRow("low") << 1 << QString("046901060900005500030102000000ff00");
        QTest::newRow("medium") << 2 << QString("046a01060900005500030202000000ff00");
        QTest::newRow("high") << 3 << QString("046b01060900005500030302000000ff00");
        QTest::newRow("full") << 4 << QString("046c01060900005500030402000000ff00");
    }
    void brightnessLevelsGreen() {
        QFETCH(int, level);
        QFETCH(QString, prefix);
        const auto r = setStatic({0, 255, 0}, static_cast<Brightness>(level));
        QCOMPARE(toHex(r), golden(prefix.toStdString()));
    }
    void animationMatchesVendorTraffic_data() {
        QTest::addColumn<int>("index");
        for (std::size_t i = 0; i < std::size(kVendorVectors); ++i)
            QTest::newRow(kVendorVectors[i].prefix) << static_cast<int>(i);
    }
    void animationMatchesVendorTraffic() {
        QFETCH(int, index);
        const VendorVector &v = kVendorVectors[index];
        Effect e;
        e.mode = v.mode;
        e.brightness = v.brightness;
        e.speed = v.speed;
        e.rainbow = v.rainbow;
        e.color = v.color;
        QCOMPARE(toHex(setAnimation(e)), golden(stripSpaces(v.prefix)));
    }
    void customChunksMatchVendorClearFrame() {
        // The vendor tool's "all keys off" frame: 7 chunks, zero data.
        const char *expected[] = {"0443000b380000", "047b000b383800", "04b3000b387000",
                                  "04eb000b38a800", "0423010b38e000", "045c000b381801",
                                  "0486000b2a5001"};
        const Frame black{};
        for (std::size_t i = 0; i < kCustomChunkCount; ++i)
            QCOMPARE(toHex(*customLedChunk(black, i)), golden(expected[i]));
    }
    void customChunkPlacesColoursInOrder() {
        Frame f{};
        f[0] = {0x11, 0x11, 0x11};
        f[1] = {0xff, 0, 0};
        f[2] = {0, 0xff, 0};
        f[3] = {0, 0, 0xff};
        f[4] = {0xee, 0xee, 0xee};
        const Report r = *customLedChunk(f, 0);
        const std::uint8_t expected[] = {0x11, 0x11, 0x11, 0xff, 0, 0, 0, 0xff, 0, 0, 0, 0xff, 0xee, 0xee, 0xee};
        for (std::size_t i = 0; i < sizeof(expected); ++i)
            QCOMPARE(r[8 + i], expected[i]);
        QVERIFY(isValid(r));
    }
    void customChunkSplitsAcrossBoundary() {
        // 56 bytes per chunk is not divisible by 3: key 18 spans chunks 0 and 1.
        Frame f{};
        f[18] = {1, 2, 3};
        QCOMPARE((*customLedChunk(f, 0))[8 + 54], std::uint8_t(1));
        QCOMPARE((*customLedChunk(f, 0))[8 + 55], std::uint8_t(2));
        QCOMPARE((*customLedChunk(f, 1))[8 + 0], std::uint8_t(3));
    }
    void lastKeyLandsInLastChunk() {
        Frame f{};
        f[kKeySlots - 1] = {7, 8, 9};
        const Report last = *customLedChunk(f, kCustomChunkCount - 1);
        QCOMPARE(last[4], std::uint8_t(42)); // shorter final chunk
        QCOMPARE(last[8 + 39], std::uint8_t(7));
        QCOMPARE(last[8 + 41], std::uint8_t(9));
    }
    void anOutOfRangeChunkIsRefusedNotBuiltAsAnUnknownPacketShape() {
        QVERIFY(!customLedChunk(Frame{}, kCustomChunkCount).has_value());
        QVERIFY(!customLedChunk(Frame{}, 99).has_value());
        QVERIFY(customLedChunk(Frame{}, kCustomChunkCount - 1).has_value());
    }
    void customHeaderIsTheChoiceCopiedFromCherryrgb() {
        // The vendor-tool vector for Custom has speed 0 (VeryFast) and the colour of whatever was selected;
        // cherryrgb-rs, which works on other models, sends speed Slow and black. We send the second, and per-key frames
        // with that header were verified on a 00c4 (docs/spike-2.md, S2b). This test pins what we send, so that
        // changing it is a deliberate decision, not an accident.
        Effect expected;
        expected.mode = Mode::Custom;
        expected.brightness = Brightness::High;
        expected.speed = Speed::Slow;
        const auto reports = customFrameTransaction(Frame{}, Brightness::High);
        QCOMPARE(toHex(reports[1]), toHex(setAnimation(expected)));
    }
    void customTransactionOrder() {
        const auto reports = customFrameTransaction(Frame{}, Brightness::Full);
        QCOMPARE(reports.size(), std::size_t(4 + kCustomChunkCount));
        QCOMPARE(reports[0][3], std::uint8_t(0x01));
        QCOMPARE(reports[1][3], std::uint8_t(0x06));
        QCOMPARE(reports[1][9], std::uint8_t(0x08)); // Custom mode
        QCOMPARE(reports[3][3], std::uint8_t(0x02));
        for (std::size_t i = 4; i < reports.size(); ++i) {
            QCOMPARE(reports[i][3], std::uint8_t(0x0B));
            QVERIFY(isValid(reports[i]));
        }
    }
    void fullTransactionIsValid() {
        for (const auto &r : staticColorTransaction({10, 20, 30}, Brightness::High))
            QVERIFY(isValid(r));
    }
    void validatorRejectsCorruption() {
        Report r = setStatic({1, 2, 3}, Brightness::Full);
        QVERIFY(isValid(r));
        r[20] ^= 0x01;
        QVERIFY(!isValid(r));
        Report s = transactionStart();
        s[0] = 0x05;
        QVERIFY(!isValid(s));
    }
};

QTEST_APPLESS_MAIN(TstProtocol)
#include "tst_protocol.moc"
