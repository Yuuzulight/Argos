#pragma once
#include "StatusStore.h"
#include "Mixer.h"
#include "Expansion.h"
#include "measures/Desktop.h"
#include <commctrl.h>
#include <shellapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

namespace controls {
using namespace usage;
using Microsoft::WRL::ComPtr;
template <class Control> void volumeGesture(int delta, Control &audio) {
    audio.control(delta > 0 ? argos::Sound::Up : delta < 0 ? argos::Sound::Down : argos::Sound::ToggleMute);
}
constexpr int usageId = 4301, soundId = 4302;
constexpr UINT render = WM_APP + 352;
inline void ring(ID2D1RenderTarget *t, ID2D1SolidColorBrush *b, float x, float y, double fraction,
                 D2D1_COLOR_F ink) {
    auto track = ink;
    track.a = .48f;
    b->SetColor(track);
    t->DrawEllipse({{x, y}, 7, 7}, b, 2);
    b->SetColor(ink);
    if (fraction < 0)
        t->DrawLine({x - 6, y + 6}, {x + 6, y - 6}, b, 2);
    else if (fraction >= 1)
        t->DrawEllipse({{x, y}, 7, 7}, b, 2);
    else {
        int segments = int(ceil(fraction * 64));
        D2D1_POINT_2F prev{x, y - 7};
        for (int i = 1; i <= segments; ++i) {
            double a = 6.283185307179586 * fraction * i / segments;
            D2D1_POINT_2F next{x + 7 * float(sin(a)), y - 7 * float(cos(a))};
            t->DrawLine(prev, next, b, 2);
            prev = next;
        }
    }
}
struct Panel {
    Store feed;
    std::unique_ptr<mixer::Worker> worker;
    std::function<void(mixer::Worker &, HWND, UINT)> startWorker;
    mixer::Snapshot sound;
    HWND bar{}, ai{}, speaker{}, tip{}, window{}, body{}, closeButton{}, trigger{};
    S description, label, lastStatus;
    bool keyboardClose = false;
    HFONT font{}, heading{};
    HBRUSH surface{};
    COLORREF bg{}, fg{};
    UINT generation{};
    int rings = 1, offset{}, total{}, width{}, height{}, line{}, header{}, pad{};
    float scale = 1;
    bool audio = false, done = false, closing = false, deferred = false;
    ULONGLONG lastWrite{};
    mixer::Command throttled;
    std::set<S> expanded;
    struct Row {
        HWND handle;
        int y, h;
        S key;
        std::function<void()> click;
        mixer::Command command;
        double fraction;
    };
    std::vector<Row> rows;
    int px(int n) const { return int(round(n * scale)); }
    ID2D1Factory *factory{};
    void paintBody(HDC dc) {
        if (!factory || audio)
            return;
        RECT r{};
        GetClientRect(body, &r);
        ComPtr<ID2D1DCRenderTarget> t;
        auto props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96, 96);
        auto color = [](COLORREF c) {
            return D2D1::ColorF(GetRValue(c) / 255.f, GetGValue(c) / 255.f, GetBValue(c) / 255.f);
        };
        ComPtr<ID2D1SolidColorBrush> b;
        if (FAILED(factory->CreateDCRenderTarget(&props, &t)) || FAILED(t->BindDC(dc, &r)) ||
            FAILED(t->CreateSolidColorBrush(color(fg), &b)))
            return;
        t->BeginDraw();
        t->Clear(color(bg));
        t->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));
        for (auto &row : rows)
            if (row.fraction >= -1)
                ring(t.Get(), b.Get(), 24, (row.y - offset + line / 2) / scale, row.fraction, color(fg));
        if (FAILED(t->EndDraw()))
            InvalidateRect(body, nullptr, FALSE);
    }
    void init(HWND h, const fs::path &root) {
        bar = h;
        INITCOMMONCONTROLSEX ic{sizeof(ic), ICC_BAR_CLASSES | ICC_WIN95_CLASSES};
        InitCommonControlsEx(&ic);
        if (!root.empty())
            feed.start(h, root);
        for (int id : {usageId, soundId}) {
            HWND button = CreateWindowExW(0, L"BUTTON", id == usageId ? L"AI usage" : L"Quick settings",
                                          WS_CHILD | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, h,
                                          HMENU(INT_PTR(id)), nullptr, nullptr);
            (id == usageId ? ai : speaker) = button;
        }
        tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASS, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                              0, 0, 0, 0, h, nullptr, nullptr, nullptr);
        SendMessageW(tip, TTM_SETMAXTIPWIDTH, 0, 480);
        for (auto b : {ai, speaker}) {
            TOOLINFOW info{sizeof(info)};
            info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
            info.hwnd = h;
            info.uId = UINT_PTR(b);
            info.lpszText = const_cast<wchar_t *>(b == ai ? L"AI usage" : L"Quick settings");
            SendMessageW(tip, TTM_ADDTOOLW, 0, LPARAM(&info));
        }
        if (auto delay = feed.retryDelay())
            SetTimer(bar, 4, delay, nullptr);
        schedule();
    }
    void place(HWND b, RECT r, int count = 1) {
        if (!b)
            return;
        if (b == ai) {
            double t = now();
            auto q = feed.sorted(t);
            rings = std::max(1, std::min(count, int(q.size())));
            label = feed.title(t, count == 1);
            S name = L"AI usage · " + feed.title(t);
            if (q.size() > rings)
                name += L" +" + std::to_wstring(q.size() - rings);
            if (feed.overflow)
                name += L" · Source limit exceeded";
            if (feed.error)
                name += L" · Status error";
            for (auto &item : q)
                name += L"\n" + feed.sources.at(item.source).label + L" · " + item.label + L" " +
                        item.percent() + L" left";
            if (name != description) {
                description = name;
                SetWindowTextW(ai, name.c_str());
                TOOLINFOW info{sizeof(info)};
                info.hwnd = bar;
                info.uFlags = TTF_IDISHWND;
                info.uId = UINT_PTR(ai);
                info.lpszText = description.data();
                SendMessageW(tip, TTM_UPDATETIPTEXTW, 0, LPARAM(&info));
            }
        }
        SetWindowPos(b, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                     SWP_NOACTIVATE | SWP_NOZORDER | SWP_SHOWWINDOW);
        InvalidateRect(b, nullptr, FALSE);
    }
    void draw(DRAWITEMSTRUCT &d, ID2D1Factory *f, IDWriteTextFormat *fmt, float dpi, D2D1_COLOR_F fill,
              D2D1_COLOR_F ink) {
        ComPtr<ID2D1DCRenderTarget> t;
        auto props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96, 96);
        ComPtr<ID2D1SolidColorBrush> b;
        if (FAILED(f->CreateDCRenderTarget(&props, &t)) || FAILED(t->BindDC(d.hDC, &d.rcItem)) ||
            FAILED(t->CreateSolidColorBrush(ink, &b)))
            return;
        float w = d.rcItem.right / dpi, h = d.rcItem.bottom / dpi;
        t->BeginDraw();
        t->Clear(fill);
        t->SetTransform(D2D1::Matrix3x2F::Scale(dpi, dpi));
        if (d.hwndItem == ai) {
            auto q = feed.sorted(now());
            float x = 8;
            for (int i = 0; i < rings; i++, x += 20)
                ring(t.Get(), b.Get(), x + 8, h / 2, i < int(q.size()) ? q[i].left : -1, ink);
            t->DrawText(label.data(), UINT32(label.size()), fmt, {x + 4, 0, w - 4, h}, b.Get(),
                        D2D1_DRAW_TEXT_OPTIONS_CLIP);
        } else {
            float x = w / 2, y = h / 2;
            t->FillRectangle({x - 8, y - 3, x - 4, y + 3}, b.Get());
            for (int i = 0; i < 6; ++i)
                t->DrawLine({x - 5 + i, y - 3 - i}, {x - 5 + i, y + 3 + i}, b.Get(), 1.5f);
            t->DrawLine({x + 4, y - 5}, {x + 7, y}, b.Get(), 2);
            t->DrawLine({x + 7, y}, {x + 4, y + 5}, b.Get(), 2);
        }
        if (d.itemState & (ODS_FOCUS | ODS_SELECTED))
            t->DrawRoundedRectangle({{4, 4, w - 4, h - 4}, 8, 8}, b.Get(), 2);
        if (FAILED(t->EndDraw()))
            InvalidateRect(d.hwndItem, nullptr, FALSE);
    }
    // One-shot bar deadline also covers sub-second reset timestamps.
    void schedule() {
        KillTimer(bar, 5);
        double t = now(), next = INFINITY;
        for (auto &[id, s] : feed.sources) {
            if (s.invalid)
                continue;
            if (s.updated > t + 60)
                next = std::min(next, s.updated - 60);
            if (s.expiry > t)
                next = std::min(next, s.expiry);
            if (s.live(t))
                for (auto &q : s.quotas)
                    if (q.reset > t)
                        next = std::min(next, q.reset);
        }
        if (std::isfinite(next))
            SetTimer(bar, 5, UINT(std::clamp(ceil((next - t) * 1000), 10., 86400000.)), nullptr);
    }
    void scan() {
        feed.scan();
        schedule();
        KillTimer(bar, 4);
        if (auto delay = feed.retryDelay())
            SetTimer(bar, 4, delay, nullptr);
        if (window && !audio)
            PostMessageW(window, render, generation, 0);
        if (IsWindowVisible(ai))
            InvalidateRect(ai, nullptr, FALSE);
    }
    ~Panel() { close(); }
    void close(bool restore = false) {
        if (!window || closing)
            return;
        closing = true;
        ++generation;
        HWND old = window;
        window = nullptr;
        if (IsChild(old, GetCapture()))
            ReleaseCapture();
        if (worker && !throttled.members.empty())
            worker->send(std::move(throttled));
        throttled = {};
        ShowWindow(old, SW_HIDE);
        if (worker) {
            worker->stop();
            worker.reset();
        }
        DestroyWindow(old);
        if (font)
            DeleteObject(font);
        if (heading)
            DeleteObject(heading);
        if (surface)
            DeleteObject(surface);
        font = heading = nullptr;
        surface = nullptr;
        rows.clear();
        expanded.clear();
        sound = {};
        lastStatus.clear();
        lastWrite = 0;
        offset = 0;
        done = deferred = keyboardClose = false;
        closing = false;
        if (auto target = restore ? visibleTrigger(trigger == speaker) : nullptr) {
            SetForegroundWindow(bar);
            SetFocus(target);
        }
    }
    void style() {
        HIGHCONTRASTW hc{sizeof(hc)};
        SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
        DWORD light = 1, n = 4;
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &n);
        bool contrast = hc.dwFlags & HCF_HIGHCONTRASTON;
        bg = contrast ? GetSysColor(COLOR_WINDOW) : light ? 0xfafafa : 0x202020;
        fg = contrast ? GetSysColor(COLOR_WINDOWTEXT) : light ? 0x202020 : 0xfafafa;
        if (surface)
            DeleteObject(surface);
        surface = CreateSolidBrush(bg);
    }
    void layout() {
        RECT a{};
        GetWindowRect(trigger, &a);
        MONITORINFO mi{sizeof(mi)};
        GetMonitorInfoW(MonitorFromRect(&a, MONITOR_DEFAULTTONEAREST), &mi);
        auto r = mi.rcWork;
        scale = GetDpiForWindow(bar) / 96.f;
        pad = px(16);
        int margin = px(8);
        width = std::min(px(400), int(r.right - r.left) - 2 * margin);
        height = std::min(px(560), int(r.bottom - r.top) - 2 * margin);
        if (width <= px(96) || height <= px(96))
            return close();
        int y = a.bottom + margin;
        if (y + height > r.bottom - margin)
            y = a.top - margin - height;
        int x = std::clamp(int(a.right) - width, int(r.left) + margin, int(r.right) - margin - width);
        y = std::clamp(y, int(r.top) + margin, int(r.bottom) - margin - height);
        DWORD pct = 100, n = 4;
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Accessibility", L"TextScaleFactor",
                     RRF_RT_REG_DWORD, nullptr, &pct, &n);
        auto make = [&](int size) {
            return CreateFontW(-MulDiv(px(size), std::clamp<DWORD>(pct, 100, 225), 100), 0, 0, 0,
                               size == 20 ? 600 : 400, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                               CLEARTYPE_QUALITY, 0, L"Segoe UI Variable");
        };
        auto prev = font, old = heading;
        font = make(14);
        heading = make(20);
        line = MulDiv(px(22), std::clamp<DWORD>(pct, 100, 225), 100);
        header = std::max(px(56), line * 2 + px(8));
        SetWindowPos(window, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE);
        int cw = std::max(px(80), line * 3);
        MoveWindow(closeButton, width - pad - cw, px(4), cw, header - px(8), TRUE);
        SendMessageW(closeButton, WM_SETFONT, WPARAM(font), TRUE);
        MoveWindow(body, 0, header, width, height - header, TRUE);
        rebuild();
        if (prev)
            DeleteObject(prev);
        if (old)
            DeleteObject(old);
    }
    void scroll(int value) {
        offset = std::clamp(value, 0, std::max(0, total - height + header));
        SCROLLINFO info{sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS, 0,
                        total - 1,    UINT(height - header),          offset};
        SetScrollInfo(body, SB_VERT, &info, TRUE);
        for (auto &r : rows)
            SetWindowPos(r.handle, nullptr, pad + (r.fraction >= -1 ? px(24) : 0), r.y - offset, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(body, nullptr, TRUE);
    }
    void reveal(HWND h) {
        for (auto &r : rows)
            if (r.handle == h) {
                if (r.y < offset)
                    scroll(r.y);
                else if (r.y + r.h > offset + height - header)
                    scroll(r.y + r.h - height + header);
                break;
            }
    }
    void add(S text, S key = {}, std::function<void()> click = {}, mixer::Command command = {},
             double fraction = -2) {
        bool slider = !command.members.empty();
        int w = width - pad * 2 - GetSystemMetricsForDpi(SM_CXVSCROLL, UINT(96 * scale));
        if (fraction >= -1)
            w -= px(24);
        int h = std::max(px(GetSystemMetrics(SM_DIGITIZER) & NID_READY ? 48 : 40), line + px(8));
        if (click) {
            // Button captions interpret ampersands as keyboard mnemonics.
            for (size_t i = 0; (i = text.find(L'&', i)) != S::npos; i += 2)
                text.insert(i, 1, L'&');
        }
        if (!slider) {
            HDC dc = GetDC(body);
            auto old = SelectObject(dc, font);
            RECT rect{0, 0, w - px(16), 0};
            DrawTextW(dc, text.c_str(), -1, &rect, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
            SelectObject(dc, old);
            ReleaseDC(body, dc);
            h = std::max(click ? h : line, int(rect.bottom) + px(12));
        }
        DWORD flags = slider  ? WS_TABSTOP | TBS_HORZ | TBS_NOTICKS
                      : click ? WS_TABSTOP | BS_PUSHBUTTON | BS_MULTILINE | BS_NOTIFY
                              : SS_LEFT | SS_NOPREFIX;
        if (fraction >= -1)
            h = std::max(h, px(80));
        auto child = CreateWindowExW(0,
                                     slider  ? TRACKBAR_CLASS
                                     : click ? L"BUTTON"
                                             : L"STATIC",
                                     text.c_str(), WS_CHILD | WS_VISIBLE | flags, pad, total - offset, w, h,
                                     body, nullptr, nullptr, nullptr);
        if (!child) {
            PostMessageW(window, WM_CLOSE, 0, 0);
            return;
        }
        SendMessageW(child, WM_SETFONT, WPARAM(font), TRUE);
        if (slider) {
            SendMessageW(child, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
            SendMessageW(child, TBM_SETPAGESIZE, 0, 10);
            SendMessageW(child, TBM_SETLINESIZE, 0, 1);
            SendMessageW(child, TBM_SETPOS, TRUE, command.percent);
        }
        rows.push_back({child, total, h, key, std::move(click), std::move(command), fraction});
        total += h + px(4);
    }
    void usageRows() {
        auto t = now();
        if (feed.error)
            add(L"Status folder or read markers unavailable");
        if (feed.overflow)
            add(L"Source limit exceeded. Showing only 32 sources.");
        if (feed.sources.empty()) {
            add(L"To show usage, have your local tool write a JSON snapshot to the status folder.");
            add(L"Open status folder", L"folder", [this] {
                if (!feed.folder.empty() && Store::safe(feed.folder))
                    ShellExecuteW(window, L"open", feed.folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            });
        }
        auto alerts = [&](bool pending) {
            for (auto &[id, s] : feed.sources)
                if (s.live(t))
                    for (auto &a : s.alerts)
                        if (a.pending == pending) {
                            add(s.label + L" · " + a.text + (feed.seen.count(a.key) ? L" (read)" : L""));
                            if (!feed.seen.count(a.key))
                                add(L"Mark read · " + a.text, L"alert:" + a.key, [this, k = a.key] {
                                    feed.seen.insert(k);
                                    feed.save();
                                });
                        }
        };
        add(L"Needs you (" + std::to_wstring(feed.unread(t, true)) + L" unread)");
        alerts(true);
        total += px(16);
        add(L"Plan limits");
        for (auto &[id, s] : feed.sources) {
            add((s.label.empty() ? id : s.label) +
                (s.tooLarge   ? L" · Unavailable (file or row limit exceeded)"
                 : s.invalid  ? L" · Unavailable"
                 : !s.live(t) ? L" · Stale"
                              : L"") +
                (s.label.empty() ? L""s : L"\nUpdated " + local(s.updated)));
            for (auto &q : s.quotas) {
                S amount = q.reset <= t ? L"Awaiting refresh" : q.percent() + L" left";
                add(q.label + L" · " + amount + L"\n" + q.countdown(t) + L"\n" + q.pace(), {}, {}, {},
                    s.live(t) && q.reset > t ? q.left : -1);
            }
            if (!s.live(t))
                for (auto &a : s.alerts)
                    add(L"Last known · " + a.text);
        }
        total += px(16);
        add(L"Done (" + std::to_wstring(feed.unread(t, false)) + L" unread) · " + (done ? L"Hide" : L"Show"),
            L"done", [this] { done = !done; });
        if (!rows.empty() && rows.back().key == L"done")
            Expansion::attach(rows.back().handle, done);
        if (done)
            alerts(false);
        add(L"Refresh", L"refresh", [this] { scan(); });
    }
    void volume(const S &key, const S &name, const mixer::Group &g) {
        int value = int(round(g.first.scalar * 100));
        S amount = g.mixed ? L"Mixed" : std::to_wstring(value) + L"%";
        add(name + L" · " + amount);
        mixer::Command c{sound.endpoint, g.ids, -1, g.mixedMute || !g.first.mute};
        add(S(g.mixedMute    ? L"Mute all"
              : g.first.mute ? L"Unmute"
                             : L"Mute") +
                L" · " + name,
            key + L"/mute", [this, c] {
                if (worker)
                    worker->send(c);
            });
        c.percent = value;
        add(name + L" volume in percent · " + amount, key + L"/volume", {}, c);
    }
    void soundRows() {
        add(L"Multimedia output · " + (sound.name.empty() ? L"Unavailable" : sound.name));
        for (auto &[id, name] : sound.outputs)
            add((id == sound.endpoint ? L"✓ Current · "s : L"Output · "s) + name);
        add(L"Change in Windows", L"settings", [this] {
            if (INT_PTR(ShellExecuteW(window, L"open", L"ms-settings:sound", nullptr, nullptr,
                                      SW_SHOWNORMAL)) <= 32)
                sound.error = L"Could not open Windows sound settings";
        });
        if (sound.partial)
            add(L"Some controls changed or failed. Check current values.");
        if (!sound.error.empty())
            add(sound.error);
        if (sound.partial || !sound.error.empty()) {
            add(L"Retry", L"retry", [this] {
                sound.partial = false;
                if (worker)
                    worker->send({});
            });
        }
        if (sound.endpoint.empty())
            return;
        auto groups = mixer::groups(sound);
        if (groups.count(L""))
            volume(L"master", L"Master", groups.at(L""));
        add(groups.size() > 1 ? L"App volume" : L"No active apps");
        for (auto &[id, g] : groups)
            if (!id.empty()) {
                volume(id, g.first.label, g);
                if (g.ids.size() > 1) {
                    bool open = expanded.count(id);
                    add(S(open ? L"Hide sessions" : L"Show sessions") + L" · " + g.first.label,
                        id + L"/expand", [this, id, open] {
                            if (open)
                                expanded.erase(id);
                            else
                                expanded.insert(id);
                        });
                    if (!rows.empty() && rows.back().key == id + L"/expand")
                        Expansion::attach(rows.back().handle, open);
                    if (open) {
                        int i = 0;
                        for (auto &c : sound.channels)
                            if (c.app == id) {
                                mixer::Group one;
                                one.add(c);
                                volume(L"instance:" + c.id, c.label + L" · " + std::to_wstring(++i), one);
                            }
                    }
                }
            }
    }

    void rebuild(bool initial = false) {
        if (!window)
            return;
        HWND focus = GetFocus();
        S key;
        for (auto &r : rows)
            if (r.handle == focus)
                key = r.key;
        SendMessageW(body, WM_SETREDRAW, FALSE, 0);
        for (auto &r : rows)
            DestroyWindow(r.handle);
        rows.clear();
        total = px(8);
        if (audio)
            soundRows();
        else
            usageRows();
        total += pad;
        scroll(offset);
        SendMessageW(body, WM_SETREDRAW, TRUE, 0);
        RedrawWindow(body, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        HWND next = closeButton;
        for (auto &r : rows)
            if (!r.key.empty() && (initial || r.key == key)) {
                next = r.handle;
                break;
            }
        if (initial || !key.empty()) {
            SetFocus(next);
            reveal(next);
        }
    }
    void receive() {
        bool dragging = GetCapture() && IsChild(body, GetCapture());
        auto next = worker->read(dragging, sound.endpoint);
        if (dragging) {
            if (next.endpoint == sound.endpoint) {
                deferred = true;
                return;
            }
            throttled = {};
            ReleaseCapture();
        }
        // A second notification can run before WM_PAINT. Keep the warning
        // visible through clean refreshes until explicit retry or dismissal.
        next.partial |= sound.partial;
        deferred = false;
        sound = std::move(next);
        rebuild();
    }
    void adjust(HWND h, int code, ULONGLONG tick = GetTickCount64()) {
        if (!worker)
            return;
        for (auto &r : rows)
            if (r.handle == h && !r.command.members.empty()) {
                r.command.percent = int(SendMessageW(h, TBM_GETPOS, 0, 0));
                if (code == TB_THUMBTRACK && tick - lastWrite < 34) {
                    throttled = r.command;
                    return;
                }
                throttled = {};
                lastWrite = tick;
                worker->send(r.command);
                if ((code == TB_ENDTRACK || code == TB_THUMBPOSITION) && deferred)
                    PostMessageW(window, mixer::updated, generation, 0);
                break;
            }
    }
    HWND visibleTrigger(bool preferSound, decltype(&IsWindowVisible) visible = IsWindowVisible) const {
        for (auto h : {preferSound ? speaker : ai, preferSound ? ai : speaker})
            if (h && visible(h) && IsWindowEnabled(h))
                return h;
        return nullptr;
    }
    bool key(MSG &m) {
        if (m.message == WM_LBUTTONDOWN)
            keyboardClose = false;
        if (m.message != WM_KEYDOWN)
            return false;
        keyboardClose = true;
        if (!window && (m.hwnd == ai || m.hwnd == speaker)) {
            if (!IsWindowVisible(m.hwnd) && (m.wParam == VK_RETURN || m.wParam == VK_SPACE))
                return true;
            if (m.wParam == VK_RETURN) {
                SendMessageW(m.hwnd, BM_CLICK, 0, 0);
                return true;
            }
            if (m.wParam == VK_TAB) {
                if (auto target = visibleTrigger(m.hwnd == ai))
                    SetFocus(target);
                return true;
            }
        }
        if (!window || !(m.hwnd == window || IsChild(window, m.hwnd)))
            return false;
        if (m.wParam == VK_ESCAPE) {
            close(true);
            return true;
        }
        bool slider = false;
        for (auto &r : rows)
            if (r.handle == m.hwnd)
                slider = !r.command.members.empty();
        if (slider && (m.wParam == VK_UP || m.wParam == VK_DOWN)) {
            int value = int(SendMessageW(m.hwnd, TBM_GETPOS, 0, 0)) + (m.wParam == VK_UP ? 1 : -1);
            SendMessageW(m.hwnd, TBM_SETPOS, TRUE, std::clamp(value, 0, 100));
            adjust(m.hwnd, TB_ENDTRACK);
            return true;
        }
        if (!slider && m.wParam == VK_RETURN) {
            SendMessageW(m.hwnd, BM_CLICK, 0, 0);
            return true;
        }
        if (m.wParam == VK_TAB || (!slider && (m.wParam == VK_UP || m.wParam == VK_DOWN))) {
            std::vector<HWND> list{closeButton};
            for (auto &r : rows)
                if (!r.key.empty())
                    list.push_back(r.handle);
            auto i = std::find(list.begin(), list.end(), m.hwnd) - list.begin();
            bool prev = m.wParam == VK_UP || (m.wParam == VK_TAB && GetKeyState(VK_SHIFT) < 0);
            HWND next = list[(i + (prev ? list.size() - 1 : 1)) % list.size()];
            SetFocus(next);
            reveal(next);
            return true;
        }
        return false;
    }
    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        auto p = reinterpret_cast<Panel *>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (!p || !p->window)
            return DefWindowProcW(h, m, w, l);
        switch (m) {
        case WM_CLOSE:
            p->close();
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(w) == WA_INACTIVE && HWND(l) != p->bar)
                p->close();
            return 0;
        case WM_SETTINGCHANGE:
        case WM_THEMECHANGED:
        case WM_DPICHANGED:
            if (h == p->window) {
                p->style();
                p->layout();
                InvalidateRect(h, nullptr, TRUE);
            }
            return 0;
        case WM_ERASEBKGND: {
            RECT rc{};
            GetClientRect(h, &rc);
            FillRect(HDC(w), &rc, p->surface);
            return 1;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            auto dc = BeginPaint(h, &ps);
            if (h == p->window) {
                auto old = SelectObject(dc, p->heading);
                SetTextColor(dc, p->fg);
                SetBkMode(dc, TRANSPARENT);
                RECT r{p->pad, 0, p->width - p->pad * 2 - std::max(p->px(80), p->line * 3), p->header};
                DrawTextW(dc, p->audio ? L"Quick settings" : L"AI usage", -1, &r,
                          DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
                SelectObject(dc, old);
            } else
                p->paintBody(dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_CTLCOLORSTATIC:
            SetTextColor(HDC(w), p->fg);
            SetBkColor(HDC(w), p->bg);
            return LRESULT(p->surface);
        case WM_MOUSEWHEEL:
            p->scroll(p->offset - GET_WHEEL_DELTA_WPARAM(w) * p->line * 3 / 120);
            return 0;
        case WM_VSCROLL: {
            int y = p->offset;
            SCROLLINFO info{sizeof(info), SIF_TRACKPOS};
            GetScrollInfo(p->body, SB_VERT, &info);
            switch (LOWORD(w)) {
            case SB_LINEUP:
                y -= p->line;
                break;
            case SB_LINEDOWN:
                y += p->line;
                break;
            case SB_PAGEUP:
                y -= p->height - p->header;
                break;
            case SB_PAGEDOWN:
                y += p->height - p->header;
                break;
            case SB_THUMBTRACK:
                y = info.nTrackPos;
                break;
            }
            p->scroll(y);
            return 0;
        }
        case WM_HSCROLL:
            p->adjust(HWND(l), LOWORD(w));
            return 0;
        case WM_COMMAND:
            if (HWND(l) == p->closeButton && HIWORD(w) == BN_CLICKED) {
                p->close(p->keyboardClose);
                return 0;
            }
            if (HIWORD(w) == BN_SETFOCUS)
                p->reveal(HWND(l));
            if (HIWORD(w) == BN_CLICKED)
                for (auto &r : p->rows)
                    if (r.handle == HWND(l) && r.click) {
                        auto fn = r.click;
                        fn();
                        if (p->window)
                            PostMessageW(p->window, render, p->generation, 0);
                        break;
                    }
            return 0;
        case render:
            if (w == p->generation)
                p->rebuild();
            return 0;
        case mixer::updated:
            if (w == p->generation && p->audio && p->worker)
                p->receive();
            return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }
    void prepare(bool quick) {
        bool toggle = window && audio == quick;
        close();
        if (toggle)
            return;
        trigger = quick ? speaker : ai;
        audio = quick;
        ++generation;
        WNDCLASSW wc{};
        wc.lpfnWndProc = proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = L"ArgosControls";
        RegisterClassW(&wc);
        window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, wc.lpszClassName,
                                 quick ? L"Quick settings" : L"AI usage", WS_POPUP | WS_CLIPCHILDREN, 0, 0, 1,
                                 1, bar, nullptr, wc.hInstance, nullptr);
        if (!window)
            return;
        body = CreateWindowExW(WS_EX_CONTROLPARENT, wc.lpszClassName, nullptr,
                               WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN, 0, 0, 1, 1, window,
                               nullptr, wc.hInstance, nullptr);
        closeButton = CreateWindowExW(0, L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 1, 1,
                                      window, nullptr, nullptr, nullptr);
        if (!body || !closeButton)
            return close();
        SetWindowLongPtrW(window, GWLP_USERDATA, LONG_PTR(this));
        SetWindowLongPtrW(body, GWLP_USERDATA, LONG_PTR(this));
        style();
        layout();
    }
    void open(bool quick) {
        prepare(quick);
        if (!window)
            return;
        ShowWindow(window, SW_SHOW);
        if (window)
            SetForegroundWindow(window);
        if (!window)
            return;
        if (quick) {
            try {
                worker = std::make_unique<mixer::Worker>();
                if (!startWorker) {
                    close();
                    return;
                }
                startWorker(*worker, window, generation);
            } catch (...) {
                close();
                return;
            }
        }
        for (auto &r : rows)
            if (!r.key.empty()) {
                SetFocus(r.handle);
                return;
            }
        SetFocus(closeButton);
    }
};
} // namespace controls
