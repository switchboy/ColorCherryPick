#pragma once

#include <cstdint>
#include <vector>

namespace ccp {

// True if the HID report descriptor declares `reportId` inside a section whose
// current Usage Page is `usagePage`. Walks short items only (long items skipped).
bool descriptorHasReport(const std::vector<std::uint8_t> &descriptor, std::uint16_t usagePage,
                         std::uint8_t reportId);

} // namespace ccp
