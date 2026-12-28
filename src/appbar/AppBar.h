#pragma once
#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <functional>
namespace argos {
// The primary monitor always contains the virtual desktop origin. The old
// HWND can still be on a connected secondary display after reassignment.
template <class Lookup> HMONITOR PrimaryMonitor(Lookup lookup) {
    return lookup(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
}
struct Geometry {
    int side, margin, height, padding, gap;
    int reservation() const { return height + 2 * margin; }
    float radius() const { return height / 2.f; }
};
inline Geometry Layout(double scale, double measuredLinePx) {
    auto px = [scale](int n) { return int(std::round(n * scale)); };
    return {px(12), px(8), (std::max)(px(40), int(std::ceil(measuredLinePx + 16 * scale))), px(12),
            px(8)};
}
enum class Layer { DesktopBottom, Normal, AlwaysOnTop };
using Shell = std::function<UINT_PTR(DWORD, APPBARDATA *)>;
using Place = std::function<bool(HWND, Layer, RECT)>;
class AppBar {
    APPBARDATA data{sizeof(APPBARDATA)};
    Shell shell;
    Place place;
    bool registered = false, busy = false, fullscreen = false;
    HMONITOR reservedMonitor{};
    Layer current = Layer::Normal;

  public:
    static constexpr UINT callback = WM_APP + 123;
    explicit AppBar(
        HWND hwnd, Shell send = SHAppBarMessage,
        Place move =
            [](HWND h, Layer l, RECT r) {
                return SetWindowPos(h,
                                    l == Layer::DesktopBottom ? HWND_BOTTOM
                                    : l == Layer::Normal      ? HWND_NOTOPMOST
                                                              : HWND_TOPMOST,
                                    r.left, r.top, r.right - r.left, r.bottom - r.top,
                                    SWP_NOACTIVATE) != FALSE;
            })
        : shell(send), place(move) {
        data.hWnd = hwnd;
        data.uCallbackMessage = callback;
        data.uEdge = ABE_TOP;
    }
    AppBar(const AppBar &) = delete;
    AppBar &operator=(const AppBar &) = delete;
    ~AppBar() { remove(); }
    void remove() {
        fullscreen = false;
        if (registered) {
            registered = false;
            shell(ABM_REMOVE, &data);
        }
    }
    void explorerRestarted() {
        registered = false;
        fullscreen = false;
    }
    bool fullscreenApp() const { return fullscreen; }
    bool setFullscreen(bool active) {
        if (fullscreen == active)
            return false;
        fullscreen = active;
        return true;
    }
    Layer layer() const { return current; }
    bool reserve(RECT monitor, int height, Layer layer, HMONITOR target = nullptr) {
        if (busy || height <= 0 || monitor.bottom - monitor.top < height)
            return false;
        busy = true;
        struct Reset {
            bool &flag;
            ~Reset() { flag = false; }
        } reset{busy};
        const bool existing = registered;
        RECT previous = data.rc;
        if (!registered)
            registered = shell(ABM_NEW, &data) != 0;
        if (!registered)
            return false;
        data.rc = monitor;
        data.rc.bottom = data.rc.top + height;
        if (shell(ABM_QUERYPOS, &data)) {
            data.rc.bottom = data.rc.top + height;
            // Re-query notifications but avoid generating a second position notification
            // for a reservation that is already in effect.
            if (existing && target == reservedMonitor && layer == current &&
                previous.left == data.rc.left && previous.top == data.rc.top &&
                previous.right == data.rc.right && previous.bottom == data.rc.bottom)
                return true;
            if (data.rc.bottom <= monitor.bottom && shell(ABM_SETPOS, &data) &&
                place(data.hWnd, layer, data.rc)) {
                reservedMonitor = target;
                current = layer;
                return true;
            }
        }
        remove();
        return false;
    }
};
} // namespace argos
