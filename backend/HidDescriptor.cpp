#include "backend/HidDescriptor.h"

namespace ccp {

bool descriptorHasReport(const std::vector<std::uint8_t> &d, std::uint16_t usagePage,
                         std::uint8_t reportId) {
    constexpr std::uint8_t kLongItem = 0xFE;
    constexpr int kTypeGlobal = 1;
    constexpr int kTagUsagePage = 0x0;
    constexpr int kTagReportId = 0x8;
    constexpr int kTagPush = 0xA;
    constexpr int kTagPop = 0xB;

    std::uint16_t page = 0;
    std::vector<std::uint16_t> pushed; // Push/Pop save and restore the global state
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
        for (std::size_t b = 0; b < size; ++b)
            value |= static_cast<std::uint32_t>(d[i + 1 + b]) << (8 * b);

        if (type == kTypeGlobal) {
            if (tag == kTagUsagePage) page = static_cast<std::uint16_t>(value);
            else if (tag == kTagReportId && page == usagePage && value == reportId) return true;
            else if (tag == kTagPush) pushed.push_back(page);
            else if (tag == kTagPop && !pushed.empty()) {
                page = pushed.back();
                pushed.pop_back();
            }
        }
        i += 1 + size;
    }
    return false;
}

} // namespace ccp
