#pragma once

// Test-only conveniences for "a static colour". The app builds its effects from a proto::Effect directly; these wrappers
// existed in the production code but only tests used them, so they live here.

#include <array>

#include "backend/KeyboardBackend.h"
#include "core/Protocol.h"

namespace ccp {

inline proto::Effect staticEffect(Rgb color, proto::Brightness brightness) {
    proto::Effect e;
    e.mode = proto::Mode::Static;
    e.color = color;
    e.brightness = brightness;
    return e;
}

// Sends a static colour through any backend.
inline Status applyStatic(KeyboardBackend &backend, Rgb color, proto::Brightness brightness) {
    return backend.applyEffect(staticEffect(color, brightness));
}

namespace proto {

inline Report setStatic(Rgb color, Brightness brightness) { return setAnimation(staticEffect(color, brightness)); }

inline std::array<Report, 4> staticColorTransaction(Rgb color, Brightness brightness) {
    return effectTransaction(staticEffect(color, brightness));
}

} // namespace proto
} // namespace ccp
