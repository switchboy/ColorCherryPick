#pragma once

#include <atomic>
#include <optional>
#include <vector>

#include "backend/KeyboardBackend.h"

namespace ccp {

// In-memory backend for tests and for running the app without hardware.
class FakeBackend : public KeyboardBackend {
public:
    struct AppliedFrame {
        proto::Frame frame;
        proto::Brightness brightness;
    };

    Status open() override;
    void close() override;
    bool isOpen() const override { return m_open; }
    std::optional<DeviceInfo> device() const override { return m_open ? std::optional<DeviceInfo>(m_device) : std::nullopt; }
    Status applyEffect(const proto::Effect &effect) override;
    Status applyFrame(const proto::Frame &frame, proto::Brightness brightness) override;
    Status readKeyTable(KeyTable &out) override;

    // Test controls.
    void setDevicePresent(bool present) { m_present = present; }
    void setKeyTable(const KeyTable &table) { m_keyTable = table; }
    void setDevice(DeviceInfo device) { m_device = device; } // an unconfigured fake is a 046a:00c4
    void failNextApply(ErrorCode code) { m_nextApplyFailure = code; }
    const std::vector<proto::Effect> &applied() const { return m_applied; }
    const std::vector<AppliedFrame> &frames() const { return m_frames; }

private:
    bool m_open = false;
    std::atomic<bool> m_present{true}; // tests flip it from another thread
    std::optional<ErrorCode> m_nextApplyFailure;
    Status checkWritable();
    DeviceInfo m_device{0x046a, 0x00c4};
    std::optional<KeyTable> m_keyTable;
    std::vector<proto::Effect> m_applied;
    std::vector<AppliedFrame> m_frames;
};

} // namespace ccp
