#pragma once
#include <windows.h>
#include <map>
#include <vector>
#include <string>
#include <functional>
#include <thread>
#include <mutex>
#include <atomic>
#include <memory>
namespace mixer {
using S = std::wstring;
constexpr UINT updated = WM_APP + 351;
struct Channel {
    S id, app, label;
    float scalar{};
    bool mute{};
};
struct Snapshot {
    S endpoint, name, error;
    std::map<S, S> outputs;
    std::vector<Channel> channels;
};
struct Command {
    S endpoint;
    std::vector<S> members;
    int percent = -1;
    bool mute{};
};
struct Group {
    Channel first;
    std::vector<S> ids;
    bool mixed = false, mixedMute = false;
    void add(const Channel &c) {
        if (ids.empty())
            first = c;
        mixedMute |= first.mute != c.mute;
        mixed |= mixedMute || first.scalar != c.scalar;
        ids.push_back(c.id);
    }
};
inline auto groups(const Snapshot &s) {
    std::map<S, Group> result;
    for (auto &c : s.channels)
        result[c.app].add(c);
    return result;
}
template <class Write> bool apply(const Command &c, const S &current, Write write) {
    if (current.empty() || current != c.endpoint || c.members.empty() || c.percent > 100 || c.percent < -1)
        return false;
    bool ok = true;
    for (auto &id : c.members)
        if (!write(id, c.percent, c.mute))
            ok = false;
    return ok;
}
struct Worker {
    std::thread thread;
    std::mutex lock;
    Snapshot latest;
    std::vector<Command> requests;
    std::atomic<bool> stopping{false}, refresh{false};
    HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    ~Worker() {
        stop();
        if (wake)
            CloseHandle(wake);
    }
    void start(HWND h, UINT generation);
    void send(Command c) {
        std::lock_guard<std::mutex> l(lock);
        if (c.members.empty())
            refresh = true;
        else if (!requests.empty() && requests.back().members == c.members &&
                 requests.back().endpoint == c.endpoint && requests.back().percent >= 0 && c.percent >= 0)
            requests.back() = std::move(c);
        else
            requests.push_back(std::move(c));
        SetEvent(wake);
    }
    Snapshot read() {
        std::lock_guard<std::mutex> l(lock);
        return latest;
    }
    void stop() {
        stopping = true;
        SetEvent(wake);
        if (thread.joinable())
            thread.join();
    }
};
} // namespace mixer
