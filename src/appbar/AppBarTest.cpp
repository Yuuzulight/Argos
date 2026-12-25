#define NOMINMAX
#include "AppBar.h"
#include "backdrop/Backdrop.h"
#include <cassert>
#include <vector>
#ifdef NDEBUG
#error Assertions required
#endif
using namespace argos;
static void testPrimaryReassignment() {
    auto a = reinterpret_cast<HMONITOR>(1);
    auto b = reinterpret_cast<HMONITOR>(2);
    RECT oldScreen{0, 0, 1920, 1080}, other{1920, 0, 3840, 1080};
    auto lookup = [&](POINT pt, DWORD flags) {
        assert(flags == MONITOR_DEFAULTTOPRIMARY);
        auto contains = [&](RECT r) {
            return pt.x >= r.left && pt.x < r.right && pt.y >= r.top && pt.y < r.bottom;
        };
        assert(contains(oldScreen) != contains(other));
        return contains(oldScreen) ? a : b;
    };
    int sets = 0, moves = 0;
    AppBar bar(
        nullptr,
        [&](DWORD op, APPBARDATA *) -> UINT_PTR {
            if (op == ABM_SETPOS)
                ++sets;
            return 1;
        },
        [&](HWND, Layer, RECT r) {
            assert(r.left == 0 && r.right == 1920 && r.bottom == 56);
            ++moves;
            return true;
        });
    auto arrange = [&](HMONITOR expected) {
        auto primary = PrimaryMonitor(lookup);
        assert(primary == expected);
        assert(bar.reserve(primary == a ? oldScreen : other, 56, Layer::Normal, primary));
    };
    arrange(a);
    // Both monitors stay connected. The new primary has identical bounds and DPI.
    oldScreen = {-1920, 0, 0, 1080};
    other = {0, 0, 1920, 1080};
    arrange(b);
    arrange(b);
    assert(sets == 2 && moves == 2);
}
int main() {
    testPrimaryReassignment();
    for (double scale : {1., 1.5, 2.}) {
        auto g = Layout(scale, 18 * scale);
        assert(g.side == 12 * scale && g.margin == 8 * scale && g.padding == 12 * scale &&
               g.gap == 8 * scale);
        assert(g.height == 40 * scale && g.radius() == 20 * scale && g.reservation() == 56 * scale);
        auto large = Layout(scale, 18 * scale * 2);
        assert(large.height == 52 * scale && large.reservation() == 68 * scale);
    }
    assert(Layout(1.25, 31.2).height == 52);
    std::vector<DWORD> calls;
    DWORD fail = UINT_MAX;
    int offset = 12;
    auto shell = [&](DWORD op, APPBARDATA *d) -> UINT_PTR {
        assert(d->cbSize == sizeof(*d) && d->uCallbackMessage == AppBar::callback &&
               d->uEdge == ABE_TOP);
        calls.push_back(op);
        if (op == ABM_QUERYPOS) {
            d->rc.top += offset;
            d->rc.bottom = 0;
        }
        return op != fail;
    };
    RECT monitor{-1920, -100, 0, 980};
    std::vector<Layer> layers;
    auto move = [&](HWND, Layer l, RECT r) {
        layers.push_back(l);
        assert(r.left == monitor.left && r.right == monitor.right && r.top == monitor.top + offset &&
               r.bottom - r.top == 84);
        return true;
    };
    {
        AppBar controller(nullptr, shell, move);
        for (auto l : {Layer::DesktopBottom, Layer::Normal, Layer::AlwaysOnTop}) {
            assert(controller.reserve(monitor, 84, l));
            assert(controller.layer() == l && layers.back() == l);
            offset += 5;
        }
        assert(layers.size() == 3 &&
               calls == std::vector<DWORD>({ABM_NEW, ABM_QUERYPOS, ABM_SETPOS, ABM_QUERYPOS, ABM_SETPOS,
                                            ABM_QUERYPOS, ABM_SETPOS}));
        offset -= 5;
        assert(controller.reserve(monitor, 84, Layer::AlwaysOnTop));
        assert(calls.size() == 8 && calls.back() == ABM_QUERYPOS && layers.size() == 3);
        controller.explorerRestarted();
        monitor = {0, 0, 2560, 1440};
        calls.clear();
        assert(controller.reserve(monitor, 84, Layer::Normal));
    }
    assert(calls == std::vector<DWORD>({ABM_NEW, ABM_QUERYPOS, ABM_SETPOS, ABM_REMOVE}));
    for (DWORD failure : {ABM_NEW, ABM_QUERYPOS, ABM_SETPOS}) {
        calls.clear();
        fail = failure;
        AppBar controller(nullptr, shell, move);
        assert(!controller.reserve(monitor, 84, Layer::Normal));
        controller.remove();
        assert(calls.back() == (failure == ABM_NEW ? ABM_NEW : ABM_REMOVE));
        assert(std::count(calls.begin(), calls.end(), ABM_REMOVE) == (failure == ABM_NEW ? 0 : 1));
    }
    for (auto m : {Material::Acrylic, Material::Mica, Material::None}) {
        for (bool hc : {true, false})
            for (bool supported : {true, false}) {
                std::vector<Material> applied;
                auto f = SelectFinish(m, hc, [&](Material requested) {
                    applied.push_back(requested);
                    return supported;
                });
                bool glass = !hc && supported && m != Material::None;
                assert(f.material == (glass ? m : Material::None) && f.alpha == (glass ? .97f : 1.f) &&
                       f.contrast == hc);
                assert(applied.back() == f.material);
                if (hc)
                    assert(applied.size() == 1);
                assert(Tint(f.alpha).a == f.alpha);
            }
    }
}
