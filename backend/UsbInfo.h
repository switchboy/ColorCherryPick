#pragma once

// What `lsusb -d <vendor>:` would show, read from sysfs, so a report for an issue can include it without running a program.
// Read-only, no Qt. Serial numbers are NEVER read: they identify one unit.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ccp {

constexpr std::size_t kMaxUsbDevicesListed = 16;

struct UsbDeviceInfo {
    int bus = 0;
    int device = 0;
    std::uint16_t vendorId = 0;
    std::uint16_t productId = 0;
    std::string manufacturer; // the device's own strings, capped and stripped of control characters; may be empty
    std::string product;
};

// Every USB device of this vendor under `sysRoot` (the kernel's /sys/bus/usb/devices), ordered by bus and device number. A tree
// that is missing or unreadable gives an empty list.
std::vector<UsbDeviceInfo> listUsbDevices(std::uint16_t vendorId, const std::string &sysRoot = "/sys/bus/usb/devices");

// "Bus 001 Device 005: ID 046a:00c4 Cherry GmbH CHERRY MX BOARD 2.0S FL RGB" (the name part is left out when the device has none).
std::string formatLsusbLine(const UsbDeviceInfo &device);

} // namespace ccp
