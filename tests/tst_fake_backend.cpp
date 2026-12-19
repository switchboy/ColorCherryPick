#include <QtTest>

#include "tests/support/FakeBackend.h"
#include "tests/StaticHelpers.h"
#include "tests/Capture00c4.h"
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
    void contract_writesBeforeOpen() { contract::writesBeforeOpenAreNotConnected(make); }
    void contract_customRejected() { contract::customModeIsRejectedByApplyEffect(make); }
    void contract_readKeyTableBeforeOpen() { contract::readKeyTableBeforeOpenIsNotConnected(make); }

    // Fake specific behaviour.
    void recordsApplied() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        QVERIFY(applyStatic(b, {1, 2, 3}, proto::Brightness::High).ok());
        QCOMPARE(b.applied().size(), std::size_t(1));
        QCOMPARE(b.applied()[0].color, (Rgb{1, 2, 3}));
        QCOMPARE(b.applied()[0].brightness, proto::Brightness::High);
    }
    void recordsEffectFields() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        proto::Effect e;
        e.mode = proto::Mode::Ripples;
        e.color = {9, 8, 7};
        e.speed = proto::Speed::Slow;
        e.rainbow = true;
        QVERIFY(b.applyEffect(e).ok());
        QCOMPARE(b.applied().back().mode, proto::Mode::Ripples);
        QCOMPARE(b.applied().back().speed, proto::Speed::Slow);
        QVERIFY(b.applied().back().rainbow);
    }
    void recordsFrames() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        proto::Frame f{};
        f[17] = {1, 2, 3};
        QVERIFY(b.applyFrame(f, proto::Brightness::High).ok());
        QCOMPARE(b.frames().size(), std::size_t(1));
        QCOMPARE(b.frames()[0].frame[17], (Rgb{1, 2, 3}));
        QCOMPARE(b.frames()[0].brightness, proto::Brightness::High);
        QVERIFY(b.applied().empty()); // frames and effects are tracked separately
    }
    void customEffectIsInvalidArgument() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        proto::Effect e;
        e.mode = proto::Mode::Custom;
        QCOMPARE(b.applyEffect(e).code(), ErrorCode::InvalidArgument);
        QVERIFY(b.applied().empty());
    }
    void frameFailureInjectionAlsoWorks() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        b.script({fake::failNext(fake::Op::Any, 1, ErrorCode::IoError)});
        QCOMPARE(b.applyFrame(proto::Frame{}, proto::Brightness::Low).code(), ErrorCode::IoError);
        QVERIFY(b.isOpen()); // a backend never closes itself: the caller does
        b.close();
        QVERIFY(!b.isOpen());
    }
    void readKeyTableReturnsWhatWasConfigured() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        KeyTable out;
        QCOMPARE(b.readKeyTable(out).code(), ErrorCode::Unsupported); // nothing configured
        b.setKeyTable(*parseKeyTable(testdata::kInfo00c4, testdata::kKeymap00c4, testdata::kIndexes00c4));
        QVERIFY(b.readKeyTable(out).ok());
        QCOMPARE(out.hid(14).value_or(0), std::uint8_t(0x1A));
        QVERIFY(b.applied().empty() && b.frames().empty()); // reading never writes
    }
    void readKeyTableFailsLikeAnyOtherCallWhenInjected() {
        FakeBackend b;
        b.setKeyTable(*parseKeyTable(testdata::kInfo00c4, testdata::kKeymap00c4, testdata::kIndexes00c4));
        QVERIFY(b.open().ok());
        b.script({fake::failNext(fake::Op::Any, 1, ErrorCode::IoError)});
        KeyTable out;
        QCOMPARE(b.readKeyTable(out).code(), ErrorCode::IoError);
        QVERIFY(b.isOpen());
        b.close();
        QVERIFY(!b.isOpen());
    }
    void theDeviceIsReportedOnlyWhileOpen() {
        FakeBackend b;
        QVERIFY(!b.device().has_value());
        QVERIFY(b.open().ok());
        QCOMPARE(b.device()->productId, std::uint16_t(0x00C4)); // an unconfigured fake is a 00c4
        b.setDevice({0x046a, 0x00B7});
        QCOMPARE(b.device()->productId, std::uint16_t(0x00B7));
        b.close();
        QVERIFY(!b.device().has_value());
    }
    void aFakeHasOneKeyboardUnlessToldOtherwiseAndCanSelectBetweenSeveral() {
        FakeBackend b;
        QCOMPARE(b.availableDevices().size(), std::size_t(1));
        b.setAvailableDevices({{0x046a, 0x00C4, "port-a"}, {0x046a, 0x00B7, "port-b"}});
        QCOMPARE(b.availableDevices().size(), std::size_t(2));
        b.selectDevice("port-b");
        QVERIFY(b.open().ok());
        QCOMPARE(b.device()->productId, std::uint16_t(0x00B7));
        b.close();
        b.selectDevice("port-zzz"); // not there: never another one
        QCOMPARE(b.open().code(), ErrorCode::DeviceNotFound);
        b.selectDevice("");
        QVERIFY(b.open().ok());
        QCOMPARE(b.device()->productId, std::uint16_t(0x00C4)); // the first
    }
    void aFakeThatMismatchesUnlessLooseFailsLikeAStrictCheckWouldAndLooseLetsItThrough() {
        FakeBackend b;
        b.script({fake::failWhileStrict()});
        QVERIFY(b.open().ok());
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::ProtocolError);
        QVERIFY(b.isOpen()); // a backend never closes itself
        b.setLooseEcho(true);
        QVERIFY(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).ok());
        QCOMPARE(b.applied().size(), std::size_t(1));
    }
    // ---- the script: which call of which operation does what ---------------------------------------------
    void theNextNCallsOfAnOperationFailAndThenItWorksAgain() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        b.script({fake::failNext(fake::Op::ApplyFrame, 2, ErrorCode::PartialFrame)});
        QCOMPARE(b.applyFrame(proto::Frame{}, proto::Brightness::Low).code(), ErrorCode::PartialFrame);
        QCOMPARE(b.applyFrame(proto::Frame{}, proto::Brightness::Low).code(), ErrorCode::PartialFrame);
        QVERIFY(b.applyFrame(proto::Frame{}, proto::Brightness::Low).ok());
        QCOMPARE(b.frames().size(), std::size_t(1)); // failed calls record nothing
        QVERIFY(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).ok()); // another operation was never involved
    }
    void onlyTheNthCallFails() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        b.script({fake::failNth(fake::Op::ApplyEffect, 2, ErrorCode::IoError)});
        QVERIFY(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).ok());
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::IoError);
        QVERIFY(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).ok());
    }
    void everyCallFailsWhenTheRuleSaysAlways() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        b.script({fake::failAlways(fake::Op::ApplyEffect, ErrorCode::IoError)});
        for (int i = 0; i < 3; ++i) QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::IoError);
        QVERIFY(b.applyFrame(proto::Frame{}, proto::Brightness::Low).ok()); // frames are not named by the rule
    }
    void anyCountsEffectsFramesAndTableReadsTogether() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        b.setKeyTable(KeyTable{});
        b.script({fake::failNth(fake::Op::Any, 3, ErrorCode::Timeout)});
        QVERIFY(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).ok());                  // 1
        QVERIFY(b.applyFrame(proto::Frame{}, proto::Brightness::Low).ok());                // 2
        KeyTable t;
        QCOMPARE(b.readKeyTable(t).code(), ErrorCode::Timeout);                            // 3
        QVERIFY(b.readKeyTable(t).ok());                                                   // 4
    }
    void writeCountsEffectsAndFramesButNotReads() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        b.setKeyTable(KeyTable{});
        b.script({fake::failNth(fake::Op::Write, 2, ErrorCode::IoError)});
        KeyTable t;
        QVERIFY(b.readKeyTable(t).ok());                                                   // not a write
        QVERIFY(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).ok());                  // write 1
        QCOMPARE(b.applyFrame(proto::Frame{}, proto::Brightness::Low).code(), ErrorCode::IoError); // write 2
    }
    void theFirstMatchingRuleWinsAndASecondScriptStartsFromScratch() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        b.script({fake::failNext(fake::Op::ApplyEffect, 1, ErrorCode::Timeout), fake::failAlways(fake::Op::ApplyEffect, ErrorCode::IoError)});
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::Timeout);
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::IoError);
        b.script({fake::failNext(fake::Op::ApplyEffect, 1, ErrorCode::ProtocolError)}); // counters restart
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::ProtocolError);
        QVERIFY(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).ok());
    }
    void theThenHookRunsOncePerFailureAfterwards() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        int hooks = 0;
        b.script({fake::failNext(fake::Op::ApplyFrame, 2, ErrorCode::PartialFrame, [&](FakeBackend &f) {
                      ++hooks;
                      f.setDevice({0x046a, 0x00B7}); // a hook may change the fake: it runs outside the lock
                  })});
        (void)b.applyFrame(proto::Frame{}, proto::Brightness::Low);
        QCOMPARE(hooks, 1);
        QCOMPARE(b.availableDevices().at(0).productId, std::uint16_t(0x00B7));
        (void)b.applyFrame(proto::Frame{}, proto::Brightness::Low);
        (void)b.applyFrame(proto::Frame{}, proto::Brightness::Low); // succeeds: no hook
        QCOMPARE(hooks, 2);
    }
    void keyTableReadsAnswerInTurnAndTheLastOneRepeats() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        KeyTable one, two;
        one.info[0] = 1;
        two.info[0] = 2;
        b.script({fake::answerReads({one, std::nullopt, two})});
        KeyTable t;
        QVERIFY(b.readKeyTable(t).ok());
        QCOMPARE(t.info[0], std::uint8_t(1));
        QCOMPARE(b.readKeyTable(t).code(), ErrorCode::ProtocolError); // nullopt: that read fails
        QVERIFY(b.readKeyTable(t).ok());
        QCOMPARE(t.info[0], std::uint8_t(2));
        QVERIFY(b.readKeyTable(t).ok());
        QCOMPARE(t.info[0], std::uint8_t(2)); // the last answer repeats
        QCOMPARE(b.keyTableReads(), 4);
    }
    void aStrictKeyboardFailsWritesUntilLooseEchoIsOn() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        b.script({fake::failWhileStrict()});
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::ProtocolError);
        QCOMPARE(b.applyFrame(proto::Frame{}, proto::Brightness::Low).code(), ErrorCode::ProtocolError);
        b.setLooseEcho(true);
        QVERIFY(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).ok());
        QVERIFY(b.applyFrame(proto::Frame{}, proto::Brightness::Low).ok());
    }
    void callsOnAClosedFakeAreNotConnectedWhateverTheScriptSays() {
        FakeBackend b;
        b.script({fake::failAlways(fake::Op::Any, ErrorCode::IoError)});
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::NotConnected);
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
        b.script({fake::failNext(fake::Op::Any, 1, ErrorCode::IoError)});
        QCOMPARE(applyStatic(b, {0, 0, 0}, proto::Brightness::Low).code(), ErrorCode::IoError);
        QVERIFY(b.isOpen());
        b.close();
        QVERIFY(!b.isOpen());
        QVERIFY(b.applied().empty());
        // Recovers after reopening, failure was one-shot.
        QVERIFY(b.open().ok());
        QVERIFY(applyStatic(b, {0, 0, 0}, proto::Brightness::Low).ok());
    }
    void protocolErrorKeepsBackendOpen() {
        FakeBackend b;
        QVERIFY(b.open().ok());
        b.script({fake::failNext(fake::Op::Any, 1, ErrorCode::ProtocolError)});
        QCOMPARE(applyStatic(b, {0, 0, 0}, proto::Brightness::Low).code(),
                 ErrorCode::ProtocolError);
        QVERIFY(b.isOpen());
    }
};

QTEST_APPLESS_MAIN(TstFakeBackend)
#include "tst_fake_backend.moc"
