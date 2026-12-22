#include <QtTest>

#include <atomic>
#include <csignal>
#include <memory>
#include <mutex>
#include <thread>
#include <chrono>

#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#include "backend/HidrawBackend.h"
#include "tests/StaticHelpers.h"
#include "tests/BackendContract.h"
#include "tests/Capture00c4.h"

using namespace ccp;

namespace {

enum class Mode {
    Echo, Silent, WrongEcho, HangUp, StaleThenEcho, NoiseBeforeEcho,
    NoiseThenWrongEcho,   // recognisable foreign reports, then a wrong reply on our channel
    SilentAfterFirst,     // echoes the first packet only
    WrongOnceThenSlowEnd, // first reply is wrong; later ones fine, but the End echo is late
    EndlessNoise,         // never echoes, keeps sending foreign reports
    ShortEcho,            // replies with a truncated report on our channel
    NoiseAfterEcho,       // echoes correctly, then sends a foreign report
    KeyTableDevice,       // a keyboard that answers the read queries with the real 00c4 table
    KeyTableNoisy,        // ditto, with a foreign report before every reply
    KeyTableBadChecksum,  // a reply whose header checksum is wrong
    KeyTableWrongCommand, // answers a keymap query as if it were another command
    KeyTableDiesHalfway,  // answers the first 5 packets, then nothing
    WrongEchoAtChunk,     // echoes everything, except the 6th packet (a data chunk) gets a wrong reply
    SilentFromChunk,      // echoes the first 6 packets, then goes quiet (in the middle of the data chunks)
    FloodThenEcho,        // a backlog of foreign reports is waiting when the connection opens
    EchoWithAChangedByte, // echoes every packet with one payload byte different (checksum still valid)
    EchoWithAChangedCommand, // echoes with another command byte (checksum still valid)
    LateWrongEchoThenEnd, // the first packet's reply is wrong AND late; the end echo comes promptly
};

// A simulated keyboard on one end of a SOCK_SEQPACKET pair (keeps message
// boundaries like hidraw does).
struct Device {
    std::mutex mutex;
    std::vector<proto::Report> received;
};

} // namespace

class TstHidrawBackend : public QObject {
    Q_OBJECT

    std::atomic<Mode> m_mode{Mode::Echo};
    std::shared_ptr<Device> m_device = std::make_shared<Device>();
    std::vector<std::thread> m_threads;

