#include "backend/HidrawBackend.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <string>

#include <fcntl.h>
#include <linux/hidraw.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "backend/HidrawDiscovery.h"
#include "backend/HidrawInternal.h"

namespace ccp {

using hidraw_detail::errnoText;

namespace {

// Does the node we just opened still belong to the device discovery described? hidraw numbers are reused after an
// unplug, so between "found hidraw3" and open() a different device (or none) may be behind that name.
bool nodeIsTheDiscoveredDevice(int fd, const HidrawNode &node) {
    hidraw_devinfo info{};
    if (::ioctl(fd, HIDIOCGRAWINFO, &info) < 0) return false; // not a hidraw node at all
    return info.bustype == 3 /* BUS_USB */ && static_cast<std::uint16_t>(info.vendor) == node.vendorId &&
           static_cast<std::uint16_t>(info.product) == node.productId;
}

Status openKeyboard(const DiscoveryPaths &paths, const std::function<bool(int, const HidrawNode &)> &check,
                    const std::string &selectedPort, int &fd, std::optional<DeviceInfo> *info) {
    auto nodes = findCherryControlNodes(paths);
    if (!selectedPort.empty()) {
        // The user chose a keyboard: that one or none. It is never swapped for another.
        nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const HidrawNode &n) { return n.port != selectedPort; }),
                    nodes.end());
        if (nodes.empty())
            return Status::failure(ErrorCode::DeviceNotFound,
                                   "The keyboard you selected is not connected (" + selectedPort + ")");
    }
    if (nodes.empty())
        return Status::failure(ErrorCode::DeviceNotFound,
                               "No Cherry keyboard with RGB control found");

    int lastErrno = 0;
    const HidrawNode *lastTried = nullptr;
    for (const auto &node : nodes) {
        fd = ::open(node.devPath.c_str(), O_RDWR | O_CLOEXEC);
        if (fd >= 0) {
            if (check(fd, node)) {
                if (info) *info = DeviceInfo{node.vendorId, node.productId, node.port};
                return Status::success();
            }
            ::close(fd); // someone else's device: never write to it
            fd = -1;
            lastErrno = ENODEV;
            lastTried = &node;
            continue;
        }
        lastErrno = errno;
        lastTried = &node;
    }
    // The message names the node whose error we report.
    if (lastErrno == EACCES || lastErrno == EPERM)
        return Status::failure(ErrorCode::PermissionDenied,
                               "Permission denied opening " + lastTried->devPath +
                                   ". The udev rule 70-cherry-rgb.rules is missing or was removed: install it (packaging/udev) "
                                   "and replug the keyboard.");
    if (lastErrno == ENODEV)
        return Status::failure(ErrorCode::DeviceNotFound,
                               "The keyboard changed while the app was connecting to it (" + lastTried->devPath +
                                   " is no longer the keyboard that was found: it was unplugged or replaced), so nothing was "
                                   "written. The app reconnects by itself shortly, or press Reconnect. Wait for that before you "
                                   "apply anything.");
    return Status::failure(ErrorCode::IoError,
                           "Cannot open " + lastTried->devPath + ": " + errnoText(lastErrno));
}

} // namespace

HidrawBackend::HidrawBackend(Options options) : m_options(std::move(options)) {
    // 0 or less would make every exchange time out at once: use the default instead.
    m_options.timeoutMs = m_options.timeoutMs <= 0 ? 500 : std::min(m_options.timeoutMs, 60000);
    if (!m_options.opener) {
        auto check = m_options.nodeCheck ? m_options.nodeCheck : std::function<bool(int, const HidrawNode &)>(nodeIsTheDiscoveredDevice);
        m_options.opener = [paths = m_options.discovery, check, info = &m_device, selected = &m_selectedPort](int &fd) {
            return openKeyboard(paths, check, *selected, fd, info);
        };
    }
}

HidrawBackend::~HidrawBackend() { close(); }

std::vector<DeviceInfo> HidrawBackend::availableDevices() const {
    std::vector<DeviceInfo> devices;
    for (const HidrawNode &n : findCherryControlNodes(m_options.discovery)) devices.push_back({n.vendorId, n.productId, n.port});
    return devices;
}

Status HidrawBackend::open() {
    if (isOpen()) return Status::success();
    int fd = -1;
    Status s = m_options.opener(fd);
    if (!s.ok()) {
        if (fd >= 0) ::close(fd); // an opener that fails after opening must not leak
        return s;
    }
    if (fd < 0)
        return Status::failure(ErrorCode::IoError, "Opener reported success without a device");
    m_fd = fd;
    return Status::success();
}

void HidrawBackend::close() {
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
}

} // namespace ccp
