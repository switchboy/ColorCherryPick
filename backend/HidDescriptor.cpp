#include "backend/HidDescriptor.h"

namespace ccp {

namespace {

// The global items that decide what a Main item (Input, Output, Feature) means. Push saves them all, Pop restores them.
struct Globals {
    std::uint32_t page = 0;
    std::uint32_t reportId = 0;
    std::uint32_t size = 0;  // Report Size, bits
    std::uint32_t count = 0; // Report Count
};

} // namespace

bool descriptorDeclaresControlReport(const std::vector<std::uint8_t> &d, std::uint16_t usagePage, std::uint8_t reportId,
                                     std::size_t payloadBytes) {
    constexpr std::uint8_t kLongItem = 0xFE;
    constexpr int kTypeMain = 0, kTypeGlobal = 1;
    constexpr int kMainInput = 0x8, kMainOutput = 0x9;
    constexpr int kGlobalUsagePage = 0x0, kGlobalReportSize = 0x7, kGlobalReportId = 0x8, kGlobalReportCount = 0x9,
                  kGlobalPush = 0xA, kGlobalPop = 0xB;

    Globals g;
    std::vector<Globals> pushed;
    bool sawOutput = false, sawInput = false;
    std::size_t i = 0;
    while (i < d.size()) {
        const std::uint8_t prefix = d[i];
        if (prefix == kLongItem) {
            if (i + 1 >= d.size()) return false;
            i += 3 + d[i + 1];
            continue;
        }
        std::size_t size = prefix & 0x3;
        if (size == 3) size = 4;
        const int type = (prefix >> 2) & 0x3;
        const int tag = prefix >> 4;
        if (i + 1 + size > d.size()) return false; // truncated

        std::uint32_t value = 0;
        for (std::size_t b = 0; b < size; ++b) value |= static_cast<std::uint32_t>(d[i + 1 + b]) << (8 * b);

        if (type == kTypeGlobal) {
            if (tag == kGlobalUsagePage) g.page = value;
            else if (tag == kGlobalReportId) g.reportId = value;
            else if (tag == kGlobalReportSize) g.size = value;
            else if (tag == kGlobalReportCount) g.count = value;
            else if (tag == kGlobalPush) pushed.push_back(g);
            else if (tag == kGlobalPop && !pushed.empty()) {
                g = pushed.back();
                pushed.pop_back();
            }
        } else if (type == kTypeMain && (tag == kMainInput || tag == kMainOutput)) {
            // Only items of THIS report, on THIS page, of exactly the expected shape count.
            if (g.page == usagePage && g.reportId == reportId && g.size == 8 && g.count == payloadBytes) {
                (tag == kMainOutput ? sawOutput : sawInput) = true;
                if (sawOutput && sawInput) return true;
            }
        }
        i += 1 + size;
    }
    return false;
}

} // namespace ccp
