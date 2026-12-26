#pragma once
#include "theme/LiveTheme.h"
#include "Inbox.h"
#include "Transient.h"
#include "Launcher.h"
#include "backdrop/Backdrop.h"
#include <windowsx.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <uxtheme.h>
namespace argos {
struct Overlay {
    HWND hwnd{};
    Transient lifetime;
    Launcher launcher;
    Inbox inbox{systemNotifications()};
    Inbox::Snapshot snapshot{};
    PaintedRows<Alert> paintedAlerts;
    PaintedRows<Choice> paintedChoices;
    ID2D1Factory *factory{};
    IDWriteTextFormat *font{};
    Finish finish{};
    int preset{}, selected{}, first{}, rows{};
    float dpi{}, width{};
    bool alerts{};
    ULONGLONG start{};
    static constexpr int header = 60, row = 54;
    ~Overlay() { if (hwnd) DestroyWindow(hwnd); }
    int count() const { return int(alerts ? snapshot.items.size() : launcher.results.size()); }
    void select(int index) {
        selected = std::clamp(index,0,std::max(0,count()-1));
        first = std::clamp(first,std::max(0,selected-rows+1),selected);
        InvalidateRect(hwnd,nullptr,FALSE);
    }
    void refresh(bool reset = false) {
        if (alerts) snapshot = inbox.read(IsWindowVisible(hwnd) != FALSE);
        else launcher.search();
        select(reset ? 0 : selected);
    }
    void show(HWND owner, bool notifications, int theme, ID2D1Factory *d2d, IDWriteTextFormat *format, float scale) {
        if (hwnd && IsWindowVisible(hwnd) && alerts == notifications) return close();
        if (!hwnd) {
            WNDCLASSW wc{};
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = L"ArgosOverlay";
            wc.lpfnWndProc = procedure;
            wc.hCursor = LoadCursorW(nullptr,IDC_ARROW);
            RegisterClassW(&wc);
            hwnd = CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,wc.lpszClassName,L"Argos search and alerts",
                                   WS_POPUP,0,0,1,1,owner,nullptr,wc.hInstance,nullptr);
            if (!hwnd) return;
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));
        }
        release();
        lifetime.show();
        factory = d2d;
        text = format;
        font = text.Get();
        preset = theme;
        alerts = notifications;
        dpi = scale;
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTOPRIMARY),&info);
        auto r = info.rcWork;
        width = std::min(alerts ? 480.f : 620.f,(r.right-r.left)/dpi);
        rows = std::clamp(int(((r.bottom-r.top)/dpi-header-36)/row),1,8);
        int w = int(width*dpi), h = int((header+rows*row+12)*dpi);
        finish = Backdrop(hwnd,Material::Acrylic);
        HRGN region = CreateRoundRectRgn(0,0,w+1,h+1,int(32*dpi),int(32*dpi));
        if (!SetWindowRgn(hwnd,region,FALSE)) DeleteObject(region);
        BOOL animate{};
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animate,0);
        start = animate ? GetTickCount64() : 0;
        refresh(true);
        SetWindowPos(hwnd,HWND_TOPMOST,r.left+(r.right-r.left-w)/2,r.top+int(12*dpi),w,h,SWP_SHOWWINDOW);
        SetForegroundWindow(hwnd);
        SetFocus(hwnd);
        if (alerts && snapshot.access != Access::Allowed) inbox.refresh(true);
        if (!IsWindowVisible(hwnd)) return close();
        SetTimer(hwnd,1,500,nullptr);
        KillTimer(hwnd,2);
        if (start) SetTimer(hwnd,2,16,nullptr);
    }
    Microsoft::WRL::ComPtr<IDWriteTextFormat> text;
    void release() {
        snapshot = {};
        paintedAlerts = {};
        paintedChoices = {};
        launcher.release();
        text.Reset();
        font = nullptr;
        factory = nullptr;
        first = selected = 0;
    }
    void hidden() {
        bool idle = lifetime.hide();
        KillTimer(hwnd,1);
        KillTimer(hwnd,2);
        release();
        if (idle) PostMessageW(hwnd,Transient::idle,0,0);
    }
    void close() {
        if (!hwnd) return;
        ShowWindow(hwnd,SW_HIDE);
        hidden();
    }
    void execute(int mouseRow = -1) {
        if (alerts) {
            auto alert = paintedAlerts.target(mouseRow);
            if (!alert) return;
            if (!inbox.dismiss(*alert)) MessageBeep(MB_ICONWARNING);
            refresh();
        } else if (auto choice = paintedChoices.target(mouseRow)) {
            close();
            if (!choice->run()) MessageBeep(MB_ICONWARNING);
        }
    }
    bool draw(HDC dc, RECT r) {
        using Microsoft::WRL::ComPtr;
        ComPtr<ID2D1DCRenderTarget> rt;
        ComPtr<ID2D1SolidColorBrush> brush;
        auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
        if (FAILED(factory->CreateDCRenderTarget(&props,&rt)) || FAILED(rt->BindDC(dc,&r)) ||
            FAILED(rt->CreateSolidColorBrush(D2D1::ColorF(0xffffff),&brush))) return false;
        auto theme = liveTheme.preview(preset,finish.contrast);
        rt->BeginDraw();
        rt->Clear(D2D1::ColorF(theme.background,finish.alpha));
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        float t = start ? std::min(1.f,(GetTickCount64()-start)/160.f) : 1.f;
        rt->SetTransform(D2D1::Matrix3x2F::Translation(0,12*(1-t)*(1-t))*D2D1::Matrix3x2F::Scale(dpi,dpi));
        auto label = [&](std::wstring s,float x,float y,float end,float height,unsigned color) {
            std::replace_if(s.begin(),s.end(),[](wchar_t c){return c<32;},L' ');
            brush->SetColor(D2D1::ColorF(color));
            rt->DrawText(s.data(),UINT32(s.size()),font,{x,y,end,y+height},brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
        };
        label(alerts ? L"Recent notifications" : launcher.query.empty() ? L"Search windows and applications" :
              launcher.query+L"|",22,0,width-60,header,theme.accent);
        label(L"Esc",width-48,0,width,header,theme.text);
        if (!count()) {
            auto message = !alerts ? L"No matches" : snapshot.access == Access::Allowed ? L"No notifications" :
                snapshot.access == Access::Denied ? L"Access denied. Check Windows privacy settings." :
                snapshot.access == Access::Unavailable ? L"Notification listener unavailable" : L"Waiting for permission...";
            label(message,22,header,width-16,row,theme.text);
        }
        for (int i=first;i<std::min(count(),first+rows);++i) {
            float y = float(header+(i-first)*row);
            if (i==selected) {
                brush->SetColor(D2D1::ColorF(theme.accent,.18f));
                rt->FillRoundedRectangle({{10,y,width-10,y+row-2},10,10},brush.Get());
            }
            if (alerts) {
                auto &a = snapshot.items[i];
                label(a.app+L"  /  "+a.title,22,y,width-82,26,theme.text);
                label(a.preview,22,y+25,width-82,25,theme.text);
                label(L"Dismiss",width-76,y,width-10,row,theme.accent);
            } else {
                auto &a = launcher.results[i];
                label(a.name,22,y,width-22,26,theme.text);
                label(a.detail,22,y+25,width-22,25,theme.accent);
            }
        }
        return SUCCEEDED(rt->EndDraw());
    }
    static LRESULT CALLBACK procedure(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
        auto p = reinterpret_cast<Overlay *>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if (!p) return DefWindowProcW(h,msg,wp,lp);
        switch(msg) {
        case Transient::idle: Transient::trim(); return 0;
        case WM_NCDESTROY: p->lifetime.hide(); p->hwnd = nullptr; break;
        case WM_ACTIVATE: if (LOWORD(wp)==WA_INACTIVE) p->close(); return 0;
        case WM_SHOWWINDOW: if (!wp) p->hidden(); break;
        case WM_CLOSE: p->close(); return 0;
        case WM_TIMER:
            if (!IsWindowVisible(h)) return 0;
            if (wp==1) p->refresh();
            else {
                if (GetTickCount64()-p->start>=160) KillTimer(h,2);
                InvalidateRect(h,nullptr,FALSE);
            }
            return 0;
        case WM_MOUSEWHEEL:
            p->select(p->selected+(GET_WHEEL_DELTA_WPARAM(wp)>0 ? -1 : 1));
            return 0;
        case WM_LBUTTONUP: {
            float x = GET_X_LPARAM(lp)/p->dpi, y = GET_Y_LPARAM(lp)/p->dpi;
            if (y<header) { if (x>p->width-60) p->close(); return 0; }
            int i = int((y-header)/row);
            if (i<p->rows) {
                if (!p->alerts || x>=p->width-82) p->execute(i);
                else p->select(p->first+i);
            }
            return 0;
        }
        case WM_KEYDOWN:
            if (wp==VK_ESCAPE) p->close();
            if (wp==VK_UP || wp==VK_DOWN) p->select(p->selected+(wp==VK_UP ? -1 : 1));
            if ((!p->alerts && wp==VK_RETURN) || (p->alerts && wp==VK_DELETE)) p->execute();
            return 0;
        case WM_CHAR:
            if (!p->alerts && IsWindowVisible(h)) {
                auto &q = p->launcher.query;
                if (wp==VK_BACK && !q.empty()) q.pop_back();
                else if (wp>=32 && q.size()<128) q.push_back(wchar_t(wp));
                p->refresh(true);
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            auto dest = BeginPaint(h,&ps);
            if (!p->font || !IsWindowVisible(h)) { EndPaint(h,&ps); return 0; }
            RECT r{};
            GetClientRect(h,&r);
            HDC dc{};
            auto buffer = BeginBufferedPaint(dest,&r,BPBF_TOPDOWNDIB,nullptr,&dc);
            bool ok = p->draw(buffer ? dc : dest,r);
            if (buffer) ok = SUCCEEDED(EndBufferedPaint(buffer,ok)) && ok;
            if (ok && p->alerts)
                p->paintedAlerts.publish(p->snapshot.items,p->first,p->rows,p->selected);
            else if (ok)
                p->paintedChoices.publish(p->launcher.results,p->first,p->rows,p->selected);
            EndPaint(h,&ps);
            return 0;
        }
        }
        return DefWindowProcW(h,msg,wp,lp);
    }
};
}
