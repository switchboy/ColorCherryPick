#pragma once

// Small helpers shared by the three files that implement HidrawBackend (HidrawBackend.cpp: opening, HidrawExchange.cpp: one
// packet and its echo, HidrawTransactions.cpp: whole sequences). Not part of the public interface.

#include <cstring>
#include <string>

#include "core/Protocol.h"

namespace ccp::hidraw_detail {

inline std::string errnoText(int err) { return std::strerror(err); }

// First bytes as hex, for error messages (report ids, command and checksum only).
inline std::string headHex(const proto::Report &r, std::size_t count = 12) {
    static const char digits[] = "0123456789abcdef";
    std::string out;
    for (std::size_t i = 0; i < count && i < r.size(); ++i) {
        out += digits[r[i] >> 4];
        out += digits[r[i] & 0xf];
    }
    return out;
}


} // namespace ccp::hidraw_detail
