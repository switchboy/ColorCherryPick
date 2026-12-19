#include "core/Models.h"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <set>

namespace ccp {

namespace {

using S = ModelStatus;
using P = Protocol;

constexpr const char *kNotImplementedYet = "uses the legacy streaming protocol (the lighting must be streamed continuously), which this app does not implement yet; contributions welcome";
constexpr const char *kNoBacklight = "no backlight: nothing to control";
constexpr const char *kSingleColour = "single-colour backlight, not RGB";
constexpr const char *kCustomNote = "from a model file, not verified; same protocol family, so effects and per-key colours are allowed";
constexpr const char *kUntested = "not tested by anyone yet; same protocol family, so effects and per-key colours are allowed";

// Rows follow upstream's table order. The control interface is assumed to be interface 1 for every model (the udev
// rule says so); a board that differs simply gets no access, and the app then reports permission denied.
const std::vector<ModelInfo> kBuiltIn = {
    {0x00B8, 0, "MX BOARD 6.0 RGB (legacy)", S::NotImplemented, P::LegacyStreaming, kNotImplementedYet},
    {0x0077, 0, "MX BOARD 3.0S FL NBL", S::Unsupported, P::None, kNoBacklight},
    {0x0079, 0, "MX BOARD 3.0S FL RGB", S::Verified, P::Standard, ""},
    {0x0083, 0, "MX BOARD 3.0S FL RGB KOREAN", S::Probable, P::Standard, kUntested},
    {0x00AB, 0, "MX 1.0 FL BL", S::Unsupported, P::None, kSingleColour},
    {0x00AC, 0, "MX BOARD 1.0 TKL RGB", S::Probable, P::Standard, kUntested},
    {0x00B7, 0, "MX BOARD 8.0 TKL RGB", S::Probable, P::Standard, kUntested},
    {0x00BB, 0, "MX BOARD 10.0 FL RGB", S::Probable, P::Standard, kUntested},
    {0x00C3, 0, "G80 3000 TKL NBL", S::Unsupported, P::None, kNoBacklight},
    {0x00C4, 0, "MX BOARD 2.0S FL RGB", S::Verified, P::Standard, ""}, // verified on hardware by us
    {0x00C5, 0, "G80 3000 TKL RGB", S::Verified, P::Standard, ""},
    {0x00C7, 0, "MV BOARD 3.0 FL RGB", S::Probable, P::Standard, kUntested},
    {0x00C9, 0, "CCF MX 8.0 TKL BL", S::Unsupported, P::None, kSingleColour},
    {0x00CA, 0, "CCF MX 1.0 TKL BL", S::Unsupported, P::None, kSingleColour},
    {0x00CB, 0, "CCF MX 1.0 TKL NBL", S::Unsupported, P::None, kNoBacklight},
    {0x00CD, 0, "G80 3000 TKL NBL KOREAN", S::Unsupported, P::None, kNoBacklight},
    {0x00CE, 0, "MX BOARD 2.0S FL NBL", S::Unsupported, P::None, kNoBacklight},
    {0x00D2, 0, "MX 1.0 FL NBL", S::Unsupported, P::None, kNoBacklight},
    {0x00D3, 0, "MX 1.0 FL RGB", S::Probable, P::Standard, kUntested},
    {0x00DD, 0x00E0, "G80 3000N TKL RGB", S::Verified, P::Standard, ""},
    {0x00DE, 0x00E1, "G80 3000N FL RGB", S::Verified, P::Standard, ""},
    {0x00DF, 0x00E2, "MX BOARD 10.0N FL RGB", S::Verified, P::Standard, ""},
    {0x01A4, 0, "MC 2.1 (mouse)", S::Unsupported, P::None, "a mouse, not a keyboard", false, false},
    {0x01A6, 0, "MX BOARD 2.0S FL RGB DE", S::Probable, P::Standard, kUntested},
};

// Built-in rows with the custom layer applied. Strings of custom rows live in g_strings (stable addresses).
std::vector<ModelInfo> g_models = kBuiltIn;
std::deque<std::string> g_strings;
bool g_frozen = false;

} // namespace

const std::vector<ModelInfo> &knownModels() { return g_models; }

bool modelsFrozen() { return g_frozen; }
void freezeModels() { g_frozen = true; }

void clearCustomModels() {
    if (g_frozen) return;
    g_models = kBuiltIn;
    g_strings.clear();
}

std::vector<std::string> setCustomModels(const std::vector<CustomModelSpec> &specs) {
    if (g_frozen) return {"the model table is frozen: model files are read once, at startup"};
    clearCustomModels();
    std::vector<std::string> rejected;
    std::set<int> seen;
    for (const CustomModelSpec &spec : specs) {
        const std::string label = "model " + std::to_string(spec.pid);
        auto reject = [&](const std::string &why) { rejected.push_back(label + ": " + why); };
        if (spec.pid < 1 || spec.pid > 0xFFFE) { reject("product id out of range"); continue; }
        const auto pid = static_cast<std::uint16_t>(spec.pid);
        if (isServiceModePid(pid)) { reject("that id is a keyboard in service mode and is never written to"); continue; }
        if (spec.name.empty() || spec.name.size() > 64) { reject("name must be 1 to 64 characters"); continue; }
        if (std::any_of(spec.name.begin(), spec.name.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; })) {
            reject("name contains control characters");
            continue;
        }
        if (!seen.insert(spec.pid).second) { reject("listed twice, the first entry is used"); continue; }

        g_strings.push_back(spec.name);
        const char *name = g_strings.back().c_str();
        const auto it = std::find_if(g_models.begin(), g_models.end(), [pid](const ModelInfo &m) { return m.pid == pid; });
        if (it != g_models.end()) {
            if (!it->keyboard) { reject("that is not a keyboard (a mouse), so it can never be driven as one"); continue; }
            if (it->status == ModelStatus::NotImplemented || (it->protocol != Protocol::None && !isImplemented(it->protocol))) {
                reject("that board speaks a protocol this app does not implement");
                continue;
            }
            it->name = name;
            if (it->status == ModelStatus::Unsupported) { // the file says it does have RGB: allowed, never "verified"
                it->status = ModelStatus::Probable;
                it->protocol = Protocol::Standard;
                it->note = kCustomNote;
            }
            it->custom = true;
        } else {
            g_models.push_back({pid, 0, name, ModelStatus::Probable, Protocol::Standard, kCustomNote, true});
        }
    }
    return rejected;
}

