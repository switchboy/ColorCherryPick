#pragma once

// Transport-agnostic keyboard backend. No Qt.
//
// Threading contract: calls BLOCK until the device has answered or the backend's
// timeout expires. Callers (the app) run them off the UI thread and show a busy
// indicator meanwhile. A backend instance is used from one thread at a time.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <utility>

#include "core/KeyTable.h"
#include "core/Protocol.h"
#include "core/Rgb.h"

namespace ccp {

// THE RULE FOR FAILURES: a backend never closes itself. After any failed call (IoError, Timeout, ProtocolError,
// PartialFrame) the connection is suspect: the caller calls close() and open() again before trying anything else. The
// backend still cleans up what it must on the wire (it sends the known End packet to end a transaction it started), but it
// does not decide when the connection is over.
enum class ErrorCode {
    Ok,
    DeviceNotFound,   // no matching keyboard present
    PermissionDenied, // present but not accessible (udev rule missing)
    NotConnected,     // operation needs open() first
    IoError,          // write/read failed
    Timeout,          // device did not answer in time
    ProtocolError,    // device answered, but with an invalid or unexpected report
    InvalidArgument,  // request cannot be sent (for example Mode::Custom via applyEffect)
    Unsupported,      // this backend or device cannot do that
    PartialFrame,     // a per-key frame failed after its data had started: the keyboard may show a mix of the old and
                      // new picture (message says why)
};

// Which USB device is open. The product id is what the model table is keyed by.
struct DeviceInfo {
    DeviceInfo(std::uint16_t vendor = 0, std::uint16_t product = 0, std::string usbPort = {})
        : vendorId(vendor), productId(product), port(std::move(usbPort)) {}
    std::uint16_t vendorId;
    std::uint16_t productId;
    std::string port; // the physical USB port (for example "usb-0000:0a:00.3-2"): tells two keyboards of one model apart
};

class Status {
public:
    static Status success() { return {}; }
    static Status failure(ErrorCode code, std::string message) {
        return Status(code, std::move(message));
    }

    bool ok() const { return m_code == ErrorCode::Ok; }
    explicit operator bool() const { return ok(); }
    ErrorCode code() const { return m_code; }
    const std::string &message() const { return m_message; }

private:
    Status() = default;
    Status(ErrorCode code, std::string message) : m_code(code), m_message(std::move(message)) {}

    ErrorCode m_code = ErrorCode::Ok;
    std::string m_message;
};

class KeyboardBackend {
public:
    virtual ~KeyboardBackend() = default;

    // Every keyboard this backend could open right now (read-only discovery; opens nothing, sends nothing).
    virtual std::vector<DeviceInfo> availableDevices() const = 0;

    // Chooses which keyboard open() opens, by its port; "" means the first one found. A chosen keyboard that is not connected
    // makes open() fail with DeviceNotFound: it is NEVER replaced by another keyboard. Takes effect at the next open().
    virtual void selectDevice(const std::string &port) = 0;

    // How strictly the keyboard's answer to each WRITTEN packet is checked. Strict (the default): the echo must equal the packet
    // byte for byte. Loose: the echo must be a full report on our channel with the same command byte; any other byte may differ.
    // Loose cannot tell whether the keyboard really understood, so it is only ever switched on by the user's explicit choice.
    // It concerns writes only: replies to read queries (the key table) are always checked strictly.
    virtual void setLooseEcho(bool loose) = 0;

    // Finds and opens the keyboard. Calling it while already open succeeds and
    // changes nothing.
    virtual Status open() = 0;

    // Releases the device. Always succeeds; safe to call when not open. The one way a connection ends (besides destruction).
    virtual void close() = 0;

    virtual bool isOpen() const = 0;

    // The device that is open, if the backend knows (nullopt when closed or when it cannot tell).
    virtual std::optional<DeviceInfo> device() const = 0;

    // Sets a firmware mode (static, wave, ripples, ...). Mode::Custom is rejected
    // with InvalidArgument; use applyFrame. Returns NotConnected if not open. After a failure see "THE RULE FOR FAILURES".
    virtual Status applyEffect(const proto::Effect &effect) = 0;

    // Sets one colour per key. WRITES KEYBOARD MEMORY: call once per user action,
    // never at animation rate. Same error behaviour as applyEffect. If it fails part way through the data chunks the
    // keyboard may hold a mix of the old and the new picture: the result is ErrorCode::PartialFrame. The caller
    // decides what to do (the app closes, writes the picture again up to three times, and then switches the lights off).
    virtual Status applyFrame(const proto::Frame &frame, proto::Brightness brightness) = 0;

    // READ-ONLY. Asks the keyboard for its own key table (which key belongs to which lighting slot) with the
    // vendor tool's "fetch device info" queries. Writes no colour data and changes no settings.
    virtual Status readKeyTable(KeyTable &out) = 0;
};

} // namespace ccp
