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
    bool partial = false;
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
    bool partialFailure = false;
    // The stop boundary closes admission under the same lock as the queue.
    // Finish each accepted batch and its readback before releasing the binding.
    template <class Backend> void run(HWND h, UINT generation, Backend &backend, HANDLE changes) {
        HANDLE events[] = {wake, changes};
        for (;;) {
            std::vector<Command> todo;
            bool retry;
            {
                std::lock_guard<std::mutex> l(lock);
                if (stopping && requests.empty())
                    return;
                requests.swap(todo);
                retry = refresh.exchange(false);
            }
            bool failed = false;
            for (auto &cmd : todo)
                if (!backend.write(cmd))
                    failed = true;
            if (retry)
                backend.retry();
            auto snapshot = backend.query();
            {
                std::lock_guard<std::mutex> l(lock);
                latest = std::move(snapshot);
                partialFailure |= failed || (!latest.endpoint.empty() && !latest.error.empty());
            }
            if (h)
                PostMessageW(h, updated, generation, 0);
            if (stopping)
                continue;
            if (WaitForMultipleObjects(changes ? 2 : 1, events, FALSE, INFINITE) == WAIT_FAILED)
                return;
        }
    }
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
        if (stopping)
            return;
        if (c.members.empty())
            refresh = true;
        else if (!requests.empty() && requests.back().members == c.members &&
                 requests.back().endpoint == c.endpoint && requests.back().percent >= 0 && c.percent >= 0)
            requests.back() = std::move(c);
        else
            requests.push_back(std::move(c));
        SetEvent(wake);
    }
    Snapshot read(bool dragging = false, const S &endpoint = {}) {
        std::lock_guard<std::mutex> l(lock);
        auto result = latest;
        if (partialFailure && (!dragging || endpoint != result.endpoint)) {
            result.partial = true;
            partialFailure = false;
        }
        return result;
    }
    void stop() {
        {
            std::lock_guard<std::mutex> l(lock);
            stopping = true;
        }
        SetEvent(wake);
        if (thread.joinable())
            thread.join();
    }
};
} // namespace mixer
