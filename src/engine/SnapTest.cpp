#include "engine/Snap.h"
#include <cassert>

using namespace argos;

int main() {
    Bounds work{ -1000, 40, 0, 760 };
    auto check = [&](int x, int y, int expectedX, int expectedY,
                     std::vector<Bounds> others = {}, unsigned dpi = 96, bool shift = false) {
        auto result = SnapPosition({ x, y, x + 100, y + 60 }, work, others, dpi, shift);
        assert(result.x == expectedX && result.y == expectedY);
    };
    check(-990, 30, -1000, 40);
    check(-989, 51, -989, 51);
    check(-90, 710, -100, 700);
    check(-111, 689, -111, 689);
    check(-980, 60, -1000, 40, {}, 192);
    check(-979, 61, -979, 61, {}, 192);
    check(-987, 54, -1000, 54, {}, 120);
    check(-995, 45, -995, 45, {}, 96, true);

    Bounds card{ -500, 300, -350, 400 };
    check(-607, 303, -600, 300, { card });
    check(-344, 338, -350, 340, { card });
    check(-495, 235, -500, 240, { card });
    check(-453, 407, -450, 400, { card });
    check(-610, 230, -600, 240, { card });
    check(-611, 229, -611, 229, { card });
    check(-607, 600, -607, 600, { card });
    check(-607, 303, -607, 303, { card }, 192, true);
    check(-607, 303, -605, 300, { card, { -505, 300, -400, 400 } });
    check(-995, 250, -1000, 250, { { -890, 250, -700, 400 } });
}
