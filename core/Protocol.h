#pragma once

// Cherry RGB keyboard wire protocol: pure encoding, no I/O, no Qt.
// Only byte layouts verified on real hardware (046a:00c4) live here.
// See docs/spike-0.md.

#include <array>
#include <cstddef>
#include <cstdint>

#include "core/Rgb.h"

namespace ccp::proto {

constexpr std::size_t kReportSize = 64;
constexpr std::uint8_t kReportId = 0x04;

using Report = std::array<std::uint8_t, kReportSize>;

enum class Brightness : std::uint8_t { Off = 0, Low = 1, Medium = 2, High = 3, Full = 4 };

// Report layout: [0]=id, [1..2]=checksum (u16 LE), [3]=command, [4..]=payload.
// Checksum is the u16 sum of bytes 3..63.
std::uint16_t computeChecksum(const Report &report);

// True when the report id is correct and the stored checksum matches.
bool isValid(const Report &report);

Report transactionStart();
Report transactionEnd();

// Static single colour. Speed is fixed to "medium" (ignored by static mode).
Report setStatic(Rgb color, Brightness brightness);

// Fixed packet the vendor tool sends after every set. Purpose unknown; replayed verbatim.
Report setTrailer();

// Complete transaction: start, setStatic, trailer, end.
std::array<Report, 4> staticColorTransaction(Rgb color, Brightness brightness);

} // namespace ccp::proto
