// Runs the backend contract against the REAL keyboard. Changes its lighting.
// Opt in with CCP_HARDWARE_TESTS=1. Finishes by setting a known colour because
// the keyboard cannot report its state back: CCP_RESTORE_COLOR (default #00ff00),
// medium brightness.

#include <QtTest>

#include "backend/HidrawBackend.h"
#include "tests/StaticHelpers.h"
#include "core/Models.h"
#include "tests/BackendContract.h"
#include "tests/Capture00c4.h"

using namespace ccp;

class TstHidrawHardware : public QObject {
    Q_OBJECT
    contract::Factory make = [] { return std::make_unique<HidrawBackend>(); };

private slots:
    void initTestCase() {
        if (qEnvironmentVariable("CCP_HARDWARE_TESTS") != "1")
            QSKIP("Set CCP_HARDWARE_TESTS=1 to run against the real keyboard");
        // These tests WRITE lighting, many times. Only the model this suite was written on may be written to, the same
        // gate the app applies: another Cherry keyboard (or a board in service mode) is skipped, never driven.
        HidrawBackend probe;
        if (!probe.open().ok()) QSKIP("no keyboard found");
        const auto device = probe.device();
        if (!device || device->productId != 0x00C4)
            QSKIP("the connected keyboard is not a 046a:00c4: the lighting tests only run on the model they were verified on");
        if (writeBlockReason(device->productId)) QSKIP("the app itself would refuse to write to this keyboard");
    }

    void contract_startsClosed() { contract::startsClosed(make); }
    void contract_applyBeforeOpen() { contract::applyBeforeOpenIsNotConnected(make); }
    void contract_openThenApply() { contract::openThenApplySucceeds(make); }
    void contract_openIdempotent() { contract::openIsIdempotent(make); }
    void contract_closeIdempotent() { contract::closeIsIdempotentAndBlocksApply(make); }
    void contract_reopen() { contract::canReopenAfterClose(make); }
    void contract_writesBeforeOpen() { contract::writesBeforeOpenAreNotConnected(make); }
    void contract_customRejected() { contract::customModeIsRejectedByApplyEffect(make); }
    void contract_readKeyTableBeforeOpen() { contract::readKeyTableBeforeOpenIsNotConnected(make); }

    // Read-only: safe on any Cherry keyboard of this family.
    void readKeyTableOfTheRealKeyboard() {
        HidrawBackend b;
        QVERIFY(b.open().ok());
        KeyTable t;
        const Status s = b.readKeyTable(t);
        QVERIFY2(s.ok(), s.message().c_str());
        int keys = 0;
        for (std::size_t i = 0; i < proto::kKeySlots; ++i) keys += t.hasKey(i) ? 1 : 0;
        QVERIFY2(keys > 20, "a keyboard with fewer than 20 keys?");
        const KeyTable known = *parseKeyTable(testdata::kInfo00c4, testdata::kKeymap00c4, testdata::kIndexes00c4);
        if (t.info != known.info) QSKIP("not the 00c4 the golden data was captured on");
        for (std::size_t i = 0; i < proto::kKeySlots; ++i) {
            QCOMPARE(t.entries[i].flags, known.entries[i].flags);
            QCOMPARE(t.entries[i].code, known.entries[i].code);
            QCOMPARE(t.entries[i].index, known.entries[i].index);
        }
    }
    void allBrightnessLevelsAccepted() {
        HidrawBackend b;
        QVERIFY(b.open().ok());
        for (auto level : {proto::Brightness::Off, proto::Brightness::Low, proto::Brightness::Medium,
                           proto::Brightness::High, proto::Brightness::Full}) {
            const Status s = applyStatic(b, {255, 0, 0}, level);
            QVERIFY2(s.ok(), s.message().c_str());
        }
    }

    void cleanupTestCase() {
        if (qEnvironmentVariable("CCP_HARDWARE_TESTS") != "1") return;
        const auto color = parseHexColor(
            qEnvironmentVariable("CCP_RESTORE_COLOR", "#00ff00").toStdString());
        HidrawBackend b;
        QVERIFY(b.open().ok());
        const Status s = applyStatic(b, color.value_or(Rgb{0, 255, 0}), proto::Brightness::Medium);
        QVERIFY2(s.ok(), s.message().c_str());
    }
};

QTEST_APPLESS_MAIN(TstHidrawHardware)
#include "tst_hidraw_hardware.moc"
