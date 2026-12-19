#include "backend/HidrawBackend.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <string>

#include <fcntl.h>
#include <linux/hidraw.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "backend/HidrawDiscovery.h"
#include "backend/HidrawInternal.h"

namespace ccp {

using hidraw_detail::errnoText;
using hidraw_detail::headHex;

// Throws away unsolicited reports so a stale one is not mistaken for an echo. This runs ONCE, before the first packet of a
// request. Reports that arrive later (between a packet and its echo, or after an echo) are not drained: readOwnReport skips
// the foreign ones while it waits for the echo, and a stale report on OUR channel cannot be there, because every exchange reads
// its own echo before the next packet is sent.
// Bounded: a device that never stops sending would otherwise keep us here forever. Whatever is left over is
// foreign traffic that readOwnReport skips anyway.
void HidrawBackend::drainInput() {
    constexpr int kMaxDrained = 256;
    proto::Report scratch;
    for (int drained = 0; drained < kMaxDrained; ++drained) {
        pollfd p{m_fd, POLLIN, 0};
        int rc;
        do {
            rc = ::poll(&p, 1, 0);
        } while (rc < 0 && errno == EINTR);
        if (rc <= 0 || !(p.revents & POLLIN)) return;
        ssize_t n;
        do {
            n = ::read(m_fd, scratch.data(), scratch.size());
        } while (n < 0 && errno == EINTR);
        if (n <= 0) return;
    }
}

bool HidrawBackend::writeReport(const proto::Report &packet) {
    ssize_t n;
    errno = 0; // a short write leaves errno untouched, so do not report a stale one
    do {
        n = ::write(m_fd, packet.data(), packet.size());
    } while (n < 0 && errno == EINTR);
    return n == static_cast<ssize_t>(packet.size());
}

Status HidrawBackend::readOwnReport(proto::Report &out, ssize_t &got) {
    // The node also carries other report ids (media keys, status, key events). They can
    // arrive between our packet and its echo; skip them without looking at the contents
    // and keep waiting, against one fixed deadline, for a report on our own channel.
    //
    // Reading these reports away takes nothing from any other program: every open file descriptor of a hidraw node has its OWN
    // kernel buffer, so what this process reads or discards is only this process's copy. (That is also why they can be
    // thrown away unread: nobody else is waiting on our copy.)
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::milliseconds(m_options.timeoutMs);
    for (;;) {
        const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
        pollfd p{m_fd, POLLIN, 0};
        int rc;
        do {
            rc = ::poll(&p, 1, static_cast<int>(std::max<long long>(0, left.count())));
        } while (rc < 0 && errno == EINTR);
        if (rc == 0) return Status::failure(ErrorCode::Timeout, "Keyboard did not answer in time");
        if (rc < 0 || (p.revents & (POLLERR | POLLHUP | POLLNVAL))) {
            return Status::failure(ErrorCode::IoError, "Device lost while waiting for answer");
        }

        out = {};
        do {
            got = ::read(m_fd, out.data(), out.size());
        } while (got < 0 && errno == EINTR);
        if (got < 0 && errno == EAGAIN) continue;
        if (got <= 0) {
            const std::string why = got < 0 ? errnoText(errno) : "device closed";
            return Status::failure(ErrorCode::IoError, "Read failed: " + why);
        }
        if (out[0] != proto::kReportId) continue; // not our channel
        return Status::success();
    }
}

bool HidrawBackend::echoMatches(const proto::Report &echo, ssize_t got, const proto::Report &sent) const {
    if (got != static_cast<ssize_t>(echo.size())) return false; // a full report in both modes
    if (m_looseEcho) return echo[0] == proto::kReportId && echo[3] == sent[3];
    return proto::isValid(echo) && echo == sent;
}

Status HidrawBackend::exchange(const proto::Report &packet) {
    if (!writeReport(packet)) {
        const std::string why = errno != 0 ? errnoText(errno) : "short write";
        return Status::failure(ErrorCode::IoError, "Write failed: " + why);
    }

    proto::Report echo{};
    ssize_t got = 0;
    Status s = readOwnReport(echo, got);
    if (!s.ok()) return s; // like every failure: the fd stays open and the caller closes it

    if (!echoMatches(echo, got, packet))
        return Status::failure(ErrorCode::ProtocolError,
                               "Keyboard answered with an unexpected report (sent " +
                                   headHex(packet) + ", got " + headHex(echo) + ", " +
                                   std::to_string(got) + " bytes)");
    return Status::success();
}

void HidrawBackend::abortTransaction() {
    const proto::Report end = proto::transactionEnd();
    if (!writeReport(end)) {
        return;
    }
    // The caller closes the connection after any failure (see KeyboardBackend.h), so this is not about reusing it. It is about
    // leaving the keyboard properly: the End packet ends the transaction we started, and its echo says the keyboard has
    // processed it before the connection goes away.
    // Wait for the echo of THIS packet. A late echo of the packet that failed may arrive first; accepting it would take it
    // for the End echo. Bounded: at most 8 reports, each within the normal timeout (about 4 s in the worst case: kept on
    // purpose). If the End echo never comes, the keyboard's state is unknown; the caller closes anyway.
    for (int i = 0; i < 8; ++i) {
        proto::Report echo{};
        ssize_t got = 0;
        if (!readOwnReport(echo, got).ok()) {
            return;
        }
        if (echoMatches(echo, got, end)) return;
    }
}

void HidrawBackend::windDown(const Status &failure, bool inTransaction) {
    // Inside a transaction the keyboard would otherwise stay half-open, so end it, whether the answer was wrong or
    // did not come at all.
    if ((failure.code() == ErrorCode::ProtocolError || failure.code() == ErrorCode::Timeout) && inTransaction && isOpen())
        abortTransaction();
}

} // namespace ccp
