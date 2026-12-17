#pragma once

#include <atomic>
#include <optional>
#include <vector>

#include "backend/KeyboardBackend.h"

namespace ccp {

// In-memory backend for tests and for running the app without hardware.
class FakeBackend : public KeyboardBackend {
public:
    struct Applied {
        Rgb color;
        proto::Brightness brightness;
    };

    Status open() override;
    void close() override;
    bool isOpen() const override { return m_open; }
    Status applyStatic(Rgb color, proto::Brightness brightness) override;

    // Test controls.
    void setDevicePresent(bool present) { m_present = present; }
    void failNextApply(ErrorCode code) { m_nextApplyFailure = code; }
    const std::vector<Applied> &applied() const { return m_applied; }

private:
    bool m_open = false;
    std::atomic<bool> m_present{true}; // tests flip it from another thread
    std::optional<ErrorCode> m_nextApplyFailure;
    std::vector<Applied> m_applied;
};

} // namespace ccp
