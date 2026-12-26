#pragma once
#include <windows.h>

namespace argos {
// Both transient windows belong to the same UI thread. Defer trimming
// until hide processing has unwound and any replacement has opened.
class Transient {
    inline static thread_local unsigned visible{};
    inline static thread_local bool pending{};
    bool active{};
public:
    static constexpr UINT idle = WM_APP + 109;
    void show() {
        if (!active) ++visible;
        active = true;
        pending = false;
    }
    bool hide() {
        if (!active) return false;
        active = false;
        pending = --visible == 0;
        return pending;
    }
    static bool consume() {
        if (!pending) return false;
        pending = false;
        return true;
    }
    static void trim() {
        if (consume()) SetProcessWorkingSetSize(GetCurrentProcess(), SIZE_T(-1), SIZE_T(-1));
    }
};
}
