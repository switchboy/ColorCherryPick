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
