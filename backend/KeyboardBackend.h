#pragma once

// Transport-agnostic keyboard backend. No Qt.
//
// Threading contract: calls BLOCK until the device has answered or the backend's
// timeout expires. Callers (the app) run them off the UI thread and show a busy
// indicator meanwhile. A backend instance is used from one thread at a time.

#include <string>
#include <utility>

#include "core/Protocol.h"
#include "core/Rgb.h"

namespace ccp {

enum class ErrorCode {
    Ok,
    DeviceNotFound,   // no matching keyboard present
    PermissionDenied, // present but not accessible (udev rule missing)
    NotConnected,     // operation needs open() first
    IoError,          // write/read failed; the backend is closed afterwards
    Timeout,          // device did not answer in time; the backend is closed afterwards
    ProtocolError,    // device answered, but with an invalid or unexpected report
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

    // Finds and opens the keyboard. Calling it while already open succeeds and
    // changes nothing.
    virtual Status open() = 0;

    // Releases the device. Always succeeds; safe to call when not open.
    virtual void close() = 0;

    virtual bool isOpen() const = 0;

    // Sets a static colour. Returns NotConnected if the backend is not open.
    // On IoError or Timeout the backend closes itself, so isOpen() turns false.
    virtual Status applyStatic(Rgb color, proto::Brightness brightness) = 0;
};

} // namespace ccp
