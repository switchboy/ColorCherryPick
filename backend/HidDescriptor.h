#pragma once

#include <cstdint>
#include <vector>

namespace ccp {

// True if the HID report descriptor defines, under Usage Page `usagePage`, the report `reportId` with BOTH an Output item and
// an Input item of exactly `payloadBytes` bytes (Report Size 8, Report Count `payloadBytes`). That is the shape of the control
// channel this app sends and reads (64 byte reports: the id plus 63 bytes), so a node that merely has a report with that id
// but another size is not driven. Walks short items; long items are skipped; Push and Pop are honoured.
bool descriptorDeclaresControlReport(const std::vector<std::uint8_t> &descriptor, std::uint16_t usagePage,
                                     std::uint8_t reportId, std::size_t payloadBytes);

} // namespace ccp
