#include "backend/HidrawBackend.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <string>

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include "backend/HidrawDiscovery.h"

namespace ccp {

namespace {

std::string errnoText(int err) { return std::strerror(err); }

// First bytes as hex, for error messages (report ids, command and checksum only).
std::string headHex(const proto::Report &r, std::size_t count = 12) {
    static const char digits[] = "0123456789abcdef";
    std::string out;
    for (std::size_t i = 0; i < count && i < r.size(); ++i) {
        out += digits[r[i] >> 4];
        out += digits[r[i] & 0xf];
    }
    return out;
}

Status openKeyboard(const DiscoveryPaths &paths, int &fd, std::optional<DeviceInfo> *info) {
    const auto nodes = findCherryControlNodes(paths);
    if (nodes.empty())
        return Status::failure(ErrorCode::DeviceNotFound,
                               "No Cherry keyboard with RGB control found");

    int lastErrno = 0;
    const HidrawNode *lastTried = nullptr;
    for (const auto &node : nodes) {
        fd = ::open(node.devPath.c_str(), O_RDWR | O_CLOEXEC);
        if (fd >= 0) {
            if (info) *info = DeviceInfo{node.vendorId, node.productId};
            return Status::success();
        }
        lastErrno = errno;
        lastTried = &node;
    }
    // The message names the node whose error we report.
    if (lastErrno == EACCES || lastErrno == EPERM)
        return Status::failure(ErrorCode::PermissionDenied,
                               "Permission denied opening " + lastTried->devPath +
                                   ". Install the udev rule (packaging/udev) and replug the keyboard.");
    return Status::failure(ErrorCode::IoError,
                           "Cannot open " + lastTried->devPath + ": " + errnoText(lastErrno));
}

} // namespace

HidrawBackend::HidrawBackend(Options options) : m_options(std::move(options)) {
    m_options.timeoutMs = std::clamp(m_options.timeoutMs, 0, 60000);
    if (!m_options.opener) {
        m_options.opener = [paths = m_options.discovery, info = &m_device](int &fd) {
            return openKeyboard(paths, fd, info);
        };
    }
}

HidrawBackend::~HidrawBackend() { close(); }

Status HidrawBackend::open() {
    if (isOpen()) return Status::success();
    int fd = -1;
    Status s = m_options.opener(fd);
    if (!s.ok()) {
        if (fd >= 0) ::close(fd); // an opener that fails after opening must not leak
        return s;
    }
    if (fd < 0)
        return Status::failure(ErrorCode::IoError, "Opener reported success without a device");
    m_fd = fd;
    return Status::success();
}

void HidrawBackend::close() {
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
}

// Throws away unsolicited reports so a stale one is not mistaken for an echo.
void HidrawBackend::drainInput() {
    proto::Report scratch;
    for (;;) {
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
            close();
            return Status::failure(ErrorCode::IoError, "Device lost while waiting for answer");
        }

        out = {};
        do {
            got = ::read(m_fd, out.data(), out.size());
        } while (got < 0 && errno == EINTR);
        if (got < 0 && errno == EAGAIN) continue;
        if (got <= 0) {
            const std::string why = got < 0 ? errnoText(errno) : "device closed";
            close();
            return Status::failure(ErrorCode::IoError, "Read failed: " + why);
        }
        if (out[0] != proto::kReportId) continue; // not our channel
        return Status::success();
    }
}

Status HidrawBackend::exchange(const proto::Report &packet) {
    if (!writeReport(packet)) {
        const std::string why = errno != 0 ? errnoText(errno) : "short write";
        close();
        return Status::failure(ErrorCode::IoError, "Write failed: " + why);
    }

    proto::Report echo{};
    ssize_t got = 0;
    Status s = readOwnReport(echo, got);
    if (!s.ok()) return s; // Timeout keeps the fd open: the caller decides how to wind down

    if (got != static_cast<ssize_t>(echo.size()) || !proto::isValid(echo) || echo != packet)
        return Status::failure(ErrorCode::ProtocolError,
                               "Keyboard answered with an unexpected report (sent " +
                                   headHex(packet) + ", got " + headHex(echo) + ", " +
                                   std::to_string(got) + " bytes)");
    return Status::success();
}

