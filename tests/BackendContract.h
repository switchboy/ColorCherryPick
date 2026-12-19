#pragma once

// Behaviour every KeyboardBackend must satisfy. Backend specific test files call
// these with a factory; the same checks run against the fake and, opt-in, real hardware.
// A factory must return a closed backend whose device is available.

#include <QtTest>

#include <functional>
#include <memory>

#include "backend/KeyboardBackend.h"
#include "core/KeyTable.h"
#include "tests/StaticHelpers.h"

namespace ccp::contract {

using Factory = std::function<std::unique_ptr<KeyboardBackend>()>;

inline const Rgb kGreen{0, 255, 0};
inline const auto kBright = proto::Brightness::Medium;

inline void startsClosed(const Factory &make) {
    auto b = make();
    QVERIFY(!b->isOpen());
}

inline void applyBeforeOpenIsNotConnected(const Factory &make) {
    auto b = make();
    const Status s = applyStatic(*b, kGreen, kBright);
    QVERIFY(!s.ok());
    QCOMPARE(s.code(), ErrorCode::NotConnected);
}

inline void openThenApplySucceeds(const Factory &make) {
    auto b = make();
    QVERIFY2(b->open().ok(), "open failed");
    QVERIFY(b->isOpen());
    const Status s = applyStatic(*b, kGreen, kBright);
    QVERIFY2(s.ok(), s.message().c_str());
}

inline void openIsIdempotent(const Factory &make) {
    auto b = make();
    QVERIFY(b->open().ok());
    QVERIFY(b->open().ok());
    QVERIFY(b->isOpen());
}

inline void closeIsIdempotentAndBlocksApply(const Factory &make) {
    auto b = make();
    b->close(); // not open: must not misbehave
    QVERIFY(b->open().ok());
    b->close();
    b->close();
    QVERIFY(!b->isOpen());
    QCOMPARE(applyStatic(*b, kGreen, kBright).code(), ErrorCode::NotConnected);
}

inline void canReopenAfterClose(const Factory &make) {
    auto b = make();
    QVERIFY(b->open().ok());
    b->close();
    QVERIFY(b->open().ok());
    QVERIFY(applyStatic(*b, kGreen, kBright).ok());
}

inline void writesBeforeOpenAreNotConnected(const Factory &make) {
    auto b = make();
    proto::Effect e;
    e.mode = proto::Mode::Wave;
    QCOMPARE(b->applyEffect(e).code(), ErrorCode::NotConnected);
    QCOMPARE(b->applyFrame(proto::Frame{}, kBright).code(), ErrorCode::NotConnected);
}

// Sends nothing, so it is safe on real hardware.
inline void customModeIsRejectedByApplyEffect(const Factory &make) {
    auto b = make();
    QVERIFY(b->open().ok());
    proto::Effect e;
    e.mode = proto::Mode::Custom;
    QCOMPARE(b->applyEffect(e).code(), ErrorCode::InvalidArgument);
    QVERIFY(b->isOpen()); // a bad request must not drop the connection
}

inline void readKeyTableBeforeOpenIsNotConnected(const Factory &make) {
    auto b = make();
    KeyTable table;
    QCOMPARE(b->readKeyTable(table).code(), ErrorCode::NotConnected);
}

} // namespace ccp::contract
