// Runs the backend contract against the REAL keyboard. Changes its lighting.
// Opt in with CCP_HARDWARE_TESTS=1. Finishes by setting a known colour because
// the keyboard cannot report its state back: CCP_RESTORE_COLOR (default #00ff00),
// medium brightness.

#include <QtTest>

#include "backend/HidrawBackend.h"
#include "tests/BackendContract.h"

using namespace ccp;

class TstHidrawHardware : public QObject {
    Q_OBJECT
    contract::Factory make = [] { return std::make_unique<HidrawBackend>(); };

private slots:
    void initTestCase() {
        if (qEnvironmentVariable("CCP_HARDWARE_TESTS") != "1")
            QSKIP("Set CCP_HARDWARE_TESTS=1 to run against the real keyboard");
    }

    void contract_startsClosed() { contract::startsClosed(make); }
    void contract_applyBeforeOpen() { contract::applyBeforeOpenIsNotConnected(make); }
    void contract_openThenApply() { contract::openThenApplySucceeds(make); }
    void contract_openIdempotent() { contract::openIsIdempotent(make); }
    void contract_closeIdempotent() { contract::closeIsIdempotentAndBlocksApply(make); }
    void contract_reopen() { contract::canReopenAfterClose(make); }
    void contract_writesBeforeOpen() { contract::writesBeforeOpenAreNotConnected(make); }
    void contract_customRejected() { contract::customModeIsRejectedByApplyEffect(make); }

    void allBrightnessLevelsAccepted() {
        HidrawBackend b;
        QVERIFY(b.open().ok());
        for (auto level : {proto::Brightness::Off, proto::Brightness::Low, proto::Brightness::Medium,
                           proto::Brightness::High, proto::Brightness::Full}) {
            const Status s = b.applyStatic({255, 0, 0}, level);
            QVERIFY2(s.ok(), s.message().c_str());
        }
    }

    void cleanupTestCase() {
        if (qEnvironmentVariable("CCP_HARDWARE_TESTS") != "1") return;
        const auto color = parseHexColor(
            qEnvironmentVariable("CCP_RESTORE_COLOR", "#00ff00").toStdString());
        HidrawBackend b;
        QVERIFY(b.open().ok());
        const Status s = b.applyStatic(color.value_or(Rgb{0, 255, 0}), proto::Brightness::Medium);
        QVERIFY2(s.ok(), s.message().c_str());
    }
};

QTEST_APPLESS_MAIN(TstHidrawHardware)
#include "tst_hidraw_hardware.moc"
