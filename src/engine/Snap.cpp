#include "engine/Snap.h"
#include <cstdlib>

using namespace argos;

namespace {
struct Axis {
    int radius;
    int delta = 0;
    bool found = false;

    // Keep the first candidate on ties, prioritizing the work area.
    void Consider(int distance) {
        if (std::abs(distance) <= radius && (!found || std::abs(distance) < std::abs(delta))) {
            delta = distance;
            found = true;
        }
    }

    void Align(int start, int end, int nearEdge, int farEdge) {
        Consider(nearEdge - end);
        Consider(farEdge - start);
        Consider(nearEdge - start);
        Consider(farEdge - end);
    }
};
}

Position argos::SnapPosition(Bounds p, Bounds work, const std::vector<Bounds>& siblings,
                             unsigned dpi, bool shift) {
    if (shift) return { p.left, p.top };
    int radius = static_cast<int>((10 * dpi + 48) / 96);
    Axis x{ radius }, y{ radius };
    x.Consider(work.left - p.left);
    x.Consider(work.right - p.right);
    y.Consider(work.top - p.top);
    y.Consider(work.bottom - p.bottom);
    for (auto s : siblings) {
        // A nearby corner can catch both axes. Distant rows cannot pull
        // a widget sideways just because their X coordinates match.
        if (s.bottom + radius >= p.top && s.top <= p.bottom + radius)
            x.Align(p.left, p.right, s.left, s.right);
        if (s.right + radius >= p.left && s.left <= p.right + radius)
            y.Align(p.top, p.bottom, s.top, s.bottom);
    }
    return { p.left + x.delta, p.top + y.delta };
}