    HidrawBackend::Options options(int timeoutMs = 200) {
        HidrawBackend::Options o;
        o.timeoutMs = timeoutMs;
        o.opener = [this](int &fd) {
            int pair[2];
            if (::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair) != 0)
                return Status::failure(ErrorCode::IoError, "socketpair");
            const Mode mode = m_mode;
            if (mode == Mode::FloodThenEcho) {
                const unsigned char noise[] = {0x03, 0xde, 0xad, 0xbe, 0xef};
                for (int i = 0; i < 600; ++i)
                    if (::send(pair[1], noise, sizeof(noise), MSG_DONTWAIT | MSG_NOSIGNAL) < 0) break;
            }
            if (mode == Mode::StaleThenEcho) {
                const proto::Report stale = proto::transactionEnd();
                // A write that fails here only means the stale report is missing: the test then proves less, it cannot break.
                if (::write(pair[1], stale.data(), stale.size()) < 0) { /* see above */ }
            }
            const int deviceFd = pair[1];
            auto device = m_device;
            m_threads.emplace_back([deviceFd, mode, device] {
                proto::Report r;
                int count = 0;
                for (;;) {
                    const ssize_t n = ::read(deviceFd, r.data(), r.size());
                    if (n <= 0) break;
                    { std::lock_guard<std::mutex> lock(device->mutex); device->received.push_back(r); }
                    ++count;
                    if (mode == Mode::HangUp) break;
                    if (mode == Mode::Silent) continue;
                    if (mode == Mode::SilentAfterFirst && count > 1) continue;
                    if (mode == Mode::ShortEcho) {
                        if (::write(deviceFd, r.data(), 10) < 0) break;
                        continue;
                    }
                    if (mode == Mode::EndlessNoise) {
                        const unsigned char noise[] = {0x03, 0xde, 0xad, 0xbe, 0xef};
                        for (int i = 0; i < 400; ++i) {
                            if (::send(deviceFd, noise, sizeof(noise), MSG_DONTWAIT | MSG_NOSIGNAL) < 0 &&
                                errno != EAGAIN)
                                break;
                            std::this_thread::sleep_for(std::chrono::milliseconds(2));
                        }
                        continue;
                    }
                    if (mode == Mode::KeyTableDevice || mode == Mode::KeyTableNoisy || mode == Mode::KeyTableBadChecksum ||
                        mode == Mode::KeyTableWrongCommand || mode == Mode::KeyTableDiesHalfway) {
                        if (mode == Mode::KeyTableDiesHalfway && count > 5) continue;
                        const std::uint8_t cmd = r[3];
                        if (cmd != 0x03 && cmd != 0x07 && cmd != 0x1B) { // start / end: plain echo
                            if (::write(deviceFd, r.data(), r.size()) < 0) break;
                            continue;
                        }
                        proto::Report reply = r; // same header, data from byte 8
                        const std::size_t len = r[4], off = r[5] | (r[6] << 8);
                        const std::vector<std::uint8_t> &src =
                            cmd == 0x03 ? testdata::kInfo00c4 : cmd == 0x07 ? testdata::kKeymap00c4 : testdata::kIndexes00c4;
                        for (std::size_t i = 0; i < len; ++i) reply[8 + i] = src[off + i];
                        if (mode == Mode::KeyTableBadChecksum && cmd == 0x07) reply[1] ^= 0x55;
                        if (mode == Mode::KeyTableWrongCommand && cmd == 0x07) reply[3] = 0x1B;
                        if (mode == Mode::KeyTableNoisy) {
                            const unsigned char media[] = {0x03, 0xde, 0xad};
                            if (::write(deviceFd, media, sizeof(media)) < 0) break;
                        }
                        if (::write(deviceFd, reply.data(), reply.size()) < 0) break;
                        continue;
                    }
                    if (mode == Mode::NoiseAfterEcho) {
                        if (::write(deviceFd, r.data(), r.size()) < 0) break;
                        const unsigned char media[] = {0x03, 0x01, 0x04};
                        if (::write(deviceFd, media, sizeof(media)) < 0) break;
                        continue;
                    }
                    if (mode == Mode::NoiseThenWrongEcho) {
                        const unsigned char media[] = {0x03, 0xde, 0xad, 0xbe, 0xef};
                        const unsigned char status[] = {0x05, 0xca, 0xfe, 0xba, 0xbe, 0, 0, 0, 0};
                        if (::write(deviceFd, media, sizeof(media)) < 0) break;
                        if (::write(deviceFd, status, sizeof(status)) < 0) break;
                        const proto::Report wrong = proto::setTrailer();
                        if (::write(deviceFd, wrong.data(), wrong.size()) < 0) break;
                        continue;
                    }
                    if (mode == Mode::EchoWithAChangedByte || mode == Mode::EchoWithAChangedCommand) {
                        proto::Report changed = r;
                        if (mode == Mode::EchoWithAChangedByte) changed[20] ^= 0x5a; else changed[3] ^= 0x40;
                        const std::uint16_t sum = proto::computeChecksum(changed);
                        changed[1] = static_cast<std::uint8_t>(sum & 0xff);
                        changed[2] = static_cast<std::uint8_t>(sum >> 8);
                        if (::write(deviceFd, changed.data(), changed.size()) < 0) break;
                        continue;
                    }
                    if (mode == Mode::SilentFromChunk && count > 6) continue;
                    if (mode == Mode::WrongEchoAtChunk && count == 6) {
                        const proto::Report wrong = proto::setTrailer();
                        if (::write(deviceFd, wrong.data(), wrong.size()) < 0) break;
                        continue;
                    }
                    if (mode == Mode::LateWrongEchoThenEnd) {
                        if (count == 1) { // answers the first packet wrongly...
                            const proto::Report wrong = proto::setTrailer();
                            if (::write(deviceFd, wrong.data(), wrong.size()) < 0) break;
                            // ...and then, late, also sends the real echo of that packet
                            std::this_thread::sleep_for(std::chrono::milliseconds(30));
                            if (::write(deviceFd, r.data(), r.size()) < 0) break;
                            continue;
                        }
                        // the end echo is slower than the late echo, so an abort that accepts "any report" gets it wrong
                        if (r == proto::transactionEnd()) std::this_thread::sleep_for(std::chrono::milliseconds(40));
                    }
                    if (mode == Mode::WrongOnceThenSlowEnd) {
                        if (count == 1) {
                            const proto::Report wrong = proto::setTrailer();
                            if (::write(deviceFd, wrong.data(), wrong.size()) < 0) break;
                            continue;
                        }
                        if (r == proto::transactionEnd())
                            std::this_thread::sleep_for(std::chrono::milliseconds(60));
                    }
                    if (mode == Mode::NoiseBeforeEcho) {
                        // Other report ids seen on the real node (3 and 9 bytes long).
                        const unsigned char media[] = {0x03, 0x01, 0x04};
                        const unsigned char status[] = {0x05, 0x00, 0x00, 0x27, 0x01, 0, 0, 0, 0};
                        if (::write(deviceFd, media, sizeof(media)) < 0) break;
                        if (::write(deviceFd, status, sizeof(status)) < 0) break;
                    }
                    const proto::Report reply = mode == Mode::WrongEcho ? proto::setTrailer() : r;
                    if (::write(deviceFd, reply.data(), reply.size()) < 0) break;
                }
                ::close(deviceFd);
            });
            fd = pair[0];
            return Status::success();
        };
        return o;
    }

    contract::Factory factory() {
        return [this] { return std::make_unique<HidrawBackend>(options()); };
    }

