#pragma once

// The Cherry keyboards this app knows about. The list (PIDs, names, which ones have been tested) is taken from
// cherryrgb-rs, docs/COMPATIBILITY.md, MIT licensed, see THIRD_PARTY_NOTICES.md; the 00c4 is also verified by us.
// Data only: no I/O.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ccp {

enum class ModelStatus {
    Verified,    // somebody has used it with the protocol this app speaks (upstream tested it, or we did)
    Probable,    // an RGB board of the same family that nobody has tested yet: allowed, with a notice
    NotImplemented, // speaks a protocol this app does not implement YET; contributions welcome (docs/ADDING-A-MODEL.md)
    Unsupported,    // nothing to drive (no RGB backlight, not a keyboard)
};

// The wire protocol of a model. Only Standard is implemented. A model of another protocol can be added by
// implementing a KeyboardBackend for it; nothing in the design prevents that.
enum class Protocol {
    Standard,        // 64-byte reports with a checksum, settings stored in the keyboard (the 00c4 and its relatives)
    LegacyStreaming, // MX BOARD 6.0 RGB: complete LED frames must be streamed continuously
    None,            // no lighting protocol (boards without RGB, mice)
};
constexpr bool isImplemented(Protocol p) { return p == Protocol::Standard; }

enum class LayoutHint { Unknown, Full, Tkl };

struct ModelInfo {
    std::uint16_t pid;
    std::uint16_t servicePid; // the PID the board shows in service/bootloader mode, or 0 (never written to)
    const char *name;
    ModelStatus status;
    Protocol protocol;
    LayoutHint layout;
    std::uint8_t interfaceNumber; // hidraw interface carrying the control channel (verified for the 00c4; assumed 1)
    const char *note;             // why a model is unsupported, or what is unverified; "" otherwise
    bool custom = false;          // comes from (or was changed by) a model file of the user
};

constexpr std::uint16_t kCherryVendorId = 0x046a;

const std::vector<ModelInfo> &knownModels(); // built-in rows, then the user's additions
const ModelInfo *findModel(std::uint16_t pid); // nullptr when not listed (including service-mode PIDs)
bool isServiceModePid(std::uint16_t pid);      // a listed board in service/bootloader mode: never write to it
// Supported = something this app can drive: verified or probable, and a protocol with a backend.
inline bool isSupported(const ModelInfo &m) {
    return (m.status == ModelStatus::Verified || m.status == ModelStatus::Probable) && isImplemented(m.protocol);
}

// Why this app must not write lighting to the device with this product id, or nullopt when it may. Covers boards in
// service/bootloader mode, unlisted devices and unsupported models. Reading the key table is not gated by this.
std::optional<std::string> writeBlockReason(std::uint16_t pid);

// true when per-key pictures for this model must be confirmed by the user once: a supported model that this app has
// not been verified on. Unsupported and unlisted devices are refused outright, so there is nothing to confirm.
bool needsConfirmation(std::uint16_t pid);

const char *statusText(ModelStatus status);

// How a device is presented to the user.
struct DeviceDescription {
    std::string name;   // the model name, or "Unlisted Cherry device 046a:xxxx" / "Cherry keyboard in service mode ..."
    std::string status; // "verified", "not verified", "not implemented" or "unsupported"
    std::string note;   // the reason or the notice; empty for verified models
};
DeviceDescription describeDevice(std::uint16_t pid); // "verified", "not verified", "unsupported"

// ---- the user's model files ---------------------------------------------------------------------------------
// A model file can only describe a board that speaks the standard protocol: PID, name and a layout hint. It can never
// carry a packet, mark a model verified, make a service-mode PID writable or touch the legacy streaming board.
struct CustomModelSpec {
    int pid;            // validated here: 1..0xFFFE
    std::string name;   // 1..64 characters, no control characters
    std::string layout; // "full", "tkl" or "" / "unknown"
};
// Replaces the previously set custom models. Returns one message per rejected entry; the others are accepted.
// Not thread safe: call it before the keyboard thread starts (the app does, at startup).
std::vector<std::string> setCustomModels(const std::vector<CustomModelSpec> &specs);
void clearCustomModels();

// The udev rule that gives the logged-in user access to the control interface of every supported model, and
// nothing else. packaging/udev/70-cherry-rgb.rules is exactly this text (`make udev-rule` regenerates it).
std::string generateUdevRule();

} // namespace ccp
