#pragma once

// Cherry RGB keyboard wire protocol: pure encoding, no I/O, no Qt.
// Only byte layouts verified on real hardware (046a:00c4) live here.
// See docs/spike-0.md.

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/Rgb.h"

namespace ccp::proto {

constexpr std::size_t kReportSize = 64;
constexpr std::uint8_t kReportId = 0x04;

using Report = std::array<std::uint8_t, kReportSize>;

enum class Brightness : std::uint8_t { Off = 0, Low = 1, Medium = 2, High = 3, Full = 4 };

enum class Speed : std::uint8_t { VeryFast = 0, Fast = 1, Medium = 2, Slow = 3, VerySlow = 4 };

// Built-in firmware modes (values from the vendor tool traffic, via cherryrgb-rs).
// Only the "official" ones are listed. The unofficial ones (radar 0x04, vortex 0x05, fire 0x06, stars 0x07, rain 0x0B,
// wave-mid 0x0E) were tried on a 00c4 and are ignored by it (docs/spike-1.md), so they are not offered.
// Static is verified on a 046a:00c4; the rest are unverified there until spike S1.
enum class Mode : std::uint8_t {
    Wave = 0x00,      // colour + speed, or rainbow
    Spectrum = 0x01,  // speed
    Breathing = 0x02, // colour + speed
    Static = 0x03,    // colour
    Custom = 0x08,    // per-key colours; NOT valid for applyEffect, use a Frame
    Rolling = 0x0A,   // speed
    Curve = 0x0C,     // colour + speed
    Scan = 0x0F,      // colour
    Radiation = 0x12, // colour + speed
    Ripples = 0x13,   // colour + speed, spreads from the pressed key
    SingleKey = 0x15, // colour + speed, lights the pressed key
};

struct Effect {
    Mode mode = Mode::Static;
    Rgb color{};
    Brightness brightness = Brightness::Medium;
    Speed speed = Speed::Medium;
    bool rainbow = false; // use the firmware's colour cycling instead of `color`
};

// One colour per key slot. The slot to physical key mapping is per model (spike S2).
constexpr std::size_t kKeySlots = 126;
using Frame = std::array<Rgb, kKeySlots>;

// Report layout: [0]=id, [1..2]=checksum (u16 LE), [3]=command, [4..]=payload.
// Checksum is the u16 sum of bytes 3..63.
std::uint16_t computeChecksum(const Report &report);

// True when the report id is correct and the stored checksum matches.
bool isValid(const Report &report);

Report transactionStart();
Report transactionEnd();

// Mode, colour, brightness, speed and rainbow flag in one packet.
Report setAnimation(const Effect &effect);

// Static single colour. Speed is "medium" (ignored by static mode).
Report setStatic(Rgb color, Brightness brightness);

// Fixed packet the vendor tool sends after every set. Purpose unknown; replayed verbatim.
Report setTrailer();

// Complete transaction: start, setAnimation, trailer, end.
std::array<Report, 4> effectTransaction(const Effect &effect);
std::array<Report, 4> staticColorTransaction(Rgb color, Brightness brightness);

// Per-key colours: one SetCustomLED packet carries a slice of the frame.
// Layout: [3]=0x0B, [4]=data length, [5..6]=byte offset (u16 LE), [7]=0, [8..]=RGB triples.
constexpr std::size_t kCustomChunkBytes = 56;
constexpr std::size_t kCustomChunkCount = (kKeySlots * 3 + kCustomChunkBytes - 1) / kCustomChunkBytes; // 7
Report customLedChunk(const Frame &frame, std::size_t chunkIndex);

// Sequence the vendor tool uses for per-key colours: start, set-animation(Custom),
// trailer, end, then the 7 data chunks. UNVERIFIED on a 046a:00c4 until spike S2.
// This writes keyboard memory: call once per user action, never at animation rate.
std::vector<Report> customFrameTransaction(const Frame &frame, Brightness brightness);

} // namespace ccp::proto
