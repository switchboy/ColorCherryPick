#pragma once

#include <atomic>
#include <functional>
#include <mutex>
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

    std::vector<DeviceInfo> availableDevices() const override {
        std::lock_guard<std::mutex> l(m_mutex);
        return m_available.empty() ? std::vector<DeviceInfo>{m_device} : m_available;
    }
    void setLooseEcho(bool loose) override { std::lock_guard<std::mutex> l(m_mutex); m_looseEcho = loose; }
    // A keyboard whose echo is not byte for byte what was sent: every write fails with ProtocolError unless loose echo is on.
    void setMismatchUnlessLoose(bool on) { std::lock_guard<std::mutex> l(m_mutex); m_mismatchUnlessLoose = on; }
    void selectDevice(const std::string &port) override { std::lock_guard<std::mutex> l(m_mutex); m_selectedPort = port; }
    // Several keyboards: open() opens the selected one (or the first).
    void setAvailableDevices(std::vector<DeviceInfo> devices) { std::lock_guard<std::mutex> l(m_mutex); m_available = std::move(devices); }
    Status open() override;
    void close() override;
    bool isOpen() const override { return m_open; }
    std::optional<DeviceInfo> device() const override {
        std::lock_guard<std::mutex> lock(m_mutex);
        return (m_open && m_deviceKnown) ? std::optional<DeviceInfo>(m_device) : std::nullopt;
    }
    Status applyEffect(const proto::Effect &effect) override;
    Status applyFrame(const proto::Frame &frame, proto::Brightness brightness) override;
    Status readKeyTable(KeyTable &out) override;

    void setDevicePresent(bool present) { m_present = present; }
    // Test controls. The test thread calls them while the controller's worker thread uses the fake, so all shared
    // state sits behind one mutex and the recorders are returned by value.
    void setKeyTable(const KeyTable &table) { std::lock_guard<std::mutex> l(m_mutex); m_keyTable = table; }
    // Successive reads of the key table answer with these, one each (the last one repeats); nullopt means that read fails.
    void setKeyTableSequence(std::vector<std::optional<KeyTable>> reads) {
        std::lock_guard<std::mutex> l(m_mutex);
        m_tableReads = std::move(reads);
        m_tableReadCount = 0;
    }
    int keyTableReads() const { std::lock_guard<std::mutex> l(m_mutex); return m_tableReadCount; }
    void setDevice(DeviceInfo device) { std::lock_guard<std::mutex> l(m_mutex); m_device = device; } // default 046a:00c4
    void setDeviceKnown(bool known) { std::lock_guard<std::mutex> l(m_mutex); m_deviceKnown = known; } // false: device() has no answer
    // The next n applyFrame calls fail half way (ErrorCode::PartialFrame, nothing is recorded).
    // `hook` runs right after each such failure, for example to unplug the keyboard or swap the model.
    void failNextFrames(int n, std::function<void(FakeBackend &)> hook = {}) {
        std::lock_guard<std::mutex> l(m_mutex);
        m_frameFailures = n;
        m_onFrameFailure = std::move(hook);
    }
    void failEffects(bool fail) { std::lock_guard<std::mutex> l(m_mutex); m_failEffects = fail; } // every applyEffect fails
    void failNextApply(ErrorCode code) { std::lock_guard<std::mutex> l(m_mutex); m_nextApplyFailure = code; }
    std::vector<proto::Effect> applied() const { std::lock_guard<std::mutex> l(m_mutex); return m_applied; }
    std::vector<AppliedFrame> frames() const { std::lock_guard<std::mutex> l(m_mutex); return m_frames; }

private:
    mutable std::mutex m_mutex; // guards everything below except m_open and m_present
    bool m_open = false;       // worker thread only
    bool m_deviceKnown = true;
    bool m_looseEcho = false;
    bool m_mismatchUnlessLoose = false;
    std::vector<DeviceInfo> m_available; // empty: just m_device
    std::string m_selectedPort;
    int m_frameFailures = 0;
    bool m_failEffects = false;
    std::function<void(FakeBackend &)> m_onFrameFailure;
    std::atomic<bool> m_present{true}; // tests flip it from another thread
    std::optional<ErrorCode> m_nextApplyFailure;
    Status checkWritable();
    DeviceInfo m_device{0x046a, 0x00c4};
    std::optional<KeyTable> m_keyTable;
    std::vector<std::optional<KeyTable>> m_tableReads;
    int m_tableReadCount = 0;
    std::vector<proto::Effect> m_applied;
    std::vector<AppliedFrame> m_frames;
};

} // namespace ccp
