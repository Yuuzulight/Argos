#pragma once
#include <algorithm>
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
    struct State {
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
    explicit Inbox(std::unique_ptr<NotificationProvider> source) : provider(std::move(source)) {}
    void refresh(bool request = false) {
        unsigned revision;
        {
            std::lock_guard lock(state->mutex);
            if (state->busy || (!request && state->access != Access::Allowed)) return;
            revision = state->revision;
            state->busy = true;
            if (request) state->access = Access::Pending;
        }
        provider->fetch(request,[s=state,revision](Access status, Alerts items) {
            std::lock_guard lock(s->mutex);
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
        });
    }
    struct Snapshot { Access access; Alerts items; unsigned unread = 0; };
    Snapshot read(bool mark = false) {
        std::lock_guard lock(state->mutex);
        Snapshot result{state->access,state->items};
        for (auto &a : result.items) {
            if (mark) state->seen.emplace(a.id,a.stamp);
            if (!state->seen.count({a.id,a.stamp})) ++result.unread;
        }
        return result;
    }
    bool dismiss(const Alert &a) {
        std::lock_guard lock(state->mutex);
        auto &items = state->items;
        auto it = std::find_if(items.begin(),items.end(),[&](auto &v){return v.id == a.id && v.stamp == a.stamp;});
        if (it == items.end() || !provider->dismiss(a.id)) return false;
        ++state->revision;
        items.erase(it);
        return true;
    }
};
}
