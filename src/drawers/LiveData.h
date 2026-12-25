#pragma once
#include "Drawers.h"
#include "measures/Desktop.h"
#include <windows.h>
#include <cmath>

namespace argos::drawers {
inline std::wstring formatTime(int seconds) {
    seconds = (std::max)(0, seconds);
    auto digits = [](int n) { return (n < 10 ? L"0" : L"") + std::to_wstring(n); };
    auto minutes = seconds >= 3600 ? std::to_wstring(seconds / 3600) + L":" + digits(seconds / 60 % 60)
                                   : std::to_wstring(seconds / 60);
    return minutes + L":" + digits(seconds % 60);
}
struct LiveData {
    System system;
    Media media;
    SessionControl send;
    std::function<bool(int64_t)> seekSeconds;
    std::wstring status = L"No session";
    std::wstring timeline() const {
        return status + L"   " + (media.duration > 0 ? formatTime(media.elapsed) + L" / " + formatTime(media.duration)
                                                     : L"--:-- / --:--");
    }
    void bind(const std::optional<argos::Media> &track) {
        media = {};
        send = {};
        seekSeconds = {};
        status = L"No session";
        if (!track) return;
        status = track->state == Playback::Playing ? L"Playing" :
                 track->state == Playback::Paused ? L"Paused" : L"Stopped";
        seekSeconds = track->seekSeconds;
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
        if (presented) actionable = frame;
    }
    void reset() { actionable = {}; }
    bool seek(double fraction) const {
        auto command = actionable.seekSeconds;
        int duration = actionable.media.duration;
        return command && duration > 0 && std::isfinite(fraction) &&
               command(std::llround(std::clamp(fraction, 0., 1.) * duration));
    }
    bool invoke(int i) const { return actionable.invoke(i); }
};
// Each opening owns a separate async cache. Late completions from a closed
// drawer can only update the abandoned reader's state.
class LocalMedia {
    Read<argos::Media> read;
public:
    template<class Factory> void sample(LiveData &data, Factory create) {
        if (!read) read = create();
        data.bind(read());
    }
    void close(LiveData &data, PresentedMedia &presented) {
        presented.reset();
        data.bind({});
        read = {};
    }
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
