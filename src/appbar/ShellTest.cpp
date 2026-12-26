#define NOMINMAX
#include "Inbox.h"
#include "Launcher.h"
#include "Recovery.h"
#include <cassert>
using namespace argos;
struct MockListener : NotificationProvider {
    std::function<void(Access,Alerts)> complete;
    int removed = 0;
    bool succeed = false;
    void fetch(bool, std::function<void(Access,Alerts)> done) override { complete = done; }
    bool dismiss(unsigned id) override { ++removed; return succeed && id == 2; }
};
struct FakeGuard {
    bool ready = false, running = true;
    int arms{}, hides{}, releases{};
    bool arm() { ++arms; return ready; }
    bool alive() { return running; }
    void hide() { ++hides; }
    void release() { ++releases; }
};
int main() {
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
