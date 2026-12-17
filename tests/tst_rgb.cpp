#include <QtTest>

#include "core/Rgb.h"

class TstRgb : public QObject {
    Q_OBJECT
private slots:
    void parsesWithAndWithoutHash() {
        const auto a = ccp::parseHexColor("00ff00");
        const auto b = ccp::parseHexColor("#00FF00");
        QVERIFY(a.has_value());
        QVERIFY(b.has_value());
        QCOMPARE(*a, (ccp::Rgb{0, 255, 0}));
        QCOMPARE(*a, *b);
    }
    void rejectsBadInput() {
        QVERIFY(!ccp::parseHexColor("").has_value());
        QVERIFY(!ccp::parseHexColor("#12345").has_value());
        QVERIFY(!ccp::parseHexColor("1234567").has_value());
        QVERIFY(!ccp::parseHexColor("gg0000").has_value());
    }
    void roundTrips() {
        QCOMPARE(ccp::toHexColor({0xff, 0x00, 0x80}), std::string("#ff0080"));
        QCOMPARE(*ccp::parseHexColor(ccp::toHexColor({1, 2, 3})), (ccp::Rgb{1, 2, 3}));
    }
};

QTEST_APPLESS_MAIN(TstRgb)
#include "tst_rgb.moc"
