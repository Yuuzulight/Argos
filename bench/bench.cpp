#include <windows.h>
#include <psapi.h>
#include <cstdio>
#include "engine/D2DContext.h"
#include "drawers/LiveData.h"
#include "appbar/Inbox.h"
#ifdef HAS_RELEASE
#include "Transient.h"
#endif
// Replace only desktop inputs. DIB creation accepts a null DC with RGB colors.
#define EnumWindows(...) FALSE
#include "appbar/Launcher.h"
#undef EnumWindows
#define GetDC(...) nullptr
#define ReleaseDC(...) 0
#include "engine/D2DContext.cpp"
#undef GetDC
#undef ReleaseDC

using namespace argos;
struct Provider : NotificationProvider {
    void fetch(bool, std::function<void(Access,Alerts)> done) override {
        Alerts entries;
        for (unsigned i=0; i<512; ++i)
            entries.push_back({i,i,L"Fixture",std::wstring(160,L'T'),std::wstring(640,L'P')});
        done(Access::Allowed,std::move(entries));
    }
    bool dismiss(unsigned) override { return false; }
};
void sample(int cycle, const char *phase) {
    Sleep(350);
    HANDLE process = GetCurrentProcess();
    DWORD handles{};
    PROCESS_MEMORY_COUNTERS_EX2 m{};
    if (!GetProcessHandleCount(process,&handles) ||
        !GetProcessMemoryInfo(process,(PROCESS_MEMORY_COUNTERS*)&m,sizeof m)) std::abort();
    constexpr double mib = 1048576.;
    printf("%d,%s,%.2f,%.2f,%.2f,%lu,%lu,%lu\n",cycle,phase,m.PrivateWorkingSetSize/mib,
           m.WorkingSetSize/mib,m.PrivateUsage/mib,handles,
           GetGuiResources(process,GR_GDIOBJECTS),GetGuiResources(process,GR_USEROBJECTS));
}
int main() {
    Launcher launcher([](auto &) {
        Choices apps;
        for (int i=0; i<4096; ++i)
            apps.push_back({L"Application "+std::to_wstring(i),std::wstring(192,L'x')});
        return apps;
    });
    launcher.apps = launcher.indexing.get();
    Inbox inbox(std::make_unique<Provider>());
    PaintedRows<Choice> choices;
    PaintedRows<Alert> alerts;
    drawers::LiveData data;
    drawers::PresentedMedia presented;
    std::optional<D2DContext> ctx;
#ifdef HAS_RELEASE
    Transient lifetime;
#else
    ctx.emplace();
#endif
    puts("cycle,phase,private_ws,total_ws,commit,handles,gdi,user");
    sample(0,"idle");
    for (int i=1; i<=3; ++i) {
#ifdef HAS_RELEASE
        lifetime.show();
        ctx.emplace();
#endif
        launcher.query = L"application";
        launcher.search();
        if (launcher.results.size()!=4096) return 1;
        choices.publish(launcher.results,0,8,0);
        inbox.refresh(true);
        auto snapshot = inbox.read(true);
        alerts.publish(snapshot.items,0,8,0);
        data.media.title.assign(256,L'M');
        data.media.artist.assign(128,L'A');
        presented.commit(data,true);
        if (!ctx->Resize(824,536,192)) return 2;
        {
            auto font = ctx->CreateTextFormat(L"Segoe UI",15);
            if (!font) return 3;
            ctx->BeginDraw();
            ctx->DrawText({0,0,350,80},data.media.title.c_str(),font.Get(),D2D1::ColorF(0xffffff));
            if (FAILED(ctx->DrawingTarget()->EndDraw())) return 4;
        }
        sample(i,"open");
        snapshot = {};
        choices = {};
        alerts = {};
        presented.reset();
#ifdef HAS_RELEASE
        launcher.release();
        data = drawers::LiveData{};
        ctx.reset();
        lifetime.hide();
#endif
        sample(i,"closed");
#ifdef HAS_RELEASE
        Transient::trim();
#endif
        sample(i,"settled");
    }
}
