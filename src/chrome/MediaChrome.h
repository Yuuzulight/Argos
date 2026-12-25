#pragma once
#include "Chrome.h"

namespace argos::chrome {
// Schedule ticks only while needsFrame() is true. Pass active time only.
class MediaChrome {
    double phase = 0;
    bool running = false;
    std::array<double,5> bars{6,6,6,6,6};
public:
    static constexpr float diameter = 18;
    static constexpr float clipRadius = diameter/2;
    void playback(bool playing, Motion motion = {}) {
        running = playing && motion.enabled();
    }
    bool needsFrame() const { return running; }
    double degrees() const { return phase*360/12000; }
    const auto& heights() const { return bars; }
    void tick(double deltaMs) {
        if (!running || deltaMs <= 0) return;
        phase = std::fmod(phase+deltaMs, 12000.);
        for (unsigned i = 0; i < bars.size(); ++i)
            bars[i] = 6+4*std::sin(phase*(15+i)*6.283185307179586/12000);
    }
};
}
