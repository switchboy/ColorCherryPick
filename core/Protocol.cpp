#include "core/Protocol.h"

#include <algorithm>

namespace ccp::proto {

namespace {

constexpr std::uint8_t kCmdTransactionStart = 0x01;
constexpr std::uint8_t kCmdTransactionEnd = 0x02;
constexpr std::uint8_t kCmdSetAnimation = 0x06;

constexpr std::uint8_t kCmdSetCustomLed = 0x0B;

// Payload offsets within the full report.
constexpr std::size_t kOffCommand = 3;
constexpr std::size_t kOffMode = 9;
constexpr std::size_t kOffBrightness = 10;
constexpr std::size_t kOffSpeed = 11;
constexpr std::size_t kOffRainbow = 13;
constexpr std::size_t kOffRed = 14;

Report makeReport(std::uint8_t command) {
    Report r{};
    r[0] = kReportId;
    r[kOffCommand] = command;
    return r;
}

Report seal(Report r) {
    const std::uint16_t sum = computeChecksum(r);
    r[1] = static_cast<std::uint8_t>(sum & 0xff);
    r[2] = static_cast<std::uint8_t>(sum >> 8);
    return r;
}

} // namespace

std::uint16_t computeChecksum(const Report &report) {
    std::uint16_t sum = 0;
    for (std::size_t i = kOffCommand; i < kReportSize; ++i)
        sum = static_cast<std::uint16_t>(sum + report[i]);
    return sum;
}

bool isValid(const Report &report) {
    if (report[0] != kReportId) return false;
    const std::uint16_t stored = static_cast<std::uint16_t>(report[1] | (report[2] << 8));
    return stored == computeChecksum(report);
}

Report transactionStart() { return seal(makeReport(kCmdTransactionStart)); }

Report transactionEnd() { return seal(makeReport(kCmdTransactionEnd)); }

Report setAnimation(const Effect &effect) {
    Report r = makeReport(kCmdSetAnimation);
    // Constant bytes observed in every capture; meaning unknown.
    r[4] = 0x09;
    r[5] = 0x00;
    r[6] = 0x00;
    r[7] = 0x55;
    r[8] = 0x00;
    r[kOffMode] = static_cast<std::uint8_t>(effect.mode);
    r[kOffBrightness] = static_cast<std::uint8_t>(effect.brightness);
    r[kOffSpeed] = static_cast<std::uint8_t>(effect.speed);
    r[kOffRainbow] = effect.rainbow ? 1 : 0;
    r[kOffRed] = effect.color.r;
    r[kOffRed + 1] = effect.color.g;
    r[kOffRed + 2] = effect.color.b;
    return seal(r);
}

Report setStatic(Rgb color, Brightness brightness) {
    Effect e;
    e.mode = Mode::Static;
    e.color = color;
    e.brightness = brightness;
    return setAnimation(e);
}

Report setTrailer() {
    Report r = makeReport(kCmdSetAnimation);
    r[4] = 0x01;
    r[5] = 0x18;
    r[6] = 0x00;
    r[7] = 0x55;
    r[8] = 0x01;
    return seal(r);
}

std::array<Report, 4> effectTransaction(const Effect &effect) {
    return {transactionStart(), setAnimation(effect), setTrailer(), transactionEnd()};
}

std::array<Report, 4> staticColorTransaction(Rgb color, Brightness brightness) {
    Effect e;
    e.mode = Mode::Static;
    e.color = color;
    e.brightness = brightness;
    return effectTransaction(e);
}

std::optional<Report> customLedChunk(const Frame &frame, std::size_t chunkIndex) {
    constexpr std::size_t kTotalBytes = kKeySlots * 3;
    if (chunkIndex >= kCustomChunkCount) return std::nullopt;
    const std::size_t offset = chunkIndex * kCustomChunkBytes;
    Report r = makeReport(kCmdSetCustomLed);

    const std::size_t length = std::min(kCustomChunkBytes, kTotalBytes - offset);
    r[4] = static_cast<std::uint8_t>(length);
    r[5] = static_cast<std::uint8_t>(offset & 0xff);
    r[6] = static_cast<std::uint8_t>(offset >> 8);
    r[7] = 0x00;
    for (std::size_t i = 0; i < length; ++i) {
        const std::size_t byteIndex = offset + i;
        const Rgb &key = frame[byteIndex / 3];
        const std::uint8_t channel[3] = {key.r, key.g, key.b};
        r[8 + i] = channel[byteIndex % 3];
    }
    return seal(r);
}

std::vector<Report> customFrameTransaction(const Frame &frame, Brightness brightness) {
    Effect e;
    e.mode = Mode::Custom;
    e.brightness = brightness;
    e.speed = Speed::Slow;

    std::vector<Report> out;
    out.reserve(4 + kCustomChunkCount);
    for (const Report &r : effectTransaction(e)) out.push_back(r);
    for (std::size_t i = 0; i < kCustomChunkCount; ++i) out.push_back(*customLedChunk(frame, i)); // i < kCustomChunkCount
    return out;
}

} // namespace ccp::proto
