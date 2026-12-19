#include "backend/FakeBackend.h"

namespace ccp {

Status FakeBackend::open() {
    if (m_open) return Status::success();
    if (!m_present)
        return Status::failure(ErrorCode::DeviceNotFound, "fake: no keyboard present");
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
        if (code == ErrorCode::IoError || code == ErrorCode::Timeout) m_open = false;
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
        m_open = false;
        return Status::failure(ErrorCode::IoError, "fake: injected effect failure");
    }
    m_applied.push_back(effect);
    return Status::success();
}

Status FakeBackend::applyFrame(const proto::Frame &frame, proto::Brightness brightness) {
    if (Status s = checkWritable(); !s.ok()) return s;
    std::function<void(FakeBackend &)> hook;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_frameFailures > 0) {
            --m_frameFailures;
            m_open = false; // like the real backend after a failure in the data chunks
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
    if (!m_keyTable) return Status::failure(ErrorCode::Unsupported, "fake: no key table configured");
    out = *m_keyTable;
    return Status::success();
}

} // namespace ccp
