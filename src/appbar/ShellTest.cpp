#define NOMINMAX
#include "Inbox.h"
#include "Launcher.h"
#include "Recovery.h"
#include <cassert>
using namespace argos;
struct MockListener : NotificationProvider {
    std::function<void(Access,Alerts)> complete;
    std::function<void()> reenter;
    int removed = 0;
    bool succeed = false;
    void fetch(bool, std::function<void(Access,Alerts)> done) override { complete = done; }
    bool dismiss(unsigned id) override { ++removed; if (reenter) reenter(); return succeed && id == 2; }
};
struct FakeGuard {
    bool ready = false, running = true;
    int arms{}, hides{}, releases{};
    bool arm() { ++arms; return ready; }
    bool alive() { return running; }
    void hide() { ++hides; }
    void release() { ++releases; }
};
void recoveryTest() {
    bool owned = true, queued = false;
    int attempts = 0, passes = 0;
    std::vector<DWORD> waits;
    restoreUntilConfirmed([&] {
        ++passes;
        assert(owned);
        return restoreTray(queued, passes >= 4, [&]{ return ++attempts >= 2; },
            [&]{ queued = true; }, [&]{ owned = false; return true; });
    }, [&](DWORD ms) {
        assert(owned && queued == (passes >= 2));
        waits.push_back(ms);
    });
    int transient = 0;
    restoreUntilConfirmed([&]{ return ++transient == 20; }, [](DWORD delay){ assert(delay <= 1000); });
    assert(transient == 20);
    assert(!owned && passes == 4 && attempts == 3 && (waits == std::vector<DWORD>{25,50,100}));
}
void paintedTest() {
    Choices live{{L"A",L"a.exe"},{L"B",L"b.exe"},{L"C",L"c.exe"}};
    PaintedRows<Choice> frame;
    frame.publish(live,1,2,2);
    std::reverse(live.begin(),live.end());
    live.resize(1);
    assert(frame.target(0)->detail == L"b.exe" && frame.target()->detail == L"c.exe");
    assert(!frame.target(2));
    Alerts alerts{{1,20},{2,10}};
    PaintedRows<Alert> drawer;
    drawer.publish(alerts,0,2,1);
    std::swap(alerts[0],alerts[1]);
    assert(drawer.target(0)->id == 1 && drawer.target()->id == 2);
}
void timeoutTest() {
    auto now = std::chrono::steady_clock::now();
    auto source = std::make_unique<MockListener>();
    auto mock = source.get();
    Inbox inbox(std::move(source),[&]{ return now; });
    inbox.refresh(true);
    auto stale = mock->complete;
    now += std::chrono::seconds(16);
    assert(inbox.read().access == Access::Unavailable);
    inbox.refresh(true);
    stale(Access::Denied,{});
    assert(inbox.read().access == Access::Pending);
    mock->complete(Access::Allowed,{{2,10}});
    stale(Access::Allowed,{{3,30}});
    assert(inbox.read().items.front().id == 2);
    mock->succeed = true;
    mock->reenter = [&] {
        assert(inbox.read().items.size() == 1);
        inbox.refresh();
        mock->complete(Access::Allowed,{{2,11}});
    };
    assert(inbox.dismiss({2,10}) && inbox.read().items.front().stamp == 11);
}
void blockedScanTest() {
    using namespace std::chrono_literals;
    std::promise<void> started, release;
    std::promise<bool> finished;
    auto gate = release.get_future().share();
    auto done = finished.get_future();
    auto launcher = std::make_unique<Launcher>([gate,&started,&finished](const std::atomic_bool &stop) {
        started.set_value();
        gate.wait_for(3s);
        finished.set_value(stop.load());
        return Choices{};
    });
    started.get_future().wait();
    auto start = std::chrono::steady_clock::now();
    launcher.reset();
    assert(std::chrono::steady_clock::now()-start < 1s);
    release.set_value();
    assert(done.wait_for(2s) == std::future_status::ready && done.get());
}
int main() {
    recoveryTest();
    paintedTest();
    timeoutTest();
    blockedScanTest();
    assert(fuzzy(L"calc",L"CALC") > fuzzy(L"calculator",L"calc"));
    assert(fuzzy(L"calculator",L"calc") > fuzzy(L"c a l c",L"calc"));
    assert(fuzzy(L"Visual Studio Code",L"vsc") > 0 && fuzzy(L"Code",L"edc") < 0);
    auto source = std::make_unique<MockListener>();
    auto mock = source.get();
    Inbox inbox(std::move(source));
    inbox.refresh();
    assert(!mock->complete);
    inbox.refresh(true);
    assert(inbox.read().access == Access::Pending);
    mock->complete(Access::Denied,{});
    assert(inbox.read().access == Access::Denied);
    inbox.refresh(true);
    Alerts list{{1,10,L"A",L"Title",L"Preview"},{2,20,L"B"}};
    mock->complete(Access::Allowed,list);
    assert(inbox.read().unread == 2 && inbox.read(true).items.front().id == 2);
    assert(inbox.read().unread == 0);
    assert(!inbox.dismiss(list.back()) && inbox.read().items.size()==2);
    inbox.refresh();
    mock->succeed = true;
    assert(inbox.dismiss(list.back()) && !inbox.dismiss(list.back()) && mock->removed == 2);
    mock->complete(Access::Allowed,list);
    assert(inbox.read().items.size()==1);
    inbox.refresh();
    list.back().stamp++;
    mock->complete(Access::Allowed,list);
    assert(inbox.read().unread == 1 && !inbox.dismiss({2,20}));
    inbox.refresh();
    mock->complete(Access::Unavailable,{});
    assert(inbox.read().items.empty());
    Replacement<FakeGuard> replacement;
    auto &g = replacement.guard;
    replacement.update(false);
    assert(!g.arms && !g.hides && !g.releases);
    replacement.update(true);
    replacement.update(true);
    assert(g.arms==1 && !g.hides && g.releases==1);
    replacement.update(false);
    g.ready = true;
    replacement.update(true);
    replacement.update(true);
    assert(g.arms==2 && g.hides==2);
    g.running = false;
    replacement.update(true);
    replacement.update(false);
    assert(g.hides==2 && g.releases==2);
    g.running = true;
    replacement.update(true);
    replacement.update(false);
    replacement.update(false);
    assert(g.hides==3 && g.releases==3);
}
