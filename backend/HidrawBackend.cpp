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

Status openRealKeyboard(int &fd) {
    const auto nodes = findCherryControlNodes();
    if (nodes.empty())
        return Status::failure(ErrorCode::DeviceNotFound,
                               "No Cherry keyboard with RGB control found");

    int lastErrno = 0;
    for (const auto &node : nodes) {
        fd = ::open(node.devPath.c_str(), O_RDWR | O_CLOEXEC);
        if (fd >= 0) return Status::success();
        lastErrno = errno;
    }
    if (lastErrno == EACCES || lastErrno == EPERM)
        return Status::failure(ErrorCode::PermissionDenied,
                               "Permission denied opening " + nodes.front().devPath +
                                   ". Install the udev rule (packaging/udev) and replug the keyboard.");
    return Status::failure(ErrorCode::IoError, "Cannot open " + nodes.front().devPath + ": " +
                                                   errnoText(lastErrno));
}

} // namespace

HidrawBackend::HidrawBackend(Options options) : m_options(std::move(options)) {
    if (!m_options.opener) m_options.opener = openRealKeyboard;
}

HidrawBackend::~HidrawBackend() { close(); }

Status HidrawBackend::open() {
    if (isOpen()) return Status::success();
    int fd = -1;
    Status s = m_options.opener(fd);
    if (!s.ok()) return s;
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
        if (::poll(&p, 1, 0) <= 0 || !(p.revents & POLLIN)) return;
        if (::read(m_fd, scratch.data(), scratch.size()) <= 0) return;
    }
}

Status HidrawBackend::exchange(const proto::Report &packet) {
    const ssize_t written = ::write(m_fd, packet.data(), packet.size());
    if (written != static_cast<ssize_t>(packet.size())) {
        const std::string why = written < 0 ? errnoText(errno) : "short write";
        close();
        return Status::failure(ErrorCode::IoError, "Write failed: " + why);
    }

    // The node also carries other report ids (media keys, status, key events). They
    // can arrive between our packet and its echo; skip them without looking at the
    // contents and keep waiting for the echo on our own channel.
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::milliseconds(m_options.timeoutMs);
    for (;;) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
        pollfd p{m_fd, POLLIN, 0};
        int rc;
        do {
            rc = ::poll(&p, 1, static_cast<int>(std::max<long long>(0, left.count())));
        } while (rc < 0 && errno == EINTR);
        if (rc == 0) {
            close();
            return Status::failure(ErrorCode::Timeout, "Keyboard did not answer in time");
        }
        if (rc < 0 || (p.revents & (POLLERR | POLLHUP | POLLNVAL))) {
            close();
            return Status::failure(ErrorCode::IoError, "Device lost while waiting for answer");
        }

        proto::Report echo{};
        const ssize_t got = ::read(m_fd, echo.data(), echo.size());
        if (got <= 0) {
            const std::string why = got < 0 ? errnoText(errno) : "device closed";
            close();
            return Status::failure(ErrorCode::IoError, "Read failed: " + why);
        }
        if (echo[0] != proto::kReportId) continue; // not our channel

        if (got != static_cast<ssize_t>(echo.size()) || !proto::isValid(echo) || echo != packet)
            return Status::failure(ErrorCode::ProtocolError,
                                   "Keyboard answered with an unexpected report (sent " +
                                       headHex(packet) + ", got " + headHex(echo) + ", " +
                                       std::to_string(got) + " bytes)");
        return Status::success();
    }
}

Status HidrawBackend::sendAll(const proto::Report *first, std::size_t count) {
    if (!isOpen()) return Status::failure(ErrorCode::NotConnected, "Keyboard is not open");

    drainInput();
    for (std::size_t i = 0; i < count; ++i) {
        Status s = exchange(first[i]);
        if (!s.ok()) {
            // Inside a transaction (start, set, trailer) the keyboard would otherwise
            // stay half-open. Best effort: send the end packet, do not wait for it.
            if (s.code() == ErrorCode::ProtocolError && i <= 2 && isOpen()) {
                const proto::Report end = proto::transactionEnd();
                (void)::write(m_fd, end.data(), end.size());
            }
            return s;
        }
    }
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
