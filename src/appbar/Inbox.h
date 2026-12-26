#pragma once
#include <algorithm>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>
namespace argos {
struct Alert {
    unsigned id;
    long long stamp;
    std::wstring app, title, preview;
};
enum class Access { Idle, Pending, Allowed, Denied, Unavailable };
using Alerts = std::vector<Alert>;
struct NotificationProvider {
    virtual ~NotificationProvider() = default;
    virtual void fetch(bool request, std::function<void(Access,Alerts)> done) = 0;
    virtual bool dismiss(unsigned id) = 0;
};
std::unique_ptr<NotificationProvider> systemNotifications();
class Inbox {
    using Clock = std::chrono::steady_clock;
    struct State {
        std::function<Clock::time_point()> now;
        Clock::time_point deadline{};
        unsigned long long generation = 0;
        void expire() {
            if (busy && now() >= deadline) {
                ++generation;
                busy = false;
                access = Access::Unavailable;
                items.clear();
                seen.clear();
            }
        }
        std::mutex mutex;
        bool busy = false;
        unsigned revision = 0;
        Access access = Access::Idle;
        Alerts items;
        std::set<std::pair<unsigned,long long>> seen;
    };
    std::shared_ptr<State> state = std::make_shared<State>();
    std::unique_ptr<NotificationProvider> provider;
public:
    explicit Inbox(std::unique_ptr<NotificationProvider> source,
                   std::function<Clock::time_point()> now = Clock::now) : provider(std::move(source)) {
        state->now = std::move(now);
    }
    void refresh(bool request = false) {
        unsigned revision;
        unsigned long long generation;
        {
            std::lock_guard lock(state->mutex);
            state->expire();
            if (state->busy || (!request && state->access != Access::Allowed)) return;
            generation = ++state->generation;
            state->deadline = state->now() + std::chrono::seconds(15);
            revision = state->revision;
            state->busy = true;
            if (request) state->access = Access::Pending;
        }
        auto finish = [weak=std::weak_ptr<State>(state),revision,generation](Access status, Alerts items) {
            auto s = weak.lock();
            if (!s) return;
            std::lock_guard lock(s->mutex);
            s->expire();
            if (!s->busy || generation != s->generation) return;
            s->busy = false;
            if (revision != s->revision && status == Access::Allowed) return;
            s->access = status;
            if (status != Access::Allowed) items.clear();
            std::sort(items.begin(), items.end(), [](auto &a, auto &b){ return a.stamp > b.stamp; });
            s->items = std::move(items);
            decltype(s->seen) keep;
            for (auto &a : s->items)
                if (s->seen.count({a.id,a.stamp})) keep.emplace(a.id,a.stamp);
            s->seen.swap(keep);
        };
        try { provider->fetch(request,finish); }
        catch (...) { finish(Access::Unavailable,{}); }
    }
    struct Snapshot { Access access; Alerts items; unsigned unread = 0; };
    Snapshot read(bool mark = false) {
        std::lock_guard lock(state->mutex);
        state->expire();
        Snapshot result{state->access,state->items};
        for (auto &a : result.items) {
            if (mark) state->seen.emplace(a.id,a.stamp);
            if (!state->seen.count({a.id,a.stamp})) ++result.unread;
        }
        return result;
    }
    bool dismiss(const Alert &a) {
        auto matches = [&](const Alert &v){ return v.id == a.id && v.stamp == a.stamp; };
        {
            std::lock_guard lock(state->mutex);
            state->expire();
            if (std::none_of(state->items.begin(),state->items.end(),matches)) return false;
        }
        // A provider may synchronously deliver a refresh while dismissing.
        try { if (!provider->dismiss(a.id)) return false; }
        catch (...) { return false; }
        std::lock_guard lock(state->mutex);
        ++state->revision;
        auto &items = state->items;
        items.erase(std::remove_if(items.begin(),items.end(),matches),items.end());
        return true;
    }
};
}
