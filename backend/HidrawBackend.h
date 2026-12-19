#pragma once

#include <functional>

#include "backend/HidrawDiscovery.h"
#include "backend/KeyboardBackend.h"

namespace ccp {

// Talks to the keyboard through the kernel's hidraw node. No third party deps.
class HidrawBackend : public KeyboardBackend {
public:
    // Opens the device and returns its fd (>= 0) on success.
    using Opener = std::function<Status(int &fd)>;

    struct Options {
        int timeoutMs = 500; // per packet, waiting for the echo
        Opener opener;       // empty: discover the keyboard under `discovery`
        DiscoveryPaths discovery; // where the default opener looks (tests point it elsewhere)
        // The default opener asks the opened fd who it really is and calls this with the node discovery chose. false:
        // refuse that node (another device may have taken the node name between discovery and open). Empty: ask the
        // kernel (HIDIOCGRAWINFO) and require the same bus, vendor and product. Tests of fake nodes replace it.
        std::function<bool(int fd, const HidrawNode &node)> nodeCheck;
    };

    HidrawBackend() : HidrawBackend(Options{}) {}
    explicit HidrawBackend(Options options);
    ~HidrawBackend() override;
    HidrawBackend(const HidrawBackend &) = delete;
    HidrawBackend &operator=(const HidrawBackend &) = delete;

    std::vector<DeviceInfo> availableDevices() const override;
    void selectDevice(const std::string &port) override { m_selectedPort = port; }
    void setLooseEcho(bool loose) override { m_looseEcho = loose; }
    Status open() override;
    void close() override;
    bool isOpen() const override { return m_fd >= 0; }
    std::optional<DeviceInfo> device() const override {
        return (m_fd >= 0 && m_device) ? m_device : std::nullopt;
    }
    Status applyEffect(const proto::Effect &effect) override;
    Status applyFrame(const proto::Frame &frame, proto::Brightness brightness) override;
    Status readKeyTable(KeyTable &out) override;

private:
    bool writeReport(const proto::Report &packet);
    // Waits (bounded by the timeout) for the next report on OUR channel (id 0x04),
    // skipping reports of other ids without looking at them. A Timeout leaves the fd open, like every failure.
    Status readOwnReport(proto::Report &out, ssize_t &got);
    Status exchange(const proto::Report &packet);
    // Best effort: tell the keyboard the transaction is over and swallow its echo, so a
    // late echo cannot be mistaken for the answer to the next packet.
    void abortTransaction();
    // After a failed packet: end an open transaction (known packet only) and drop the connection if it went quiet.
    void windDown(const Status &failure, bool inTransaction);
    Status sendAll(const proto::Report *first, std::size_t count);
    // One read query and its reply (header-only checksum); the data goes to `data`.
    Status query(const proto::ReadQuery &query, std::vector<std::uint8_t> &data);
    void drainInput();

    Options m_options;
    int m_fd = -1;
    std::optional<DeviceInfo> m_device; // set by the default opener
    std::string m_selectedPort;         // "" = the first keyboard found
    bool m_looseEcho = false;           // see KeyboardBackend::setLooseEcho
    // Is `echo` the answer to `sent`? Strict: identical and valid. Loose: a full report on our channel, same command.
    bool echoMatches(const proto::Report &echo, ssize_t got, const proto::Report &sent) const;
};

} // namespace ccp
