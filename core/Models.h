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
    Unsupported, // not driven by this app (different protocol, no RGB backlight, not a keyboard)
};

enum class LayoutHint { Unknown, Full, Tkl };

struct ModelInfo {
    std::uint16_t pid;
    std::uint16_t servicePid; // the PID the board shows in service/bootloader mode, or 0 (never written to)
    const char *name;
    ModelStatus status;
    LayoutHint layout;
    std::uint8_t interfaceNumber; // hidraw interface carrying the control channel (verified for the 00c4; assumed 1)
    const char *note;             // why a model is unsupported, or what is unverified; "" otherwise
};

constexpr std::uint16_t kCherryVendorId = 0x046a;

const std::vector<ModelInfo> &knownModels();
const ModelInfo *findModel(std::uint16_t pid); // nullptr when not listed (including service-mode PIDs)
bool isServiceModePid(std::uint16_t pid);      // a listed board in service/bootloader mode: never write to it
inline bool isSupported(const ModelInfo &m) { return m.status != ModelStatus::Unsupported; }

// Why this app must not write lighting to the device with this product id, or nullopt when it may. Covers boards in
// service/bootloader mode, unlisted devices and unsupported models. Reading the key table is not gated by this.
std::optional<std::string> writeBlockReason(std::uint16_t pid);

const char *statusText(ModelStatus status);

// How a device is presented to the user.
struct DeviceDescription {
    std::string name;   // the model name, or "Unlisted Cherry device 046a:xxxx" / "Cherry keyboard in service mode ..."
    std::string status; // "verified", "not verified" or "unsupported"
    std::string note;   // the reason or the notice; empty for verified models
};
DeviceDescription describeDevice(std::uint16_t pid); // "verified", "not verified", "unsupported"

// The udev rule that gives the logged-in user access to the control interface of every supported model, and
// nothing else. packaging/udev/70-cherry-rgb.rules is exactly this text (`make udev-rule` regenerates it).
std::string generateUdevRule();

} // namespace ccp
