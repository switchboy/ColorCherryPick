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

Status FakeBackend::applyStatic(Rgb color, proto::Brightness brightness) {
    if (!m_open) return Status::failure(ErrorCode::NotConnected, "fake: not open");

    if (m_nextApplyFailure) {
        const ErrorCode code = *m_nextApplyFailure;
        m_nextApplyFailure.reset();
        if (code == ErrorCode::IoError || code == ErrorCode::Timeout) m_open = false;
        return Status::failure(code, "fake: injected failure");
    }

    m_applied.push_back({color, brightness});
    return Status::success();
}

} // namespace ccp