void HidrawBackend::abortTransaction() {
    if (!writeReport(proto::transactionEnd())) {
        close();
        return;
    }
    proto::Report echo{};
    ssize_t got = 0;
    // Any report on our channel counts as the answer. If none comes, the device state is
    // unknown and the next operation should start from a fresh open.
    if (!readOwnReport(echo, got).ok()) close();
}

Status HidrawBackend::sendAll(const proto::Report *first, std::size_t count) {
    if (!isOpen()) return Status::failure(ErrorCode::NotConnected, "Keyboard is not open");

    drainInput();
    for (std::size_t i = 0; i < count; ++i) {
        Status s = exchange(first[i]);
        if (!s.ok()) {
            // Inside a transaction (start, set, trailer) the keyboard would otherwise stay
            // half-open, so close it, whether the answer was wrong or did not come at all.
            const bool inTransaction = i <= 2;
            if ((s.code() == ErrorCode::ProtocolError || s.code() == ErrorCode::Timeout) &&
                inTransaction && isOpen())
                abortTransaction();
            if (s.code() == ErrorCode::Timeout) close(); // it stopped answering: start fresh
            return s;
        }
    }
    return Status::success();
}

Status HidrawBackend::query(const proto::ReadQuery &q, std::vector<std::uint8_t> &data) {
    if (!writeReport(proto::readQuery(q))) {
        const std::string why = errno != 0 ? errnoText(errno) : "short write";
        close();
        return Status::failure(ErrorCode::IoError, "Write failed: " + why);
    }
    proto::Report reply{};
    ssize_t got = 0;
    if (Status s = readOwnReport(reply, got); !s.ok()) return s;

    const std::uint16_t offset = static_cast<std::uint16_t>(reply[5] | (reply[6] << 8));
    if (got != static_cast<ssize_t>(reply.size()) || !proto::isValidReadReply(reply) || reply[3] != q.command ||
        reply[4] != q.length || offset != q.offset)
        return Status::failure(ErrorCode::ProtocolError,
                               "Keyboard answered a read query with an unexpected report (asked " +
                                   headHex(proto::readQuery(q), 8) + ", got " + headHex(reply, 8) + ")");
    data.insert(data.end(), reply.begin() + 8, reply.begin() + 8 + q.length);
    return Status::success();
}

Status HidrawBackend::readKeyTable(KeyTable &out) {
    if (!isOpen()) return Status::failure(ErrorCode::NotConnected, "Keyboard is not open");
    drainInput();

    if (Status s = exchange(proto::transactionStart()); !s.ok()) {
        if (s.code() == ErrorCode::Timeout) close();
        return s;
    }
    std::vector<std::uint8_t> info, keymap, indexes;
    Status failure = Status::success();
    for (const proto::ReadQuery &q : proto::keyTableQueries()) {
        std::vector<std::uint8_t> &target = q.command == proto::kCmdInfo ? info : q.command == proto::kCmdGetKeymap ? keymap : indexes;
        failure = query(q, target);
        if (!failure.ok()) break;
    }
    if (!failure.ok()) {
        // Inside the transaction: close it (best effort), then drop the connection if it stopped answering.
        if ((failure.code() == ErrorCode::ProtocolError || failure.code() == ErrorCode::Timeout) && isOpen())
            abortTransaction();
        if (failure.code() == ErrorCode::Timeout) close();
        return failure;
    }
    if (Status s = exchange(proto::transactionEnd()); !s.ok()) {
        if (s.code() == ErrorCode::Timeout) close();
        return s;
    }
    const auto table = parseKeyTable(info, keymap, indexes);
    if (!table) return Status::failure(ErrorCode::ProtocolError, "Key table has an unexpected size");
    out = *table;
    return Status::success();
}

Status HidrawBackend::applyEffect(const proto::Effect &effect) {
    if (effect.mode == proto::Mode::Custom)
        return Status::failure(ErrorCode::InvalidArgument, "Mode::Custom needs applyFrame");
    const auto reports = proto::effectTransaction(effect);
    return sendAll(reports.data(), reports.size());
}

Status HidrawBackend::applyFrame(const proto::Frame &frame, proto::Brightness brightness) {
    const auto reports = proto::customFrameTransaction(frame, brightness);
    return sendAll(reports.data(), reports.size());
}

} // namespace ccp
