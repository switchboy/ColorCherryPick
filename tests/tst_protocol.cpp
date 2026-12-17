#include <QtTest>

#include <string>

#include "core/Protocol.h"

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
