#pragma once
#include <array>
#include <cmath>

namespace argos::chrome {
struct Motion {
    bool reduced = false, gaming = false;
    bool enabled() const { return !reduced && !gaming; }
};

constexpr float innerRadius(float outer, float padding) {
    return outer > padding ? outer - padding : 0;
}

struct Point { float x, y; };
struct Arc { Point from, to; bool clockwise; };
struct Notch {
    float radius;
    std::array<Arc,4> arcs;
};

// In screen DIPs, line between successive quarter arcs and close along y=0.
// Width excludes the two outward flares. Zero radius yields square corners.
constexpr Notch notch(float left, float width, float radius) {
    float right = left + (width > 0 ? width : 0);
    float limit = width < 30 ? width/2 : 15;
    float r = radius < limit ? radius : limit;
    if (r < 0) r = 0;
    return {r, {{
        {{left-r,0}, {left,r}, true},
        {{left,30-r}, {left+r,30}, false},
        {{right-r,30}, {right,30-r}, false},
        {{right,r}, {right+r,0}, true}
    }}};
}

enum class Mode { Dots, Kanji };
struct Pill { double width, emphasis; wchar_t label; };

class Workspaces {
    std::array<double,10> start{1}, current{1};
    unsigned target = 0;
    double elapsed = 200;
public:
    bool needsFrame() const { return elapsed < 200; }
    void update(unsigned selected, double deltaMs, Motion motion = {}) {
        if (selected < current.size() && selected != target) {
            target = selected;
            start = current;
            elapsed = 0;
        }
        if (!needsFrame()) return;
        elapsed += deltaMs > 0 ? deltaMs : 0;
        if (!motion.enabled() || elapsed >= 200) {
            elapsed = 200;
            current.fill(0);
            current[target] = 1;
            return;
        }
        // Critically damped unit step normalized to finish at 200 ms.
        double t = elapsed * .04;
        double f = (1-(1+t)*std::exp(-t))/(1-9*std::exp(-8.));
        for (unsigned i = 0; i < current.size(); ++i)
            current[i] = start[i] + ((i == target ? 1. : 0.)-start[i])*f;
    }
    Pill pill(unsigned i, Mode mode = Mode::Dots) const {
        constexpr wchar_t labels[] = L"\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e5d\u5341";
        double value = current.at(i);
        if (mode == Mode::Kanji) return {24, value, labels[i]};
        return {7+17*value, value, 0};
    }
};
}
