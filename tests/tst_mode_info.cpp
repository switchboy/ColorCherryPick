#include <QtTest>

#include <set>
#include <string>

#include "core/ModeInfo.h"

using namespace ccp;
using proto::Mode;

class TstModeInfo : public QObject {
    Q_OBJECT
private slots:
    void listsTheTenVerifiedModesAndNotCustom() {
        QCOMPARE(selectableModes().size(), std::size_t(10));
        QVERIFY(modeInfo(Mode::Custom) == nullptr);
        std::set<Mode> seen;
        std::set<std::string> names;
        for (const ModeInfo &m : selectableModes()) {
            QVERIFY(seen.insert(m.mode).second);
            QVERIFY(names.insert(m.name).second);
            QVERIFY(std::string(m.description).size() > 10);
        }
    }
    void colourlessModesMatchWhatWasObserved() {
        for (const ModeInfo &m : selectableModes()) {
            const bool expectColour = m.mode != Mode::Spectrum && m.mode != Mode::Rolling;
            QCOMPARE(m.usesColor, expectColour);
        }
    }
    void onlyWaveOffersRainbow() {
        for (const ModeInfo &m : selectableModes())
            QCOMPARE(m.supportsRainbow, m.mode == Mode::Wave);
    }
    void reactiveModesAreTheThreeThatReactToKeys() {
        std::set<Mode> reactive;
        for (const ModeInfo &m : selectableModes())
            if (m.reactive) reactive.insert(m.mode);
        QCOMPARE(reactive, (std::set<Mode>{Mode::Radiation, Mode::Ripples, Mode::SingleKey}));
    }
    void staticAndScanHaveNoSpeed() {
        QVERIFY(!modeInfo(Mode::Static)->supportsSpeed);
        QVERIFY(!modeInfo(Mode::Scan)->supportsSpeed);
        QVERIFY(modeInfo(Mode::Ripples)->supportsSpeed);
    }
};

QTEST_APPLESS_MAIN(TstModeInfo)
#include "tst_mode_info.moc"