private slots:
    void initTestCase() { std::signal(SIGPIPE, SIG_IGN); }
    void init() { m_mode = Mode::Echo; m_device = std::make_shared<Device>(); }
    void cleanup() {
        for (auto &t : m_threads) t.join(); // backends are gone, so fds are closed
        m_threads.clear();
    }

    // Shared contract.
    void contract_startsClosed() { contract::startsClosed(factory()); }
    void contract_applyBeforeOpen() { contract::applyBeforeOpenIsNotConnected(factory()); }
    void contract_openThenApply() { contract::openThenApplySucceeds(factory()); }
    void contract_openIdempotent() { contract::openIsIdempotent(factory()); }
    void contract_closeIdempotent() { contract::closeIsIdempotentAndBlocksApply(factory()); }
    void contract_reopen() { contract::canReopenAfterClose(factory()); }
    void contract_writesBeforeOpen() { contract::writesBeforeOpenAreNotConnected(factory()); }
    void contract_customRejected() { contract::customModeIsRejectedByApplyEffect(factory()); }
    void contract_readKeyTableBeforeOpen() { contract::readKeyTableBeforeOpenIsNotConnected(factory()); }

    // Wire behaviour.
    void sendsExactlyTheVerifiedTransaction() {
        {
            HidrawBackend b(options());
            QVERIFY(b.open().ok());
            QVERIFY(applyStatic(b, {0, 255, 0}, proto::Brightness::Medium).ok());
        }
        cleanup();
        const auto expected = proto::staticColorTransaction({0, 255, 0}, proto::Brightness::Medium);
        std::lock_guard<std::mutex> lock(m_device->mutex);
        QCOMPARE(m_device->received.size(), expected.size());
        for (std::size_t i = 0; i < expected.size(); ++i)
            QVERIFY(m_device->received[i] == expected[i]);
    }
    void sendsExactlyTheEffectTransaction() {
        proto::Effect e;
        e.mode = proto::Mode::Ripples;
        e.color = {126, 0, 244};
        e.speed = proto::Speed::Fast;
        {
            HidrawBackend b(options());
            QVERIFY(b.open().ok());
            QVERIFY(b.applyEffect(e).ok());
        }
        cleanup();
        const auto expected = proto::effectTransaction(e);
        std::lock_guard<std::mutex> lock(m_device->mutex);
        QCOMPARE(m_device->received.size(), expected.size());
        for (std::size_t i = 0; i < expected.size(); ++i)
            QVERIFY(m_device->received[i] == expected[i]);
    }
    void sendsExactlyTheFrameTransaction() {
        proto::Frame f{};
        f[0] = {255, 0, 0};
        f[125] = {0, 0, 255};
        {
            HidrawBackend b(options());
            QVERIFY(b.open().ok());
            const Status s = b.applyFrame(f, proto::Brightness::Full);
            QVERIFY2(s.ok(), s.message().c_str());
        }
        cleanup();
        const auto expected = proto::customFrameTransaction(f, proto::Brightness::Full);
        std::lock_guard<std::mutex> lock(m_device->mutex);
        QCOMPARE(m_device->received.size(), expected.size());
        for (std::size_t i = 0; i < expected.size(); ++i)
            QVERIFY(m_device->received[i] == expected[i]);
    }
    void customEffectSendsNothing() {
        {
            HidrawBackend b(options());
            QVERIFY(b.open().ok());
            proto::Effect e;
            e.mode = proto::Mode::Custom;
            QCOMPARE(b.applyEffect(e).code(), ErrorCode::InvalidArgument);
        }
        cleanup();
        std::lock_guard<std::mutex> lock(m_device->mutex);
        QVERIFY(m_device->received.empty());
    }
    void silentDeviceTimesOutAndStaysOpenForTheCallerToClose() {
        m_mode = Mode::Silent;
        HidrawBackend b(options(50));
        QVERIFY(b.open().ok());
        const Status s = applyStatic(b, {1, 1, 1}, proto::Brightness::Low);
        QCOMPARE(s.code(), ErrorCode::Timeout);
        QVERIFY(b.isOpen()); // a backend never closes itself: the caller does
        b.close();
        QVERIFY(!b.isOpen());
    }
    void wrongEchoIsProtocolError() {
        m_mode = Mode::WrongEcho;
        HidrawBackend b(options());
        QVERIFY(b.open().ok());
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::ProtocolError);
        // This device answers EVERY packet wrongly, the end packet too, so the transaction could not be confirmed as
        // closed. The backend stays open: the caller closes it and starts the next Apply from a fresh open.
        QVERIFY(b.isOpen());
        b.close();
        QVERIFY(!b.isOpen());
    }
    void hangUpIsIoErrorAndStaysOpenForTheCallerToClose() {
        m_mode = Mode::HangUp;
        HidrawBackend b(options());
        QVERIFY(b.open().ok());
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::IoError);
        QVERIFY(b.isOpen());
        b.close();
        QVERIFY(!b.isOpen());
    }
    void staleInputIsDrainedBeforeSending() {
        m_mode = Mode::StaleThenEcho;
        HidrawBackend b(options());
        QVERIFY(b.open().ok());
        const Status s = applyStatic(b, {0, 0, 255}, proto::Brightness::Full);
        QVERIFY2(s.ok(), s.message().c_str());
    }
    void foreignReportsBetweenPacketAndEchoAreIgnored() {
        m_mode = Mode::NoiseBeforeEcho;
        {
            HidrawBackend b(options());
            QVERIFY(b.open().ok());
            const Status s = applyStatic(b, {0, 255, 0}, proto::Brightness::Medium);
            QVERIFY2(s.ok(), s.message().c_str());
            QVERIFY(b.isOpen());
        }
        cleanup();
        std::lock_guard<std::mutex> lock(m_device->mutex);
        QCOMPARE(m_device->received.size(), std::size_t(4)); // full transaction, nothing resent
    }
    void errorMessagesNeverContainForeignReportBytes() {
        // A mismatching report on our own channel may be shown; foreign ones are skipped.
        m_mode = Mode::WrongEcho;
        HidrawBackend b(options());
        QVERIFY(b.open().ok());
        const Status s = applyStatic(b, {1, 1, 1}, proto::Brightness::Low);
        QCOMPARE(s.code(), ErrorCode::ProtocolError);
        QVERIFY(s.message().find("sent") != std::string::npos);
    }
    void protocolErrorStillClosesTheTransaction() {
        m_mode = Mode::WrongEcho;
        {
            HidrawBackend b(options());
            QVERIFY(b.open().ok());
            QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::ProtocolError);
        }
        cleanup();
        std::lock_guard<std::mutex> lock(m_device->mutex);
        QVERIFY(!m_device->received.empty());
        QVERIFY(m_device->received.back() == proto::transactionEnd()); // not left half-open
    }
    // --- robustness found by the code reviews ---------------------------------------
    void timeoutMidTransactionStillSendsEnd() {
        m_mode = Mode::SilentAfterFirst;
        {
            HidrawBackend b(options(60));
            QVERIFY(b.open().ok());
            QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::Timeout);
            QVERIFY(b.isOpen());
        }
        cleanup();
        std::lock_guard<std::mutex> lock(m_device->mutex);
        QCOMPARE(m_device->received.size(), std::size_t(3)); // start, set, then the abort
        QVERIFY(m_device->received.back() == proto::transactionEnd());
    }
    void lateEchoOfTheAbortPacketDoesNotPoisonTheNextApply() {
        m_mode = Mode::WrongOnceThenSlowEnd;
        HidrawBackend b(options(400));
        QVERIFY(b.open().ok());
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::ProtocolError);
        const Status again = applyStatic(b, {2, 2, 2}, proto::Brightness::Low); // right away
        QVERIFY2(again.ok(), again.message().c_str());
    }
    void theAbortWaitsForTheEndEchoNotForTheLateEchoOfTheFailedPacket() {
        m_mode = Mode::LateWrongEchoThenEnd;
        HidrawBackend b(options(400));
        QVERIFY(b.open().ok());
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::ProtocolError);
        QVERIFY(b.isOpen());
        // The late echo of the first packet was swallowed by the abort, not left behind for the next Apply.
        const Status again = applyStatic(b, {2, 2, 2}, proto::Brightness::Low);
        QVERIFY2(again.ok(), again.message().c_str());
    }
    void aFailureInTheDataChunksIsAPartialFrameAndTheCallerDecides() {
        m_mode = Mode::WrongEchoAtChunk;
        HidrawBackend b(options());
        QVERIFY(b.open().ok());
        proto::Frame frame{};
        frame[0] = {1, 2, 3};
        const Status s = b.applyFrame(frame, proto::Brightness::High);
        QCOMPARE(s.code(), ErrorCode::PartialFrame); // the data had started: the keyboard may show a mix
        QVERIFY(b.isOpen()); // the caller decides: it closes and, if it wants, writes the picture again
    }
    void aKeyboardThatGoesQuietInTheDataChunksIsAPartialFrameToo() {
        m_mode = Mode::SilentFromChunk;
        HidrawBackend b(options(60));
        QVERIFY(b.open().ok());
        proto::Frame frame{};
        frame[0] = {1, 2, 3};
        QCOMPARE(b.applyFrame(frame, proto::Brightness::High).code(), ErrorCode::PartialFrame);
        QVERIFY(b.isOpen());
    }
    void aFailureBeforeTheDataIsNotAPartialFrame() {
        m_mode = Mode::SilentAfterFirst; // goes quiet at the second packet: the transaction, not the data
        HidrawBackend b(options(60));
        QVERIFY(b.open().ok());
        const Status s = b.applyFrame(proto::Frame{}, proto::Brightness::High);
        QVERIFY(!s.ok());
        QVERIFY(s.code() != ErrorCode::PartialFrame);
    }
    void aTimeoutOfZeroMeansTheDefaultNotInstantFailure() {
        HidrawBackend b(options(0));
        QVERIFY(b.open().ok());
        const Status s = applyStatic(b, {1, 1, 1}, proto::Brightness::Low);
        QVERIFY2(s.ok(), s.message().c_str());
    }
    // ---- strict by default, loose on request (the user's explicit, risky choice) ----------------------
    void anEchoThatDiffersInOneByteIsRefusedByDefault() {
        m_mode = Mode::EchoWithAChangedByte;
        HidrawBackend b(options());
        QVERIFY(b.open().ok());
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::ProtocolError);
    }
    void looseEchoAcceptsAnAnswerThatDiffersInAPayloadByte() {
        m_mode = Mode::EchoWithAChangedByte;
        HidrawBackend b(options());
        b.setLooseEcho(true);
        QVERIFY(b.open().ok());
        const Status s = applyStatic(b, {1, 1, 1}, proto::Brightness::Low);
        QVERIFY2(s.ok(), s.message().c_str());
        std::lock_guard<std::mutex> lock(m_device->mutex);
        QCOMPARE(m_device->received.size(), std::size_t(4)); // the same four packets as ever: loose changes only what is accepted
    }
    void looseEchoStillRequiresTheSameCommand() {
        m_mode = Mode::EchoWithAChangedCommand;
        HidrawBackend b(options());
        b.setLooseEcho(true);
        QVERIFY(b.open().ok());
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::ProtocolError);
    }
    void looseEchoStillRequiresAFullReportOnOurChannel() {
        m_mode = Mode::ShortEcho;
        HidrawBackend b(options());
        b.setLooseEcho(true);
        QVERIFY(b.open().ok());
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::ProtocolError);
    }
    void looseEchoIsAboutWritesNotAboutTheKeyTable() {
        m_mode = Mode::KeyTableBadChecksum; // a reply the app must not believe, however the user set the echo check
        HidrawBackend b(options());
        b.setLooseEcho(true);
        QVERIFY(b.open().ok());
        KeyTable table;
        QCOMPARE(b.readKeyTable(table).code(), ErrorCode::ProtocolError);
    }
    void aStreamOfUnsolicitedReportsBeforeTheFirstPacketDoesNotStallTheStart() {
        m_mode = Mode::FloodThenEcho;
        HidrawBackend b(options(2000));
        QVERIFY(b.open().ok());
        QElapsedTimer t;
        t.start();
        const Status s = applyStatic(b, {1, 1, 1}, proto::Brightness::Low);
        QVERIFY2(s.ok(), s.message().c_str());
        QVERIFY2(t.elapsed() < 1500, "the start took far too long");
    }
    void foreignReportBytesNeverAppearInErrorMessages() {
        const char *secrets[] = {"dead", "beef", "cafe", "babe"};
        for (Mode mode : {Mode::NoiseThenWrongEcho, Mode::EndlessNoise}) {
            m_mode = mode;
            HidrawBackend b(options(80));
            QVERIFY(b.open().ok());
            const Status s = applyStatic(b, {1, 1, 1}, proto::Brightness::Low);
            QVERIFY(!s.ok());
            for (const char *secret : secrets)
                QVERIFY2(s.message().find(secret) == std::string::npos, s.message().c_str());
            b.close();
            cleanup();
        }
    }
    void endlessForeignNoiseStillTimesOutOnTime() {
        m_mode = Mode::EndlessNoise;
        HidrawBackend b(options(100));
        QVERIFY(b.open().ok());
        QElapsedTimer timer;
        timer.start();
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::Timeout);
        QVERIFY2(timer.elapsed() >= 90 && timer.elapsed() < 450, qPrintable(QString::number(timer.elapsed())));
    }
    void foreignReportArrivingAfterTheEchoDoesNotBreakTheTransaction() {
        m_mode = Mode::NoiseAfterEcho;
        HidrawBackend b(options());
        QVERIFY(b.open().ok());
        const Status s = applyStatic(b, {0, 255, 0}, proto::Brightness::Medium);
        QVERIFY2(s.ok(), s.message().c_str());
        QVERIFY(applyStatic(b, {255, 0, 0}, proto::Brightness::Low).ok()); // and the next one
    }
    void reopeningTheNodeSendsNothing() {
        // This is what the 30 s reconnect poll does: close, open. It must never write.
        {
            HidrawBackend b(options());
            for (int i = 0; i < 3; ++i) {
                QVERIFY(b.open().ok());
                b.close();
            }
        }
        cleanup();
        std::lock_guard<std::mutex> lock(m_device->mutex);
        QVERIFY(m_device->received.empty());
    }
    void anOpenerThatFailsAfterOpeningSomethingDoesNotLeakIt() {
        int leakedFd = -1;
        HidrawBackend::Options o;
        o.opener = [&leakedFd](int &fd) {
            int pair[2];
            if (::socketpair(AF_UNIX, SOCK_SEQPACKET, 0, pair) != 0) return Status::failure(ErrorCode::IoError, "x");
            ::close(pair[1]);
            fd = leakedFd = pair[0];
            return Status::failure(ErrorCode::IoError, "failed after opening");
        };
        HidrawBackend b(o);
        QVERIFY(!b.open().ok());
        QVERIFY(leakedFd >= 0);
        QCOMPARE(::fcntl(leakedFd, F_GETFD), -1); // closed by the backend
    }
    // ---- reading the key table ------------------------------------------------------------------
    void readsTheRealKeyTableFromASimulatedKeyboard() {
        m_mode = Mode::KeyTableDevice;
        HidrawBackend b(options());
        QVERIFY(b.open().ok());
        KeyTable table;
        const Status s = b.readKeyTable(table);
        QVERIFY2(s.ok(), s.message().c_str());
        const KeyTable expected = *parseKeyTable(testdata::kInfo00c4, testdata::kKeymap00c4, testdata::kIndexes00c4);
        QVERIFY(table.info == expected.info);
        for (std::size_t i = 0; i < proto::kKeySlots; ++i) {
            QCOMPARE(table.entries[i].flags, expected.entries[i].flags);
            QCOMPARE(table.entries[i].code, expected.entries[i].code);
            QCOMPARE(table.entries[i].index, expected.entries[i].index);
        }
        QVERIFY(b.isOpen());
    }
    void sendsExactlyTheKnownReadPacketsAndNothingElse() {
        m_mode = Mode::KeyTableDevice;
        {
            HidrawBackend b(options());
            QVERIFY(b.open().ok());
            KeyTable table;
            QVERIFY(b.readKeyTable(table).ok());
        }
        cleanup();
        std::lock_guard<std::mutex> lock(m_device->mutex);
        const auto &queries = proto::keyTableQueries();
        QCOMPARE(m_device->received.size(), queries.size() + 2); // start, 11 queries, end
        QVERIFY(m_device->received.front() == proto::transactionStart());
        for (std::size_t i = 0; i < queries.size(); ++i)
            QVERIFY(m_device->received[i + 1] == proto::readQuery(queries[i]));
        QVERIFY(m_device->received.back() == proto::transactionEnd());
    }
    void foreignReportsBeforeRepliesAreSkipped() {
        m_mode = Mode::KeyTableNoisy;
        HidrawBackend b(options());
        QVERIFY(b.open().ok());
        KeyTable table;
        const Status s = b.readKeyTable(table);
        QVERIFY2(s.ok(), s.message().c_str());
    }
    void aReplyWithABadHeaderChecksumIsRefusedAndTheTransactionClosed() {
        m_mode = Mode::KeyTableBadChecksum;
        {
            HidrawBackend b(options());
            QVERIFY(b.open().ok());
            KeyTable table;
            QCOMPARE(b.readKeyTable(table).code(), ErrorCode::ProtocolError);
        }
        cleanup();
        std::lock_guard<std::mutex> lock(m_device->mutex);
        QVERIFY(m_device->received.back() == proto::transactionEnd()); // not left half-open
    }
    void aReplyToTheWrongCommandIsRefused() {
        m_mode = Mode::KeyTableWrongCommand;
        HidrawBackend b(options());
        QVERIFY(b.open().ok());
        KeyTable table;
        QCOMPARE(b.readKeyTable(table).code(), ErrorCode::ProtocolError);
    }
    void aKeyboardThatStopsAnsweringTimesOut() {
        m_mode = Mode::KeyTableDiesHalfway;
        HidrawBackend b(options(60));
        QVERIFY(b.open().ok());
        KeyTable table;
        QCOMPARE(b.readKeyTable(table).code(), ErrorCode::Timeout);
        QVERIFY(b.isOpen());
        b.close();
        QVERIFY(!b.isOpen());
    }
    void readingNeverSendsColourDataOrWrites() {
        m_mode = Mode::KeyTableDevice;
        {
            HidrawBackend b(options());
            QVERIFY(b.open().ok());
            KeyTable table;
            QVERIFY(b.readKeyTable(table).ok());
        }
        cleanup();
        std::lock_guard<std::mutex> lock(m_device->mutex);
        for (const auto &packet : m_device->received) {
            const std::uint8_t cmd = packet[3];
            QVERIFY2(cmd == 0x01 || cmd == 0x02 || cmd == 0x03 || cmd == 0x07 || cmd == 0x1B,
                     "an unexpected command was sent while only reading");
        }
    }
    void shortReportOnOurChannelIsProtocolError() {
        m_mode = Mode::ShortEcho;
        HidrawBackend b(options());
        QVERIFY(b.open().ok());
        QCOMPARE(applyStatic(b, {1, 1, 1}, proto::Brightness::Low).code(), ErrorCode::ProtocolError);
    }
    void openerReportingSuccessWithoutADeviceIsAnError() {
        HidrawBackend::Options o;
        o.opener = [](int &fd) { fd = -1; return Status::success(); };
        HidrawBackend b(o);
        QVERIFY(!b.open().ok());
        QVERIFY(!b.isOpen());
    }
    void permissionDeniedPassesThrough() {
        HidrawBackend::Options o;
        o.opener = [](int &) {
            return Status::failure(ErrorCode::PermissionDenied, "udev");
        };
        HidrawBackend b(o);
        QCOMPARE(b.open().code(), ErrorCode::PermissionDenied);
        QVERIFY(!b.isOpen());
    }
    void noKeyboardUnderTheDiscoveryRootIsDeviceNotFound() {
        // Never touches the real /sys or /dev: discovery is pointed at an empty directory.
        QTemporaryDir empty;
        QVERIFY(empty.isValid());
        HidrawBackend::Options o;
        o.discovery.sysClassHidraw = empty.path().toStdString();
        o.discovery.devRoot = empty.path().toStdString();
        HidrawBackend b(o);
        QCOMPARE(b.open().code(), ErrorCode::DeviceNotFound);
        QVERIFY(!b.isOpen());
    }
};

QTEST_APPLESS_MAIN(TstHidrawBackend)
#include "tst_hidraw_backend.moc"
