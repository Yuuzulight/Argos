#pragma once
#include <cstddef>
#include <cstdint>

namespace argos::chroma {
struct RGBA {
    std::uint8_t r, g, b, a = 255;
};
struct Palette {
    RGBA bg, surface, border, text, muted, accent, accent_soft;
    static constexpr int borderPixels = 1;
};
// Straight RGBA, row-major. Empty or transparent input uses the fallback.
Palette extract(const RGBA* pixels, std::size_t count, RGBA fallback = {100,130,180});
}
