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
    for (const auto &entry : fs::directory_iterator(paths.sysClassHidraw, ec)) {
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
    std::sort(result.begin(), result.end(),
              [](const HidrawNode &a, const HidrawNode &b) { return a.devPath < b.devPath; });
    return result;
}

} // namespace ccp