const ModelInfo *findModel(std::uint16_t pid) {
    for (const ModelInfo &m : g_models)
        if (m.pid == pid) return &m;
    return nullptr;
}

bool isServiceModePid(std::uint16_t pid) {
    return pid != 0 && std::any_of(g_models.begin(), g_models.end(), [pid](const ModelInfo &m) { return m.servicePid == pid; });
}

std::optional<std::string> writeBlockReason(std::uint16_t pid) {
    if (isServiceModePid(pid))
        return std::string("This keyboard is in service (bootloader) mode. Unplug it and plug it in again; nothing is written to it.");
    const ModelInfo *m = findModel(pid);
    if (!m) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%04x:%04x", kCherryVendorId, pid);
        return std::string("Unlisted Cherry device ") + buf + ": this model is not supported.";
    }
    if (isSupported(*m)) return std::nullopt;
    if (m->status == ModelStatus::Unsupported)
        return std::string(m->name) + " is not supported: " + m->note + ".";
    // NotImplemented, or any status whose protocol has no backend: never write our packets to it.
    return std::string(m->name) + " is not implemented yet: " + (*m->note ? m->note : "its protocol has no backend") + ".";
}

bool needsConfirmation(std::uint16_t pid) {
    const ModelInfo *m = findModel(pid);
    return m && isSupported(*m) && m->status != ModelStatus::Verified;
}

const char *statusText(ModelStatus status) {
    switch (status) {
    case ModelStatus::Verified: return "verified";
    case ModelStatus::Probable: return "not verified";
    case ModelStatus::NotImplemented: return "not implemented";
    case ModelStatus::Unsupported: return "unsupported";
    }
    return "";
}

DeviceDescription describeDevice(std::uint16_t pid) {
    char ids[16];
    std::snprintf(ids, sizeof(ids), "%04x:%04x", kCherryVendorId, pid);
    if (isServiceModePid(pid))
        return {std::string("Cherry keyboard in service mode (") + ids + ")", "unsupported",
                writeBlockReason(pid).value_or("")};
    const ModelInfo *m = findModel(pid);
    if (!m) return {std::string("Unlisted Cherry device ") + ids, "unsupported", writeBlockReason(pid).value_or("")};
    return {m->custom ? std::string(m->name) + " (custom model file)" : std::string(m->name), statusText(m->status), m->note};
}

std::string generateUdevRule() {
    std::string pids;
    for (const ModelInfo &m : g_models) {
        if (!isSupported(m)) continue;
        char buf[8];
        std::snprintf(buf, sizeof(buf), "%04x", m.pid);
        if (!pids.empty()) pids += '|';
        pids += buf;
    }
    return std::string(
               "# GENERATED from core/Models.cpp by `make udev-rule`. Do not edit by hand; a test compares this file\n"
               "# with the model table.\n"
               "#\n"
               "# ColorCherryPick: let the logged-in user (uaccess) talk to the lighting interface of the supported\n"
               "# Cherry keyboards (docs/history/MULTI-MODEL-PROPOSAL.md).\n"
               "#\n"
               "# Scope, deliberately narrow:\n"
               "#   - only the models of the table that the app supports (verified or probable), not boards without\n"
               "#     RGB, the legacy streaming board, mice, or any board in service/bootloader mode;\n"
               "#   - one interface: interface 1, the vendor control interface. Interface 0 (the boot keyboard node, the\n"
               "#     keystrokes) and raw USB access are NOT opened up;\n"
               "#   - hidraw only.\n"
               "# Note: interface 1 also carries some keyboard related reports (media keys and similar). The app ignores\n"
               "# everything that is not on its own channel (report id 0x04), but any program of your session can read\n"
               "# what this rule makes readable.\n"
               "#\n"
               "# The ENV{ID_*} values are set by systemd's 60-persistent-hidraw.rules. Do not replace them with\n"
               "# ATTRS{idVendor}/ATTRS{bInterfaceNumber}: udev requires all ATTRS keys in one rule to match the same\n"
               "# parent device, and these two live on different parents, so such a rule never matches.\n"
               "#\n"
               "# The file must sort BEFORE 73-seat-late.rules, which turns the uaccess tag into an ACL.\n") +
           "SUBSYSTEM==\"hidraw\", ENV{ID_VENDOR_ID}==\"046a\", ENV{ID_MODEL_ID}==\"" + pids +
           "\", ENV{ID_USB_INTERFACE_NUM}==\"01\", TAG+=\"uaccess\"\n";
}

} // namespace ccp
