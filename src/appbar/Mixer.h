#pragma once
#include <windows.h>
#include <map>
#include <vector>
#include <string>
#include <functional>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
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
    static constexpr DWORD shutdownBudgetMs = 2000;
    struct State {
        std::mutex lock;
        std::condition_variable finishedCv;
        Snapshot latest;
        bool partialFailure = false;
        bool finished = false;
        std::vector<Command> requests;
        std::atomic<bool> stopping{false}, refresh{false}, abandoned{false};
        HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        ~State() {
            if (wake)
                CloseHandle(wake);
        }
    };
    struct FinishGuard {
        std::shared_ptr<State> state;
        ~FinishGuard() {
            if (!state)
                return;
            {
                std::lock_guard<std::mutex> l(state->lock);
                state->finished = true;
            }
            state->finishedCv.notify_all();
        }
    };
    std::shared_ptr<State> state = std::make_shared<State>();
    std::thread thread;
    DWORD stopTimeoutMs = shutdownBudgetMs;

    // The stop boundary closes admission under the same lock as the queue.
    // Finish each accepted batch and its readback before releasing the binding.
    template <class Backend>
    static void run(State &s, HWND h, UINT generation, Backend &backend, HANDLE changes) {
        if (!s.wake)
            return;
        HANDLE events[] = {s.wake, changes};
        for (;;) {
            std::vector<Command> todo;
            bool retry;
            {
                std::lock_guard<std::mutex> l(s.lock);
                if (s.stopping && s.requests.empty())
                    return;
                s.requests.swap(todo);
                retry = s.refresh.exchange(false);
            }
            bool failed = false;
            for (auto &cmd : todo)
                if (!backend.write(cmd))
                    failed = true;
            if (retry)
                backend.retry();
            auto snapshot = backend.query();
            {
                std::lock_guard<std::mutex> l(s.lock);
                s.latest = std::move(snapshot);
                s.partialFailure |= failed || (!s.latest.endpoint.empty() && !s.latest.error.empty());
            }
            if (h && !s.abandoned.load())
                PostMessageW(h, updated, generation, 0);
            if (s.stopping)
                continue;
            if (WaitForMultipleObjects(changes ? 2 : 1, events, FALSE, INFINITE) == WAIT_FAILED)
                return;
        }
    }

    template <class Backend>
    void startBackend(HWND h, UINT generation, std::shared_ptr<Backend> backend, HANDLE changes = nullptr) {
        if (thread.joinable()) {
            stop();
            state = std::make_shared<State>();
        } else if (!state || state->stopping || state->finished) {
            state = std::make_shared<State>();
        }
        auto shared = state;
        thread = std::thread([shared, h, generation, backend = std::move(backend), changes]() mutable {
            FinishGuard done{shared};
            {
                auto owned = std::move(backend);
                run(*shared, h, generation, *owned, changes);
            }
        });
    }

    ~Worker() { stop(); }
    void start(HWND h, UINT generation);
    void send(Command c) {
        auto shared = state;
        std::lock_guard<std::mutex> l(shared->lock);
        if (shared->stopping)
            return;
        if (c.members.empty())
            shared->refresh = true;
        else if (!shared->requests.empty() && shared->requests.back().members == c.members &&
                 shared->requests.back().endpoint == c.endpoint && shared->requests.back().percent >= 0 &&
                 c.percent >= 0)
            shared->requests.back() = std::move(c);
        else
            shared->requests.push_back(std::move(c));
        if (shared->wake)
            SetEvent(shared->wake);
    }
    Snapshot read(bool dragging = false, const S &endpoint = {}) {
        auto shared = state;
        std::lock_guard<std::mutex> l(shared->lock);
        auto result = shared->latest;
        if (shared->partialFailure && (!dragging || endpoint != result.endpoint)) {
            result.partial = true;
            shared->partialFailure = false;
        }
        return result;
    }
    bool stop(DWORD timeoutMs) {
        auto shared = state;
        {
            std::lock_guard<std::mutex> l(shared->lock);
            shared->stopping = true;
        }
        if (shared->wake)
            SetEvent(shared->wake);
        if (!thread.joinable())
            return true;
        bool completed = false;
        {
            std::unique_lock<std::mutex> l(shared->lock);
            completed = shared->finishedCv.wait_for(l, std::chrono::milliseconds(timeoutMs),
                                                    [&] { return shared->finished; });
            if (!completed)
                shared->abandoned = true;
        }
        if (completed) {
            thread.join();
            return true;
        }
        thread.detach();
        return false;
    }
    bool stop() { return stop(stopTimeoutMs); }
};
} // namespace mixer
