#include "core/Rgb.h"

namespace ccp {

namespace {
int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
} // namespace

std::optional<Rgb> parseHexColor(std::string_view text) {
    if (!text.empty() && text.front() == '#') text.remove_prefix(1);
    if (text.size() != 6) return std::nullopt;

    int v[6];
    for (int i = 0; i < 6; ++i) {
        v[i] = hexValue(text[static_cast<std::size_t>(i)]);
        if (v[i] < 0) return std::nullopt;
    }
    return Rgb{static_cast<std::uint8_t>(v[0] * 16 + v[1]),
               static_cast<std::uint8_t>(v[2] * 16 + v[3]),
               static_cast<std::uint8_t>(v[4] * 16 + v[5])};
}

std::string toHexColor(Rgb color) {
    static const char digits[] = "0123456789abcdef";
    std::string out = "#";
    for (std::uint8_t byte : {color.r, color.g, color.b}) {
        out += digits[byte >> 4];
        out += digits[byte & 0x0f];
    }
    return out;
}

} // namespace ccp
