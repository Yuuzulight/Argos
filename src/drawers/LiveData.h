#pragma once
#include "Drawers.h"
#include "measures/Desktop.h"
#include <windows.h>

namespace argos::drawers {
struct LiveData {
    System system;
    Media media;
    SessionControl send;
    void bind(const std::optional<argos::Media> &track) {
        media = {};
        send = {};
        if (!track) return;
        media.title = track->track;
        media.artist = track->artist;
        media.duration = int(std::clamp<int64_t>(track->duration, 0, INT_MAX));
        media.elapsed = int(std::clamp<int64_t>(track->elapsed, 0, media.duration));
        send = track->send;
    }
    bool invoke(int index) const {
        constexpr Transport actions[] = {Transport::Prev, Transport::PlayPause, Transport::Next};
        auto command = send;
        return index >= 0 && index < 3 && command && command(actions[index]);
    }
};
// Keep input bound to the last successful layered-window presentation.
class PresentedMedia {
    LiveData actionable;
public:
    void commit(const LiveData &frame, bool presented) {
        if (presented) actionable.send = frame.send;
    }
    void reset() { actionable.send = {}; }
    bool invoke(int i) const { return actionable.invoke(i); }
};
struct SystemSampler {
    System system;
    uint64_t previousIdle = 0, previousTotal = 0;
    void sample()
    {
        system = {};
        FILETIME idle{}, kernel{}, user{};
        auto ticks = [](FILETIME t) { return (uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
        if (GetSystemTimes(&idle, &kernel, &user))
        {
            auto total = ticks(kernel) + ticks(user);
            if (previousTotal && total > previousTotal)
            {
                double busy = 1. - double(ticks(idle) - previousIdle) / (total - previousTotal);
                system.percent[0] = int(100 * std::clamp(busy, 0., 1.));
            }
            previousIdle = ticks(idle);
            previousTotal = total;
        }
        MEMORYSTATUSEX mem{sizeof(mem)};
        if (GlobalMemoryStatusEx(&mem))
            system.percent[2] = mem.dwMemoryLoad;
        ULARGE_INTEGER total{}, free{};
        if (GetDiskFreeSpaceExW(nullptr, nullptr, &total, &free) && total.QuadPart)
            system.percent[3] = int(100 - 100. * free.QuadPart / total.QuadPart);
    }
};
}
