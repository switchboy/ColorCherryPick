#include <QtTest>

#include "backend/FakeBackend.h"
#include "tests/BackendContract.h"

using namespace ccp;

class TstFakeBackend : public QObject {
    Q_OBJECT
    contract::Factory make = [] { return std::make_unique<FakeBackend>(); };

private slots:
    // Shared contract.
    void contract_startsClosed() { contract::startsClosed(make); }
    void contract_applyBeforeOpen() { contract::applyBeforeOpenIsNotConnected(make); }
    void contract_openThenApply() { contract::openThenApplySucceeds(make); }
    void contract_openIdempotent() { contract::openIsIdempotent(make); }
    void contract_closeIdempotent() { contract::closeIsIdempotentAndBlocksApply(make); }
    void contract_reopen() { contract::canReopenAfterClose(make); }

    // Fake specific behaviour.
    void recordsApplied() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        QVERIFY(b.applyStatic({1, 2, 3}, proto::Brightness::High).ok());
        QCOMPARE(b.applied().size(), std::size_t(1));
        QCOMPARE(b.applied()[0].color, (Rgb{1, 2, 3}));
        QCOMPARE(b.applied()[0].brightness, proto::Brightness::High);
    }
    void missingDeviceFailsOpen() {
        FakeBackend b;
        b.setDevicePresent(false);
        const Status s = b.open();
        QCOMPARE(s.code(), ErrorCode::DeviceNotFound);
        QVERIFY(!b.isOpen());
    }
    void ioErrorClosesBackend() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        b.failNextApply(ErrorCode::IoError);
        QCOMPARE(b.applyStatic({0, 0, 0}, proto::Brightness::Low).code(), ErrorCode::IoError);
        QVERIFY(!b.isOpen());
        QVERIFY(b.applied().empty());
        // Recovers after reopening, failure was one-shot.
        QVERIFY(b.open().ok());
        QVERIFY(b.applyStatic({0, 0, 0}, proto::Brightness::Low).ok());
    }
    void protocolErrorKeepsBackendOpen() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        b.failNextApply(ErrorCode::ProtocolError);
        QCOMPARE(b.applyStatic({0, 0, 0}, proto::Brightness::Low).code(),
                 ErrorCode::ProtocolError);
        QVERIFY(b.isOpen());
    }
};

QTEST_APPLESS_MAIN(TstFakeBackend)
#include "tst_fake_backend.moc"
