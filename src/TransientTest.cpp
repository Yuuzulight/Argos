#define NOMINMAX
#include "Transient.h"
#include "appbar/Launcher.h"
#include "appbar/Inbox.h"
#include <cassert>

int main() {
    using namespace argos;
    Launcher launcher([](auto &) { return Choices{{L"app", L"path"}}; });
    launcher.apps = launcher.indexing.get();
    launcher.query.assign(128, L'a');
    launcher.results.resize(4096);
    launcher.release();
    assert(launcher.results.capacity() == 0 && launcher.apps.size() == 1);
    assert(launcher.query.empty() && launcher.query.capacity() == std::wstring{}.capacity());
    assert(indexable(maxApps-1,256,1024));
    assert(!indexable(maxApps,1,1) && !indexable(0,257,1) && !indexable(0,1,1025));

    Alerts items;
    std::wstring large(4096,L'x');
    for (unsigned i=0; i<256; ++i) items.push_back({i,i,large,large,large});
    boundHistory(items);
    assert(items.size() == maxAlerts && items.capacity() == maxAlerts);
    assert(items.front().id == 255 && items.back().id == 128);
    for (auto &a : items) {
        assert(a.title.size() == 128 && a.app.size() == 128 && a.preview.size() == 512);
        assert(a.preview.capacity() < 1024 && a.title.capacity() < 256);
    }
    Transient a,b;
    a.show();
    a.show();
    b.show();
    assert(!a.hide() && b.hide() && !b.hide());
    a.show();
    assert(!Transient::consume());
    assert(a.hide() && Transient::consume() && !Transient::consume());
}
