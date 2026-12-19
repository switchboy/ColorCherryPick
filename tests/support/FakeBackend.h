#pragma once

#include <atomic>
#include <climits>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <vector>

#include "backend/KeyboardBackend.h"

namespace ccp {

class FakeBackend;

namespace fake {

// What a scripted rule can be about. A rule counts calls per operation, starting at 1 from the moment the script was set.
enum class Op {
    Any,         // any call that can fail: applyEffect, applyFrame or readKeyTable (counted together)
    Write,       // applyEffect or applyFrame (counted together)
    ApplyEffect,
    ApplyFrame,
    ReadKeyTable,
};

// One line of the script: "calls fromCall..toCall of this operation do this". The first rule that matches a call wins.
struct Rule {
    Op op = Op::Any;
    int fromCall = 1;
    int toCall = INT_MAX;
    bool onlyWhileStrict = false;         // matches only while loose echo is off (a keyboard whose echo differs)
    ErrorCode failWith = ErrorCode::Ok;   // Ok: the rule is about answering, not failing (see `answers`)
    std::function<void(FakeBackend &)> then; // runs right after such a failure (unplug the keyboard, swap the model, ...)
    std::vector<std::optional<KeyTable>> answers; // ReadKeyTable: call n returns answers[n - 1] (the last one repeats);
                                                   // nullopt means that read fails
};

// The first `times` calls of `op` fail with `code`.
inline Rule failNext(Op op, int times, ErrorCode code, std::function<void(FakeBackend &)> then = {}) {
    Rule r;
    r.op = op;
    r.toCall = times;
    r.failWith = code;
    r.then = std::move(then);
    return r;
}
// Only call number `n` of `op` fails.
inline Rule failNth(Op op, int n, ErrorCode code) {
    Rule r;
    r.op = op;
    r.fromCall = r.toCall = n;
    r.failWith = code;
    return r;
}
// Every call of `op` fails.
inline Rule failAlways(Op op, ErrorCode code) {
    Rule r;
    r.op = op;
    r.failWith = code;
    return r;
}
// A keyboard whose echo is not byte for byte what was sent: every write fails with ProtocolError unless loose echo is on.
inline Rule failWhileStrict() {
    Rule r;
    r.op = Op::Write;
    r.onlyWhileStrict = true;
    r.failWith = ErrorCode::ProtocolError;
    return r;
}
// Successive key table reads answer these (the last one repeats); nullopt makes that read fail.
inline Rule answerReads(std::vector<std::optional<KeyTable>> tables) {
    Rule r;
    r.op = Op::ReadKeyTable;
    r.answers = std::move(tables);
    return r;
}

} // namespace fake

// In-memory backend for tests and the UI test harness. It lives with the tests (tests/support): the shipped app and library
// contain no fake. Behaviour that goes wrong is scripted: script({...}) says which call of which operation fails or answers how.
class FakeBackend : public KeyboardBackend {
public:
    struct AppliedFrame {
        proto::Frame frame;
        proto::Brightness brightness;
    };

    // ---- the KeyboardBackend interface ----
    std::vector<DeviceInfo> availableDevices() const override {
        std::lock_guard<std::mutex> l(m_mutex);
        return m_available.empty() ? std::vector<DeviceInfo>{m_device} : m_available;
    }
    void selectDevice(const std::string &port) override { std::lock_guard<std::mutex> l(m_mutex); m_selectedPort = port; }
    void setLooseEcho(bool loose) override { std::lock_guard<std::mutex> l(m_mutex); m_looseEcho = loose; }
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

    // ---- test controls. The test thread calls them while the controller's worker thread uses the fake, so shared state sits
    // ---- behind one mutex and the recorders are returned by value.
    // The script: replaces the earlier one and restarts every call counter.
    void script(std::vector<fake::Rule> rules) {
        std::lock_guard<std::mutex> l(m_mutex);
        m_rules = std::move(rules);
        m_calls.clear();
    }
    void setDevicePresent(bool present) { m_present = present; }
    void setDevice(DeviceInfo device) { std::lock_guard<std::mutex> l(m_mutex); m_device = device; } // default 046a:00c4
    void setDeviceKnown(bool known) { std::lock_guard<std::mutex> l(m_mutex); m_deviceKnown = known; } // false: device() has no answer
    // Several keyboards: open() opens the selected one (or the first).
    void setAvailableDevices(std::vector<DeviceInfo> devices) { std::lock_guard<std::mutex> l(m_mutex); m_available = std::move(devices); }
    void setKeyTable(const KeyTable &table) { std::lock_guard<std::mutex> l(m_mutex); m_keyTable = table; } // the default answer
    int keyTableReads() const { std::lock_guard<std::mutex> l(m_mutex); return m_tableReadCount; }
    std::vector<proto::Effect> applied() const { std::lock_guard<std::mutex> l(m_mutex); return m_applied; }
    std::vector<AppliedFrame> frames() const { std::lock_guard<std::mutex> l(m_mutex); return m_frames; }

private:
    // Looks the call up in the script. Returns the failure to produce, or nullopt. With the mutex held. For ReadKeyTable a
    // matching answer rule fills `answer` instead.
    std::optional<Status> scripted(fake::Op op, std::function<void(FakeBackend &)> &then, std::optional<KeyTable> *answer);

    mutable std::mutex m_mutex; // guards everything below except m_open and m_present
    bool m_open = false;        // worker thread only
    std::atomic<bool> m_present{true}; // tests flip it from another thread
    bool m_deviceKnown = true;
    bool m_looseEcho = false;
    DeviceInfo m_device{0x046a, 0x00c4};
    std::vector<DeviceInfo> m_available; // empty: just m_device
    std::string m_selectedPort;
    std::optional<KeyTable> m_keyTable;
    int m_tableReadCount = 0;
    std::vector<fake::Rule> m_rules;
    std::map<fake::Op, int> m_calls; // calls per operation since the script was set
    std::vector<proto::Effect> m_applied;
    std::vector<AppliedFrame> m_frames;
};

} // namespace ccp
