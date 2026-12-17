#pragma once

#include <functional>

#include "backend/KeyboardBackend.h"

namespace ccp {

// Talks to the keyboard through the kernel's hidraw node. No third party deps.
class HidrawBackend : public KeyboardBackend {
public:
    // Opens the device and returns its fd (>= 0) on success.
    using Opener = std::function<Status(int &fd)>;

    struct Options {
        int timeoutMs = 500; // per packet, waiting for the echo
        Opener opener;       // empty: discover the real keyboard under /sys and /dev
    };

    HidrawBackend() : HidrawBackend(Options{}) {}
    explicit HidrawBackend(Options options);
    ~HidrawBackend() override;
    HidrawBackend(const HidrawBackend &) = delete;
    HidrawBackend &operator=(const HidrawBackend &) = delete;

    Status open() override;
    void close() override;
    bool isOpen() const override { return m_fd >= 0; }
    Status applyEffect(const proto::Effect &effect) override;
    Status applyFrame(const proto::Frame &frame, proto::Brightness brightness) override;

private:
    Status exchange(const proto::Report &packet);
    Status sendAll(const proto::Report *first, std::size_t count);
    void drainInput();

    Options m_options;
    int m_fd = -1;
};

} // namespace ccp
