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

// Does the node we just opened still belong to the device discovery described? hidraw numbers are reused after an
// unplug, so between "found hidraw3" and open() a different device (or none) may be behind that name.
bool nodeIsTheDiscoveredDevice(int fd, const HidrawNode &node) {
    hidraw_devinfo info{};
    if (::ioctl(fd, HIDIOCGRAWINFO, &info) < 0) return false; // not a hidraw node at all
    return info.bustype == 3 /* BUS_USB */ && static_cast<std::uint16_t>(info.vendor) == node.vendorId &&
           static_cast<std::uint16_t>(info.product) == node.productId;
}

Status openKeyboard(const DiscoveryPaths &paths, const std::function<bool(int, const HidrawNode &)> &check,
                    const std::string &selectedPort, int &fd, std::optional<DeviceInfo> *info) {
    auto nodes = findCherryControlNodes(paths);
    if (!selectedPort.empty()) {
        // The user chose a keyboard: that one or none. It is never swapped for another.
        nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const HidrawNode &n) { return n.port != selectedPort; }),
                    nodes.end());
        if (nodes.empty())
            return Status::failure(ErrorCode::DeviceNotFound,
                                   "The keyboard you selected is not connected (" + selectedPort + ")");
    }
    if (nodes.empty())
        return Status::failure(ErrorCode::DeviceNotFound,
                               "No Cherry keyboard with RGB control found");

    int lastErrno = 0;
    const HidrawNode *lastTried = nullptr;
    for (const auto &node : nodes) {
        fd = ::open(node.devPath.c_str(), O_RDWR | O_CLOEXEC);
        if (fd >= 0) {
            if (check(fd, node)) {
                if (info) *info = DeviceInfo{node.vendorId, node.productId, node.port};
                return Status::success();
            }
            ::close(fd); // someone else's device: never write to it
            fd = -1;
            lastErrno = ENODEV;
            lastTried = &node;
            continue;
        }
        lastErrno = errno;
        lastTried = &node;
    }
    // The message names the node whose error we report.
    if (lastErrno == EACCES || lastErrno == EPERM)
        return Status::failure(ErrorCode::PermissionDenied,
                               "Permission denied opening " + lastTried->devPath +
                                   ". The udev rule 70-cherry-rgb.rules is missing or was removed: install it (packaging/udev) "
                                   "and replug the keyboard.");
    if (lastErrno == ENODEV)
        return Status::failure(ErrorCode::DeviceNotFound,
                               "The keyboard changed while the app was connecting to it (" + lastTried->devPath +
                                   " is no longer the keyboard that was found: it was unplugged or replaced), so nothing was "
                                   "written. The app reconnects by itself shortly, or press Reconnect. Wait for that before you "
                                   "apply anything.");
    return Status::failure(ErrorCode::IoError,
                           "Cannot open " + lastTried->devPath + ": " + errnoText(lastErrno));
}

} // namespace

HidrawBackend::HidrawBackend(Options options) : m_options(std::move(options)) {
    // 0 or less would make every exchange time out at once: use the default instead.
    m_options.timeoutMs = m_options.timeoutMs <= 0 ? 500 : std::min(m_options.timeoutMs, 60000);
    if (!m_options.opener) {
        auto check = m_options.nodeCheck ? m_options.nodeCheck : std::function<bool(int, const HidrawNode &)>(nodeIsTheDiscoveredDevice);
        m_options.opener = [paths = m_options.discovery, check, info = &m_device, selected = &m_selectedPort](int &fd) {
            return openKeyboard(paths, check, *selected, fd, info);
        };
    }
}

HidrawBackend::~HidrawBackend() { close(); }

std::vector<DeviceInfo> HidrawBackend::availableDevices() const {
    std::vector<DeviceInfo> devices;
    for (const HidrawNode &n : findCherryControlNodes(m_options.discovery)) devices.push_back({n.vendorId, n.productId, n.port});
    return devices;
}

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

Status HidrawBackend::sendAll(const proto::Report *first, std::size_t count) {
    if (!isOpen()) return Status::failure(ErrorCode::NotConnected, "Keyboard is not open");

    drainInput();
    for (std::size_t i = 0; i < count; ++i) {
        Status s = exchange(first[i]);
        if (!s.ok()) {
            // Packets 0..3 (start, set, trailer, end) are the transaction. A per-key frame goes on after it with its
            // data chunks: a failure there leaves part of the picture written, and nothing known can undo that, so the
            // caller is told (PartialFrame); applying again rewrites the whole picture.
            //
            // DECISION TO REVISIT: the End packet itself (i == 3) counts as "inside the transaction". If it is the one that
            // failed, windDown sends End once more. That is a packet we already know and it is harmless if the first one did
            // arrive, but it means End may be sent twice. Kept for now; if a model turns out to dislike it, treat i == 3 like
            // the data chunks instead (report and let the caller close, without a second End).
            windDown(s, i <= 3);
            if (i > 3) {
                return Status::failure(ErrorCode::PartialFrame,
                                       "The per-key picture was only partly written (" + s.message() + ")");
            }
            return s;
        }
    }
    return Status::success();
}

Status HidrawBackend::query(const proto::ReadQuery &q, std::vector<std::uint8_t> &data) {
    if (!writeReport(proto::readQuery(q))) {
        const std::string why = errno != 0 ? errnoText(errno) : "short write";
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
        windDown(s, true);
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
        windDown(failure, true);
        return failure;
    }
    if (Status s = exchange(proto::transactionEnd()); !s.ok()) {
        windDown(s, true);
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
