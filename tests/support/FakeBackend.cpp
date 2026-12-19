#include "tests/support/FakeBackend.h"

#include <algorithm>

namespace ccp {

using fake::Op;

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

namespace {
bool matches(Op rule, Op call) {
    if (rule == Op::Any) return true;
    if (rule == Op::Write) return call == Op::ApplyEffect || call == Op::ApplyFrame;
    return rule == call;
}
} // namespace

std::optional<Status> FakeBackend::scripted(Op op, std::function<void(FakeBackend &)> &then, std::optional<KeyTable> *answer) {
    // Every group a rule can name is counted, so "the 2nd write" and "the 3rd frame" both mean what they say.
    ++m_calls[Op::Any];
    if (op == Op::ApplyEffect || op == Op::ApplyFrame) ++m_calls[Op::Write];
    ++m_calls[op];
    for (const fake::Rule &r : m_rules) {
        if (!matches(r.op, op)) continue;
        const int n = m_calls[r.op];
        if (n < r.fromCall || n > r.toCall) continue;
        if (r.onlyWhileStrict && m_looseEcho) continue;
        if (r.failWith != ErrorCode::Ok) {
            then = r.then;
            return Status::failure(r.failWith, "fake: scripted failure");
        }
        if (!r.answers.empty() && answer) {
            const auto &read = r.answers[std::min<std::size_t>(static_cast<std::size_t>(n) - 1, r.answers.size() - 1)];
            if (!read) return Status::failure(ErrorCode::ProtocolError, "fake: scripted key table failure");
            *answer = read;
            return std::nullopt;
        }
    }
    return std::nullopt;
}

Status FakeBackend::applyEffect(const proto::Effect &effect) {
    if (effect.mode == proto::Mode::Custom)
        return Status::failure(ErrorCode::InvalidArgument, "fake: Custom needs applyFrame");
    std::function<void(FakeBackend &)> then;
    std::optional<Status> failure;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_open) return Status::failure(ErrorCode::NotConnected, "fake: not open");
        failure = scripted(Op::ApplyEffect, then, nullptr);
        if (!failure) {
            m_applied.push_back(effect);
            return Status::success();
        }
    }
    if (then) then(*this); // outside the lock: the hook may call the setters
    return *failure;
}

Status FakeBackend::applyFrame(const proto::Frame &frame, proto::Brightness brightness) {
    std::function<void(FakeBackend &)> then;
    std::optional<Status> failure;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_open) return Status::failure(ErrorCode::NotConnected, "fake: not open");
        failure = scripted(Op::ApplyFrame, then, nullptr);
        if (!failure) {
            m_frames.push_back({frame, brightness});
            return Status::success();
        }
    }
    if (then) then(*this);
    return *failure;
}

Status FakeBackend::readKeyTable(KeyTable &out) {
    std::function<void(FakeBackend &)> then;
    std::optional<Status> failure;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_open) return Status::failure(ErrorCode::NotConnected, "fake: not open");
        ++m_tableReadCount;
        std::optional<KeyTable> answer;
        failure = scripted(Op::ReadKeyTable, then, &answer);
        if (!failure) {
            if (answer) {
                out = *answer;
                return Status::success();
            }
            if (!m_keyTable) return Status::failure(ErrorCode::Unsupported, "fake: no key table configured");
            out = *m_keyTable;
            return Status::success();
        }
    }
    if (then) then(*this);
    return *failure;
}

} // namespace ccp
