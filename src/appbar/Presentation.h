#pragma once
#include "AppBar.h"
#include "chrome/MediaChrome.h"
#include <vector>
#include <string>

namespace argos {
enum class Indicators { Numbers, Dots, Kanji };
struct Presentation {
    bool sculpted = false;
    Indicators mode = Indicators::Numbers;
    chrome::Motion motion;
    chrome::Workspaces spaces;
    chrome::MediaChrome vinyl;
    unsigned active = 0;
    void configure(const std::wstring &flags) {
        sculpted = flags.find(L"--notch") != flags.npos;
        mode = flags.find(L"--kanji") != flags.npos ? Indicators::Kanji :
               flags.find(L"--dots") != flags.npos ? Indicators::Dots : Indicators::Numbers;
    }
    Geometry layout(float scale, float line) const {
        auto g = Layout(scale, line);
        if (sculpted) {
            g.margin = 0;
            g.height = int(std::round(scale * 30));
        }
        return g;
    }
    void update(unsigned index, bool playing, chrome::Motion gate) {
        motion = gate;
        active = index;
        spaces.update(active, 0, motion);
        vinyl.playback(playing, motion);
    }
    bool animating() const {
        return vinyl.needsFrame() || (mode != Indicators::Numbers && spaces.needsFrame());
    }
    void frame(double ms) {
        spaces.update(active, ms, motion);
        vinyl.tick(ms);
    }
    chrome::Pill indicator(unsigned i) const {
        return spaces.pill(i, mode == Indicators::Kanji ? chrome::Mode::Kanji : chrome::Mode::Dots);
    }
};
// Sample quarter circles for the Win32 clipping region, including the two outward flares.
inline std::vector<POINT> outline(float left, float width, float scale) {
    auto path = chrome::notch(left, width, 10);
    std::vector<POINT> points;
    for (auto &arc : path.arcs) {
        bool horizontal = arc.clockwise == (arc.from.y < arc.to.y);
        for (int i = 0; i <= 16; ++i) {
            double angle = i * 1.5707963267948966 / 16;
            double a = std::sin(angle), b = 1 - std::cos(angle);
            auto px = [&](float start, float end, double t) { return std::lround((start + (end-start)*t)*scale); };
            points.push_back({px(arc.from.x, arc.to.x, horizontal ? a : b),
                              px(arc.from.y, arc.to.y, horizontal ? b : a)});
        }
    }
    return points;
}
}
