#include "core/Protocol.h"

namespace ccp::proto {

namespace {

constexpr std::uint8_t kCmdTransactionStart = 0x01;
constexpr std::uint8_t kCmdTransactionEnd = 0x02;
constexpr std::uint8_t kCmdSetAnimation = 0x06;

constexpr std::uint8_t kModeStatic = 0x03;
constexpr std::uint8_t kSpeedMedium = 0x02;

// Payload offsets within the full report.
constexpr std::size_t kOffCommand = 3;
constexpr std::size_t kOffMode = 9;
constexpr std::size_t kOffBrightness = 10;
constexpr std::size_t kOffSpeed = 11;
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

Report setStatic(Rgb color, Brightness brightness) {
    Report r = makeReport(kCmdSetAnimation);
    // Constant bytes observed in every capture; meaning unknown.
    r[4] = 0x09;
    r[5] = 0x00;
    r[6] = 0x00;
    r[7] = 0x55;
    r[8] = 0x00;
    r[kOffMode] = kModeStatic;
    r[kOffBrightness] = static_cast<std::uint8_t>(brightness);
    r[kOffSpeed] = kSpeedMedium;
    r[kOffRed] = color.r;
    r[kOffRed + 1] = color.g;
    r[kOffRed + 2] = color.b;
    return seal(r);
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

std::array<Report, 4> staticColorTransaction(Rgb color, Brightness brightness) {
    return {transactionStart(), setStatic(color, brightness), setTrailer(), transactionEnd()};
}

} // namespace ccp::proto
