#define NOMINMAX
#include "engine/LayeredWindow.h"
#include <psapi.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

using namespace argos;
using Clock = std::chrono::steady_clock;

namespace {
class Fixture final : public LayeredWindow {
public:
    int frame = 0;
    ComPtr<IDWriteTextFormat> font;
    void OnPaint(D2DContext& ctx, float w, float h) override {
        ctx.FillRoundedRect({0, 0, w, h}, 16, D2D1::ColorF(0x191a33, .85f));
        ctx.DrawText({12, 14, w - 12, 48}, L"Argos 123", font.Get(), D2D1::ColorF(0xffffff));
        ctx.FillBar({12, h - 32, w - 12, h - 20}, (frame % 101) / 100.f,
                    D2D1::ColorF(0xbfc4ff), D2D1::ColorF(0xffffff, .2f));
    }
};

bool PumpUntil(Clock::time_point end) {
    while (Clock::now() < end) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) return false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count();
        if (ms > 0) MsgWaitForMultipleObjects(0, nullptr, FALSE, DWORD(ms), QS_ALLINPUT);
        else Sleep(1);
    }
    return true;
}

double CpuMs() {
    FILETIME start, exit, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &start, &exit, &kernel, &user)) return -1;
    auto ticks = [](FILETIME t) { return (ULONGLONG(t.dwHighDateTime) << 32) + t.dwLowDateTime; };
    return (ticks(kernel) + ticks(user)) / 10000.0;
}

bool Phase(Fixture& widget, bool moving) {
    bool gpu = widget.Context().UsingGpu();
    std::vector<double> timings;
    timings.reserve(600);
    auto cpu = CpuMs();
    auto start = Clock::now();
    for (int i = 0; moving && i < 600; ++i) {
        if (!PumpUntil(start + std::chrono::milliseconds(i * 1000 / 60))) return false;
        widget.frame = i;
        auto before = Clock::now();
        if (!widget.Render() || widget.Context().UsingGpu() != gpu) return false;
        timings.push_back(std::chrono::duration<double, std::micro>(Clock::now() - before).count());
    }
    if (!PumpUntil(start + std::chrono::seconds(10))) return false;
    double wall = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    auto after = CpuMs();
    PROCESS_MEMORY_COUNTERS_EX mem{};
    if (cpu < 0 || after < cpu || !GetProcessMemoryInfo(GetCurrentProcess(),
            reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem), sizeof(mem))) return false;
    std::sort(timings.begin(), timings.end());
    std::printf("%lu,%u,%s,%s,%.2f,%.3f,%zu,%zu,%zu,%.2f,%.2f\n",
        GetCurrentProcessId(), widget.Dpi(), gpu ? "hardware" : "software",
        moving ? "animated" : "idle", wall, 100 * (after - cpu) / wall,
        mem.WorkingSetSize, mem.PrivateUsage, timings.size(),
        moving ? timings[299] : -1., moving ? timings[569] : -1.);
    return true;
}
}

int main() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Fixture widget;
    widget.SetClickThrough(true);
    widget.font = widget.Context().CreateTextFormat(L"Segoe UI", 18);
    if (!widget.font || !widget.Create(L"Widget benchmark", 40, 40, kSkinCanvas)) return 1;
    bool hardware = widget.Context().UsingGpu();
    for (int i = 0; i < 60; ++i) {
        widget.frame = i;
        if (!widget.Render() || widget.Context().UsingGpu() != hardware) return 2;
    }
    std::puts("pid,dpi,actual,phase,wall_ms,cpu_one_core_pct,ws_bytes,private_bytes,frames,p50_us,p95_us");
    if (!PumpUntil(Clock::now() + std::chrono::seconds(2)) ||
        !Phase(widget, false) || !Phase(widget, true)) return 3;
    return 0;
}
