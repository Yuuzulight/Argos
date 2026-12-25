#pragma once

namespace argos {

struct PixelSize { int width, height; };

struct DipSize {
    int width, height;

    // Round outward so a fractional final pixel never clips a meter.
    constexpr PixelSize AtDpi(unsigned dpi) const {
        return { static_cast<int>((width * 1LL * dpi + 95) / 96),
                 static_cast<int>((height * 1LL * dpi + 95) / 96) };
    }
};

inline constexpr DipSize kSkinCanvas{ 260, 140 };

}
