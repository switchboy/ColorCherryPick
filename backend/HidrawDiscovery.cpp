#include "backend/HidrawDiscovery.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <limits>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

#include "backend/HidDescriptor.h"
#include "core/Protocol.h"

namespace fs = std::filesystem;

namespace ccp {

namespace {

constexpr unsigned kBusUsb = 3; // BUS_USB in <linux/input.h>

// One hexadecimal field that must fit `max`; anything else (empty, trailing junk, too big) is refused instead of
// being truncated into a different id.
bool parseHexField(const std::string &text, unsigned long max, unsigned long &out) {
    if (text.empty() || text.size() > 8) return false;
    char *end = nullptr;
    out = std::strtoul(text.c_str(), &end, 16);
    return end == text.c_str() + text.size() && out <= max;
}

// Parses "HID_ID=0003:0000046A:000000C4" (and "HID_PHYS=usb-0000:0a:00.3-2/input1", which comes after it in the file) from a
// uevent file. Only USB devices (bus 3) are accepted: a Bluetooth or virtual device that reports the same ids would be sent
// USB-shaped packets. `port` is the physical USB port without the "/inputN" suffix, or empty.
bool readHidId(const fs::path &uevent, std::uint16_t &vendor, std::uint16_t &product, std::string &port) {
    std::ifstream in(uevent);
    std::string line;
    bool haveId = false;
    while (std::getline(in, line)) {
        if (line.rfind("HID_PHYS=", 0) == 0) {
            port = line.substr(9);
            const auto slash = port.rfind("/input"); // "usb-0000:0a:00.3-2/input1" -> "usb-0000:0a:00.3-2"
            if (slash != std::string::npos) port.erase(slash);
            continue;
        }
        if (line.rfind("HID_ID=", 0) != 0 || haveId) continue;
        const std::string value = line.substr(7);
        const auto a = value.find(':');
        const auto b = a == std::string::npos ? a : value.find(':', a + 1);
        if (b == std::string::npos) return false;
        unsigned long bus = 0, v = 0, p = 0;
        if (!parseHexField(value.substr(0, a), 0xFFFF, bus) || !parseHexField(value.substr(a + 1, b - a - 1), 0xFFFF, v) ||
            !parseHexField(value.substr(b + 1), 0xFFFF, p))
            return false;
        if (bus != kBusUsb) return false;
        vendor = static_cast<std::uint16_t>(v);
        product = static_cast<std::uint16_t>(p);
        haveId = true;
    }
    return haveId;
}

// At most kMaxDescriptorBytes: sysfs is the kernel's, but the root is configurable and the worker thread reads it.
std::vector<std::uint8_t> readFile(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<std::uint8_t> data(kMaxDescriptorBytes);
    in.read(reinterpret_cast<char *>(data.data()), static_cast<std::streamsize>(data.size()));
    data.resize(static_cast<std::size_t>(in.gcount()));
    return data;
}

} // namespace

std::vector<HidrawNode> findCherryControlNodes(const DiscoveryPaths &paths) {
    std::vector<HidrawNode> result;
    std::error_code ec;
    fs::directory_iterator it(paths.sysClassHidraw, ec);
    // Advance with the error_code overload: sysfs can change under us (unplug) and the
    // throwing operator++ would escape into the worker thread.
    for (; !ec && it != fs::directory_iterator(); it.increment(ec)) {
        const fs::directory_entry &entry = *it;
        const std::string name = entry.path().filename().string();
        if (name.rfind("hidraw", 0) != 0) continue;

        HidrawNode node;
        if (!readHidId(entry.path() / "device" / "uevent", node.vendorId, node.productId, node.port)) continue;
        if (node.vendorId != kCherryVendorId) continue;

        const auto descriptor = readFile(entry.path() / "device" / "report_descriptor");
        if (!descriptorDeclaresControlReport(descriptor, kCherryUsagePage, kCherryReportId, proto::kReportSize - 1)) continue;

        node.devPath = (fs::path(paths.devRoot) / name).string();
        result.push_back(node);
    }
    // hidraw10 must come after hidraw2, so compare the numeric suffix first.
    // from_chars does not throw: a hostile name with a huge number (it would overflow stol and abort the worker thread)
    // simply sorts last.
    auto number = [](const std::string &path) {
        const auto pos = path.find_last_not_of("0123456789");
        const std::string digits = path.substr(pos + 1);
        if (digits.empty()) return -1LL;
        long long value = 0;
        const auto r = std::from_chars(digits.data(), digits.data() + digits.size(), value);
        return r.ec == std::errc() ? value : std::numeric_limits<long long>::max();
    };
    std::sort(result.begin(), result.end(), [&](const HidrawNode &a, const HidrawNode &b) {
        const long long na = number(a.devPath), nb = number(b.devPath);
        return na != nb ? na < nb : a.devPath < b.devPath;
    });
    return result;
}

} // namespace ccp
