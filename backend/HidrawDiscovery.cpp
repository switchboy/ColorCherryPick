#include "backend/HidrawDiscovery.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

#include "backend/HidDescriptor.h"

namespace fs = std::filesystem;

namespace ccp {

namespace {

// Parses "HID_ID=0003:0000046A:000000C4" from a uevent file.
bool readHidId(const fs::path &uevent, std::uint16_t &vendor, std::uint16_t &product) {
    std::ifstream in(uevent);
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("HID_ID=", 0) != 0) continue;
        unsigned bus = 0, v = 0, p = 0;
        if (std::sscanf(line.c_str(), "HID_ID=%x:%x:%x", &bus, &v, &p) != 3) return false;
        vendor = static_cast<std::uint16_t>(v);
        product = static_cast<std::uint16_t>(p);
        return true;
    }
    return false;
}

std::vector<std::uint8_t> readFile(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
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
        if (!readHidId(entry.path() / "device" / "uevent", node.vendorId, node.productId)) continue;
        if (node.vendorId != kCherryVendorId) continue;

        const auto descriptor = readFile(entry.path() / "device" / "report_descriptor");
        if (!descriptorHasReport(descriptor, kCherryUsagePage, kCherryReportId)) continue;

        node.devPath = (fs::path(paths.devRoot) / name).string();
        result.push_back(node);
    }
    // hidraw10 must come after hidraw2, so compare the numeric suffix first.
    auto number = [](const std::string &path) {
        const auto pos = path.find_last_not_of("0123456789");
        const std::string digits = path.substr(pos + 1);
        return digits.empty() ? -1L : std::stol(digits);
    };
    std::sort(result.begin(), result.end(), [&](const HidrawNode &a, const HidrawNode &b) {
        const long na = number(a.devPath), nb = number(b.devPath);
        return na != nb ? na < nb : a.devPath < b.devPath;
    });
    return result;
}

} // namespace ccp
