#include "backend/UsbInfo.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace ccp {

namespace {

constexpr std::size_t kMaxAttributeBytes = 128;
constexpr std::size_t kMaxNameChars = 64;

// One short sysfs attribute, without the trailing newline. Empty when it is missing.
std::string readAttribute(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    std::string text(kMaxAttributeBytes, '\0');
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<std::size_t>(in.gcount()));
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) text.pop_back();
    return text;
}

// A name the device told us: printable ASCII only (it ends up in a text a person pastes into an issue), capped.
std::string cleanName(std::string text) {
    text.erase(std::remove_if(text.begin(), text.end(), [](unsigned char c) { return c < 0x20 || c >= 0x7f; }), text.end());
    if (text.size() > kMaxNameChars) text.resize(kMaxNameChars);
    return text;
}

bool parseHex16(const std::string &text, std::uint16_t &out) {
    if (text.empty() || text.size() > 4) return false;
    char *end = nullptr;
    const unsigned long v = std::strtoul(text.c_str(), &end, 16);
    if (end != text.c_str() + text.size() || v > 0xFFFF) return false;
    out = static_cast<std::uint16_t>(v);
    return true;
}

bool parseDecimal(const std::string &text, int &out) {
    if (text.empty() || text.size() > 6) return false;
    char *end = nullptr;
    const long v = std::strtol(text.c_str(), &end, 10);
    if (end != text.c_str() + text.size() || v < 0) return false;
    out = static_cast<int>(v);
    return true;
}

} // namespace

std::vector<UsbDeviceInfo> listUsbDevices(std::uint16_t vendorId, const std::string &sysRoot) {
    std::vector<UsbDeviceInfo> devices;
    std::error_code ec;
    fs::directory_iterator it(sysRoot, ec);
    // The error_code overloads: sysfs changes under us (an unplug) and the throwing ones would escape into the caller.
    for (; !ec && it != fs::directory_iterator(); it.increment(ec)) {
        const fs::path dir = it->path();
        UsbDeviceInfo d;
        // Interfaces (1-2:1.1) have no idVendor and fall out here.
        if (!parseHex16(readAttribute(dir / "idVendor"), d.vendorId) || d.vendorId != vendorId) continue;
        if (!parseHex16(readAttribute(dir / "idProduct"), d.productId)) continue;
        parseDecimal(readAttribute(dir / "busnum"), d.bus);
        parseDecimal(readAttribute(dir / "devnum"), d.device);
        d.manufacturer = cleanName(readAttribute(dir / "manufacturer"));
        d.product = cleanName(readAttribute(dir / "product"));
        // `serial` is deliberately not read.
        devices.push_back(std::move(d));
    }
    std::sort(devices.begin(), devices.end(), [](const UsbDeviceInfo &a, const UsbDeviceInfo &b) {
        return a.bus != b.bus ? a.bus < b.bus : a.device < b.device;
    });
    if (devices.size() > kMaxUsbDevicesListed) devices.resize(kMaxUsbDevicesListed);
    return devices;
}

std::string formatLsusbLine(const UsbDeviceInfo &d) {
    char head[64];
    std::snprintf(head, sizeof(head), "Bus %03d Device %03d: ID %04x:%04x", d.bus, d.device, d.vendorId, d.productId);
    std::string line = head;
    if (!d.manufacturer.empty()) line += " " + d.manufacturer;
    if (!d.product.empty()) line += " " + d.product;
    return line;
}

} // namespace ccp
