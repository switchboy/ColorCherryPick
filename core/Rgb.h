#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ccp {

struct Rgb {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;

    friend bool operator==(const Rgb &a, const Rgb &b) {
        return a.r == b.r && a.g == b.g && a.b == b.b;
    }
};

// Parses "rrggbb" or "#rrggbb" (case insensitive). Returns nullopt on bad input.
std::optional<Rgb> parseHexColor(std::string_view text);

// Formats as lowercase "#rrggbb".
std::string toHexColor(Rgb color);

} // namespace ccp
