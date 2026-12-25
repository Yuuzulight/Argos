#pragma once
#include <vector>

namespace argos {

struct Bounds { int left, top, right, bottom; };
struct Position { int x, y; };

// All inputs are virtual desktop pixels. Only the magnetic radius is in DIPs.
Position SnapPosition(Bounds proposed, Bounds work, const std::vector<Bounds>& siblings,
                      unsigned dpi, bool shift);

}
