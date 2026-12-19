#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/Models.h"

namespace ccp {

struct HidrawNode {
    std::string devPath;      // e.g. /dev/hidraw2
    std::uint16_t vendorId = 0;
    std::uint16_t productId = 0;
    std::string port; // physical USB port from HID_PHYS without the "/inputN" suffix; empty when the kernel gives none
};

struct DiscoveryPaths {
    std::string sysClassHidraw = "/sys/class/hidraw";
    std::string devRoot = "/dev";
};

// The vendor id (kCherryVendorId) is defined once, in core/Models.h.
constexpr std::uint16_t kCherryUsagePage = 0xFF1C;
constexpr std::size_t kMaxDescriptorBytes = 4096; // a HID report descriptor is far smaller; more is not read
constexpr std::uint8_t kCherryReportId = 0x04;

// Hidraw nodes of Cherry devices that expose the RGB control report
// (usage page 0xFF1C, report id 0x04). Sorted by node name for determinism.
std::vector<HidrawNode> findCherryControlNodes(const DiscoveryPaths &paths = {});

} // namespace ccp
