#include "backend/FakeBackend.h"

#include <algorithm>

namespace ccp {

Status FakeBackend::open() {
    if (m_open) return Status::success();
    if (!m_present)
        return Status::failure(ErrorCode::DeviceNotFound, "fake: no keyboard present");
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_available.empty()) {
            const DeviceInfo *chosen = nullptr;
            for (const DeviceInfo &d : m_available)
                if (m_selectedPort.empty() || d.port == m_selectedPort) { chosen = &d; break; }
            if (!chosen) return Status::failure(ErrorCode::DeviceNotFound, "fake: the selected keyboard is not connected");
            m_device = *chosen;
        } else if (!m_selectedPort.empty() && m_device.port != m_selectedPort) {
            return Status::failure(ErrorCode::DeviceNotFound, "fake: the selected keyboard is not connected");
        }
    }
    m_open = true;
    return Status::success();
}

void FakeBackend::close() { m_open = false; }

// Shared by both write paths: not-open check plus one-shot failure injection.
Status FakeBackend::checkWritable() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_open) return Status::failure(ErrorCode::NotConnected, "fake: not open");

    if (m_nextApplyFailure) {
        const ErrorCode code = *m_nextApplyFailure;
        m_nextApplyFailure.reset();
        return Status::failure(code, "fake: injected failure");
    }
    return Status::success();
}

Status FakeBackend::applyEffect(const proto::Effect &effect) {
    if (effect.mode == proto::Mode::Custom)
        return Status::failure(ErrorCode::InvalidArgument, "fake: Custom needs applyFrame");
    if (Status s = checkWritable(); !s.ok()) return s;
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_failEffects) {
        return Status::failure(ErrorCode::IoError, "fake: injected effect failure");
    }
    if (m_mismatchUnlessLoose && !m_looseEcho)
        return Status::failure(ErrorCode::ProtocolError, "fake: the echo differs from what was sent");
    m_applied.push_back(effect);
    return Status::success();
}

Status FakeBackend::applyFrame(const proto::Frame &frame, proto::Brightness brightness) {
    if (Status s = checkWritable(); !s.ok()) return s;
    std::function<void(FakeBackend &)> hook;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_mismatchUnlessLoose && !m_looseEcho)
            return Status::failure(ErrorCode::ProtocolError, "fake: the echo differs from what was sent");
        if (m_frameFailures > 0) {
            --m_frameFailures;
            hook = m_onFrameFailure;
        } else {
            m_frames.push_back({frame, brightness});
            return Status::success();
        }
    }
    if (hook) hook(*this); // outside the lock: the hook may call the setters
    return Status::failure(ErrorCode::PartialFrame, "fake: injected failure in the data chunks");
}

Status FakeBackend::readKeyTable(KeyTable &out) {
    if (Status s = checkWritable(); !s.ok()) return s;
    std::lock_guard<std::mutex> lock(m_mutex);
    ++m_tableReadCount;
    if (!m_tableReads.empty()) {
        const auto &read = m_tableReads[std::min<std::size_t>(static_cast<std::size_t>(m_tableReadCount) - 1, m_tableReads.size() - 1)];
        if (!read) return Status::failure(ErrorCode::ProtocolError, "fake: injected key table failure");
        out = *read;
        return Status::success();
    }
    if (!m_keyTable) return Status::failure(ErrorCode::Unsupported, "fake: no key table configured");
    out = *m_keyTable;
    return Status::success();
}

} // namespace ccp
