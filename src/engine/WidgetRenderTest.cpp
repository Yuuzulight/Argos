#include "engine/WidgetRender.h"
#include <cassert>

using namespace argos;

int main() {
    assert(!RequestHardware(L"", false));
    assert(!RequestHardware(L"gpu!", false));
    assert(!RequestHardware(L"software", false));
    assert(!RequestHardware(L"gpu", true));
    assert(RequestHardware(L"gpu", false));

    const unsigned char src[] = {0, 0, 0, 0, 42, 42, 16, 32, 64, 128, 42, 42};
    unsigned char dib[8]{};
    assert(!CopyRows(dib, src, 3, 4, 2));
    assert(CopyRows(dib, src, 6, 4, 2));
    assert(!std::memcmp(dib, src, 4) && !std::memcmp(dib + 4, src + 6, 4));

    for (bool gpu : {false, true}) {
        for (bool success : {false, true}) {
            bool active = gpu;
            int attempts = 0;
            auto draw = [&] { ++attempts; return !active && success; };
            auto disable = [&] { assert(active); active = false; };
            assert(PresentWidget(gpu, draw, disable) == success);
            assert(!active && attempts == (gpu ? 2 : 1));
        }
    }
    assert(PresentWidget(true, [] { return true; }, [] { assert(false); }));
}
