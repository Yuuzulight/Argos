#define NOMINMAX
#include "Presentation.h"
#include "BarSampling.h"
#include "measures/PassiveStats.h"
#include "drawers/Popup.h"
#include "gaming/Throttle.h"
#include <shlobj.h>
#include "backdrop/Backdrop.h"
#include "measures/Desktop.h"
#include <windowsx.h>
#include <shellscalingapi.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <uxtheme.h>
#include <array>
#include <atomic>
#include <roapi.h>
#include "Recovery.h"
#include "Overlay.h"
#include "Controls.h"

namespace {
using namespace argos;
using Microsoft::WRL::ComPtr;
constexpr UINT refresh = WM_APP + 124;
constexpr UINT sampleAfterShow = WM_APP + 125;
struct Pill {
    RECT bounds;
    Measure *measure;
    Text label;
    SessionControl transport;
    int slot;
};
struct Clock : Measure {
    Text label;
    void Update() override {
        SYSTEMTIME time{};
        GetLocalTime(&time);
        wchar_t buf[16]{};
        swprintf_s(buf, L"%02u:%02u", unsigned(time.wHour), unsigned(time.wMinute));
        label = buf;
    }
    Text ValueText() const override { return label; }
    double ValueFraction() const override { return 0; }
};
std::atomic<HWND> consoleWindow{};
BOOL WINAPI consoleHandler(DWORD) {
    if (auto h = consoleWindow.load()) {
        DWORD_PTR ignored{};
        SendMessageTimeoutW(h,WM_CLOSE,0,0,SMTO_ABORTIFHUNG,2000,&ignored);
    }
    return FALSE;
}
struct Bar {
    Overlay overlay;
    controls::Panel panel;
    Replacement<> replacement;
    int mods{}, key{};
    void open(bool alerts) {
        panel.close();
        overlay.show(hwnd,alerts,prefs.theme,factory.Get(),font.Get(),scale);
    }
    void shutdown() {
        consoleWindow = nullptr;
        UnregisterHotKey(hwnd,1);
        replacement.update(false);
        panel.close();
    }
    HWND hwnd{};
    Presentation view;
    PassiveStats passive;
    drawers::Popup popup;
    drawers::SystemSampler sampler;
    drawers::LiveData pending, visible;
    Throttle throttle;
    ManagerPreferences prefs;
    std::filesystem::path settings;
    Tokens colors;
    ULONGLONG lastFrame = 0;
    void reload() {
        ManagerV2Model model;
        prefs = model.load(settings) ? model.applied() : ManagerPreferences{};
        if (mods != prefs.modifiers || key != prefs.key) {
            UnregisterHotKey(hwnd,1);
            mods = prefs.modifiers;
            key = prefs.key;
            if (!RegisterHotKey(hwnd,1,mods | MOD_NOREPEAT,key))
                OutputDebugStringW(L"Argos hotkey unavailable. Use Search on the bar.");
        }
        overlay.inbox.refresh();
        colors = liveTheme.tokens(prefs.theme, finish.contrast);
    }
    std::unique_ptr<AppBar> bar;
    Layer layer = Layer::AlwaysOnTop;
    Material material = Material::Acrylic;
    Finish finish{};
    Geometry geometry{};
    float scale = 1;
    UINT restart = RegisterWindowMessageW(L"TaskbarCreated");
    ComPtr<IDWriteFactory> write;
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteTextFormat> font;
    std::array<std::unique_ptr<Measure>, 7> sources{
        std::make_unique<Clock>(),
        BarWorkspace([this] { return tiling::backend(prefs.workspaceBackend).value_or(tiling::Backend::Auto); }),
        DesktopMeasure("ActiveWindow"),
        DesktopMeasure("AudioVolume"), DesktopMeasure("Battery"),   DesktopMeasure("Network"),
        DesktopMeasure("Media")};
    std::vector<Pill> pills, painted;
    bool arranging = false, dirty = false;
    DWRITE_TEXT_METRICS metrics(const Text &text) {
        ComPtr<IDWriteTextLayout> layout;
        DWRITE_TEXT_METRICS result{};
        if (SUCCEEDED(write->CreateTextLayout(text.data(), UINT32(text.size()), font.Get(), 65536, 4096,
                                              &layout)))
            layout->GetMetrics(&result);
        return result;
    }
    bool arrange() {
        if (arranging)
            return true;
        arranging = true;
        struct Reset {
            bool &flag;
            ~Reset() { flag = false; }
        } reset{arranging};
        MONITORINFO info{sizeof(info)};
        auto primary = PrimaryMonitor(MonitorFromPoint);
        if (!primary || !GetMonitorInfoW(primary, &info))
            return false;
        UINT dpiX{}, dpiY{};
        if (FAILED(GetDpiForMonitor(primary, MDT_EFFECTIVE_DPI, &dpiX, &dpiY)))
            dpiX = GetDpiForSystem();
        scale = dpiX / 96.f;
        DWORD percent = 100, bytes = sizeof(percent);
        if (RegGetValueW(HKEY_CURRENT_USER, LR"(Software\Microsoft\Accessibility)", L"TextScaleFactor",
                         RRF_RT_REG_DWORD, nullptr, &percent, &bytes) != ERROR_SUCCESS)
            percent = 100;
        font.Reset();
        if (FAILED(write->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_MEDIUM,
                                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                           14.f * std::clamp<DWORD>(percent, 100, 225) / 100.f, L"en-us",
                                           &font)))
            return false;
        font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        geometry = view.layout(scale, metrics(L"Ag").height * scale);
        geometry.height = std::max(geometry.height, int(scale * ((GetSystemMetrics(SM_DIGITIZER) & NID_READY) ? 48 : 32)));
        finish = Backdrop(hwnd, material);
        if (!bar->reserve(info.rcMonitor, geometry.reservation(), layer, primary))
            return false;
        update();
        return true;
    }
    unsigned desktopCount = 0;
    void update() {
        RECT client{};
        GetClientRect(hwnd, &client);
        reload();
        throttle.Poll(prefs.processes());
        BOOL animate = FALSE;
        if (!SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0)) animate = FALSE;
        sampler.sample();
        pending.system = sampler.system;
        auto now = GetTickCount64();
        pending.system.percent[1] = passive.read(0, now);
        pending.system.percent[4] = passive.read(1, now);
        barSampling::updateOthers(sources);
        auto &desktop = static_cast<WorkspaceMeasure *>(sources[1].get())->sample();
        auto &track = static_cast<MediaMeasure *>(sources[6].get())->sample();
        pending.bind(track);
        if (!desktop || desktop->active >= 10 || desktop->active >= desktop->ids.size())
            desktopCount = 0;
        else desktopCount = unsigned((std::min)(size_t(10), desktop->ids.size()));
        auto g = geometry;
        int left = g.side, right = client.right - g.side;
        std::vector<Pill> next;
        HRGN mask = CreateRectRgn(0, 0, 0, 0);
        auto alerts = overlay.inbox.read(false,true);
        bool hasAI = false, hasSound = false;
        for (int slot : {10,8,0,9,12,11,barSampling::volumeSlot,7,6,1,4,5,2}) {
            if (slot == 10 && !prefs.replaceTaskbar) continue;
            // Keep the three drawer triggers ahead of optional status pills.
            auto *source = slot >= 7 ? nullptr : sources[slot].get();
            auto cpu = pending.system.value(0);
            Text label;
            if (slot == barSampling::volumeSlot) {
                auto *audio = dynamic_cast<AudioVolumeMeasure *>(source);
                if (!audio) continue;
                barSampling::VolumeGate gate{
                    IsWindowVisible(hwnd) && !IsIconic(hwnd),
                    throttle.paused,
                    bar && bar->fullscreenApp()
                };
                label = barSampling::volumeLabel(*audio, gate,
                    right - left - 2 * g.padding, [this](const Text &text) {
                        return int(std::ceil(metrics(text).width * scale));
                    });
                if (label.empty()) continue;
            } else {
                label = source ? source->ValueText() : L"CPU " + Text(cpu.begin(), cpu.end());
            }
            int ringCount = 1;
            if (slot == 11) {
                ringCount = right-left >= 240*scale ? 3 : 1;
                label = panel.feed.title(usage::now(),ringCount == 1);
            }
            if (slot == 12) label.clear();
            if (slot == 8) label = L"Search";
            if (slot == 10) label = L"Start";
            if (slot == 9) {
                label = L"Alerts  " + std::to_wstring(alerts.unread);
                if (!alerts.items.empty() && right-left > 720*scale) {
                    auto &a = alerts.items.front();
                    label += L"  " + Ellipsize(a.app + L" / " + a.title + L"  " + a.preview,
                        [this](const Text &s){ return metrics(s).width; });
                }
            }
            if (label == L"Unavailable")
                continue;
            if (slot == 1 && desktop)
                label = WorkspaceLabel(*desktop, label, metrics(label).width, (right - left - 2 * g.padding) / scale);
            if (slot == 1 || slot == 2 || slot == 6)
                label = Ellipsize(label, [this](const Text &s) { return metrics(s).width; });
            int width = int(std::ceil(metrics(label).width * scale)) + 2 * g.padding;
            if (slot == 11) {
                width = int(scale * (20*ringCount + 20 + metrics(label).width));
                if (width > right - left) {
                    ringCount = 1;
                    width = int(scale * (40 + metrics(panel.feed.title(usage::now(), true)).width));
                }
            }
            if (slot == 12) width = geometry.height;
            if (slot == 6) width += int(44 * scale);
            if (slot == 1 && desktopCount && view.mode != Indicators::Numbers)
                width = int(scale * (view.mode == Indicators::Dots ? 17 + desktopCount * 14 : desktopCount * 24)) + 2*g.padding;
            if (width > right - left)
                continue;
            int x = (slot == 1 || slot == 2 || slot == 8 || slot == 10) ? left : right - width;
            if ((slot == 1 || slot == 2 || slot == 8 || slot == 10))
                left += width + g.gap;
            else
                right -= width + g.gap;
            RECT r{x, g.margin, x + width, g.margin + g.height};
            if (slot == 11 || slot == 12) {
                (slot == 11 ? hasAI : hasSound) = true;
                panel.place(slot == 11 ? panel.ai : panel.speaker, r, ringCount);
            }
            auto media = dynamic_cast<MediaMeasure *>(source);
            next.push_back({r, source, label, media ? media->binding() : SessionControl{}, slot});
            HRGN shape =
                CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1, g.height, g.height);
            CombineRgn(mask, mask, shape, RGN_OR);
            DeleteObject(shape);
        }
        if (!hasAI) ShowWindow(panel.ai, SW_HIDE);
        if (!hasSound) ShowWindow(panel.speaker, SW_HIDE);
        if (view.sculpted) {
            SetRectRgn(mask, 0, 0, 0, 0);
            auto group = [&](int a, int b) {
                if (b <= a) return;
                auto pts = outline(a / scale, (b - a) / scale, scale);
                HRGN region = CreatePolygonRgn(pts.data(), int(pts.size()), WINDING);
                CombineRgn(mask, mask, region, RGN_OR);
                DeleteObject(region);
            };
            group(g.side, left - g.gap);
            group(right + g.gap, client.right - g.side);
        }
        bool playing = track && track->state == Playback::Playing &&
            std::any_of(next.begin(), next.end(), [&](auto &p) { return p.measure == sources[6].get(); });
        view.update(desktopCount ? unsigned(desktop->active) : 0, playing, {!animate, throttle.paused});
        if (view.animating() && IsWindowVisible(hwnd)) {
            if (!lastFrame) lastFrame = GetTickCount64();
            SetTimer(hwnd, 2, 32, nullptr);
        } else stopFrames();
        dirty = true;
        pills.swap(next);
        if (!SetWindowRgn(hwnd, mask, FALSE))
            DeleteObject(mask);
        InvalidateRect(hwnd, nullptr, FALSE);
        if (!prefs.replaceTaskbar || !IsWindowVisible(hwnd)) replacement.update(false);
    }
    void stopFrames() {
        KillTimer(hwnd, 2);
        lastFrame = 0;
    }
    void frame() {
        if (!lastFrame) return;
        auto now = GetTickCount64();
        view.frame(double(now - lastFrame));
        lastFrame = now;
        if (!view.animating()) stopFrames();
        InvalidateRect(hwnd, nullptr, FALSE);
    }
    static D2D1_COLOR_F systemColor(int index) {
        auto c = GetSysColor(index);
        return D2D1::ColorF(GetRValue(c) / 255.f, GetGValue(c) / 255.f, GetBValue(c) / 255.f);
    }
    bool draw(HDC dc, RECT bounds) {
        ComPtr<ID2D1DCRenderTarget> target;
        auto props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        if (FAILED(factory->CreateDCRenderTarget(&props, &target)) ||
            FAILED(target->BindDC(dc, &bounds)))
            return false;
        ComPtr<ID2D1SolidColorBrush> brush;
        if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0xffffff), &brush)))
            return false;
        target->BeginDraw();
        target->Clear(D2D1::ColorF(0, 0.f));
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        auto color = [&](const char *key, int fallback = COLOR_WINDOWTEXT) -> D2D1_COLOR_F {
            if (finish.contrast) return systemColor(fallback);
            return D2D1::ColorF(std::stoul(colors.at(key), nullptr, 16) & 0xffffff);
        };
        auto ink = color("text");
        auto surface = color("surface", COLOR_WINDOW);
        auto accent = color("accent");
        if (view.sculpted) target->Clear(color("bg", COLOR_WINDOW));
        for (auto &p : pills) {
            if (p.slot == 11 || p.slot == 12) continue;
            auto r = p.bounds;
            float radius = geometry.radius() - .5f;
            auto shape = D2D1::RoundedRect(
                D2D1::RectF(r.left + .5f, r.top + .5f, r.right - .5f, r.bottom - .5f), radius, radius);
            if (!view.sculpted) {
                surface.a = prefs.theme == 3 ? 1.f : finish.alpha;
                brush->SetColor(surface);
                target->FillRoundedRectangle(shape, brush.Get());
                brush->SetColor(color("border"));
                target->DrawRoundedRectangle(shape, brush.Get(), 1.f);
            }
            auto transform = D2D1::Matrix3x2F::Scale(scale, scale);
            target->SetTransform(transform);
            float x = (r.left + geometry.padding) / scale;
            float y = (r.top + r.bottom) / (2 * scale);
            if (p.measure == sources[1].get() && desktopCount && view.mode != Indicators::Numbers) {
                for (unsigned i = 0; i < desktopCount; ++i) {
                    auto item = view.indicator(i);
                    float width = float(item.width);
                    brush->SetColor(item.emphasis >= .5 ? accent : color("muted"));
                    if (item.label) {
                        if (item.emphasis >= .5)
                            target->FillRectangle({x, y+11, x+20, y+13}, brush.Get());
                        target->DrawText(&item.label, 1, font.Get(), {x, r.top/scale, x+24, r.bottom/scale}, brush.Get());
                    } else {
                        target->FillRoundedRectangle({{x,y-3.5f,x+width,y+3.5f},3.5f,3.5f}, brush.Get());
                    }
                    x += width + (item.label ? 0 : 7);
                }
                target->SetTransform(D2D1::Matrix3x2F::Identity());
                continue;
            }
            if (p.measure == sources[6].get()) {
                auto center = D2D1::Point2F(x+9, y);
                target->SetTransform(D2D1::Matrix3x2F::Rotation(float(view.vinyl.degrees()), center) * transform);
                brush->SetColor(ink);
                target->FillEllipse({center, 9, 9}, brush.Get());
                brush->SetColor(color("accent_soft", COLOR_WINDOW));
                target->FillEllipse({center, 4, 4}, brush.Get());
                target->FillEllipse({{x+15,y}, 1, 1}, brush.Get());
                target->SetTransform(transform);
                brush->SetColor(accent);
                for (auto height : view.vinyl.heights()) {
                    float half = float(height / 2);
                    target->FillRectangle({x+22,y-half,x+24,y+half}, brush.Get());
                    x += 4;
                }
                x += 24;
            }
            brush->SetColor(ink);
            target->DrawText(p.label.c_str(), UINT32(p.label.size()), font.Get(),
                             D2D1::RectF(x, r.top / scale,
                                         r.right / scale, r.bottom / scale),
                             brush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
            target->SetTransform(D2D1::Matrix3x2F::Identity());
        }
        return SUCCEEDED(target->EndDraw());
    }
    void paint() {
        PAINTSTRUCT ps{};
        HDC dest = BeginPaint(hwnd, &ps);
        RECT r{};
        GetClientRect(hwnd, &r);
        HDC dc{};
        auto buffer = BeginBufferedPaint(dest, &r, BPBF_TOPDOWNDIB, nullptr, &dc);
        bool ok = draw(buffer ? dc : dest, r);
        if (buffer)
            ok = SUCCEEDED(EndBufferedPaint(buffer, ok)) && ok;
        // A timer may have sampled a new player before WM_PAINT runs.
        bool sampled = dirty;
        if (ok && dirty) {
            painted = pills;
            visible = pending;
            dirty = false;
            popup.publish(visible, prefs.theme, throttle.paused);
        }
        EndPaint(hwnd, &ps);
        if (sampled || !ok)
            replacement.update(ok && prefs.replaceTaskbar && IsWindowVisible(hwnd) &&
                std::any_of(painted.begin(),painted.end(),[](auto &p){return p.slot == 10;}));
    }
    void action(UINT msg, WPARAM keys, LPARAM pos) {
        panel.close();
        POINT pt{GET_X_LPARAM(pos), GET_Y_LPARAM(pos)};
        if (msg == WM_MOUSEWHEEL)
            ScreenToClient(hwnd, &pt);
        for (auto &p : painted)
            if (PtInRect(&p.bounds, pt)) {
                int wheel = msg == WM_MOUSEWHEEL ? GET_WHEEL_DELTA_WPARAM(keys) : 0;
                if (p.slot >= 8) {
                    if (wheel) return;
                    if (p.slot == 10) {
                        INPUT keys[4]{};
                        for (auto &k : keys) k.type = INPUT_KEYBOARD;
                        keys[0].ki.wVk = keys[3].ki.wVk = VK_CONTROL;
                        keys[1].ki.wVk = keys[2].ki.wVk = VK_ESCAPE;
                        keys[2].ki.dwFlags = keys[3].ki.dwFlags = KEYEVENTF_KEYUP;
                        SendInput(4,keys,sizeof(INPUT));
                    } else open(p.slot == 9);
                    return;
                }
                if (auto audio = dynamic_cast<AudioVolumeMeasure *>(p.measure)) {
                    if (audio->sample()) controls::volumeGesture(wheel, *audio);
                    break;
                }
                if (!wheel && (!p.measure || p.measure == sources[0].get() || p.measure == sources[6].get())) {
                    RECT anchor = p.bounds;
                    MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT *>(&anchor), 2);
                    auto kind = !p.measure ? drawers::Kind::System :
                        p.measure == sources[0].get() ? drawers::Kind::Calendar : drawers::Kind::Media;
                    popup.show(hwnd, kind, prefs.theme, &anchor, throttle.paused, &visible);
                    break;
                }
                if (p.transport)
                    p.transport(wheel ? wheel > 0 ? Transport::Next : Transport::Prev
                                      : Transport::PlayPause);
                break;
            }
    }
};
LRESULT CALLBACK procedure(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<Bar *>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!self)
        return DefWindowProcW(h, msg, wp, lp);
    if (msg && msg == statsMessage()) {
        self->passive.deliver(wp, lp, GetTickCount64());
        return 0;
    }
    if (msg == self->restart) {
        self->replacement.update(false);
        self->bar->explorerRestarted();
        PostMessageW(h, refresh, 0, 0);
        return 0;
    }
    switch (msg) {
    case WM_DRAWITEM:
        if (wp == controls::usageId || wp == controls::soundId) {
            auto color = [&](const char *key, int fallback) -> D2D1_COLOR_F {
                if (self->finish.contrast) return Bar::systemColor(fallback);
                return D2D1::ColorF(std::stoul(self->colors.at(key), nullptr, 16) & 0xffffff);
            };
            self->panel.draw(*reinterpret_cast<DRAWITEMSTRUCT *>(lp), self->factory.Get(), self->font.Get(),
                             self->scale, color("surface",COLOR_WINDOW), color("text",COLOR_WINDOWTEXT));
            return TRUE;
        }
        break;
    case WM_COMMAND:
        if (LOWORD(wp) == controls::usageId || LOWORD(wp) == controls::soundId) {
            self->overlay.close();
            self->popup.dismiss();
            self->panel.open(LOWORD(wp) == controls::soundId);
            return 0;
        }
        break;
    case usage::changed:
        SetTimer(h, 3, 250, nullptr);
        return 0;
    case WM_ACTIVATEAPP:
        if (!wp) self->panel.close();
        break;
    case WM_TIMECHANGE:
    case WM_POWERBROADCAST:
        self->panel.scan();
        return TRUE;
    case AppBar::callback:
        if (wp == ABN_POSCHANGED && !self->arranging)
            PostMessageW(h, refresh, 0, 0);
        else if (wp == ABN_FULLSCREENAPP && self->bar && self->bar->setFullscreen(lp != 0)) {
            if (lp != 0)
                self->panel.close();
            if (IsWindowVisible(h))
                PostMessageW(h, sampleAfterShow, 0, 0);
        }
        return 0;
    case WM_SETTINGCHANGE:
        liveTheme.notify(msg, wp);
        [[fallthrough]];
    case WM_DPICHANGED:
    case WM_DISPLAYCHANGE:
    case WM_THEMECHANGED:
    case WM_DWMCOMPOSITIONCHANGED:
        if (!self->arranging || msg == WM_DPICHANGED || msg == WM_DISPLAYCHANGE)
            PostMessageW(h, refresh, 0, 0);
        return 0;
    case refresh:
        if (!self->arrange())
            DestroyWindow(h);
        else if (self->panel.window) self->panel.layout();
        return 0;
    case WM_TIMER:
        if (wp == 3 || wp == 4) {
            KillTimer(h, wp);
            self->panel.scan();
            return 0;
        }
        if (wp == 5) self->panel.schedule();
        if ((wp == 1 || wp == 5) && self->panel.window && !self->panel.audio) {
            auto &panel = self->panel;
            auto t = usage::now();
            auto status = panel.feed.title(t) + std::to_wstring(int64_t(t / 60));
            for (auto &[key,s] : panel.feed.sources) {
                if (s.live(t)) status += key + L".";
                for (auto &q : s.quotas) if (q.reset <= t) status += q.id + L"/";
            }
            if (panel.lastStatus != status) {
                panel.lastStatus = status;
                panel.rebuild();
            }
        }
        if (!IsWindowVisible(h)) return 0;
        if (wp == 2) self->frame();
        else self->update();
        return 0;
    case WM_MOUSEWHEEL:
    case WM_LBUTTONUP:
        self->action(msg, wp, lp);
        return 0;
    case WM_MBUTTONUP:
        if (wp & MK_SHIFT)
            self->view.mode = Indicators((int(self->view.mode) + 1) % 3);
        else
            self->view.sculpted = !self->view.sculpted;
        PostMessageW(h, refresh, 0, 0);
        return 0;
    case WM_RBUTTONUP:
        DestroyWindow(h);
        return 0;
    case WM_PAINT:
        self->paint();
        return 0;
    case sampleAfterShow:
        if (IsWindowVisible(h)) self->update();
        return 0;
    case WM_SHOWWINDOW:
        if (wp) {
            SetTimer(h, 1, 1000, nullptr);
            // WM_SHOWWINDOW precedes the visible style change.
            PostMessageW(h, sampleAfterShow, 0, 0);
        } else {
            self->panel.close();
            KillTimer(h, 1);
            self->stopFrames();
            self->replacement.update(false);
        }
        break;
    case WM_HOTKEY:
        if (wp == 1) self->open(false);
        return 0;
    case WM_ENDSESSION:
        if (!wp) return 0;
        [[fallthrough]];
    case WM_CLOSE:
        self->shutdown();
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        self->shutdown();
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        self->bar.reset();
        PostQuitMessage(self->replacement.guard.exhausted ? 2 : 0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
} // namespace
int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int) {
    std::wistringstream options(args);
    std::wstring mode;
    if (options >> mode && mode == L"--recover") return recover(options);
    struct Apartment {
        HRESULT hr = RoInitialize(RO_INIT_SINGLETHREADED);
        ~Apartment() { if (SUCCEEDED(hr)) RoUninitialize(); }
    } apartment;
    Bar b;
    Text flags = args;
    b.view.configure(flags);
    PWSTR local{};
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) {
        b.settings = std::filesystem::path(local) / L"Argos" / L"settings.ini";
        CoTaskMemFree(local);
    }
    if (flags.find(L"--normal") != Text::npos)
        b.layer = Layer::Normal;
    if (flags.find(L"--bottom") != Text::npos)
        b.layer = Layer::DesktopBottom;
    if (flags.find(L"--mica") != Text::npos)
        b.material = Material::Mica;
    if (flags.find(L"--solid") != Text::npos)
        b.material = Material::None;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown **>(b.write.GetAddressOf()))) ||
        FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, b.factory.GetAddressOf())))
        return 1;
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = procedure;
    wc.lpszClassName = L"ArgosPills";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&wc))
        return 1;
    b.hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"Argos", WS_POPUP | WS_CLIPCHILDREN,
                             0, 0, 1, 1, nullptr, nullptr, instance, nullptr);
    if (!b.hwnd)
        return 1;
    b.bar = std::make_unique<AppBar>(b.hwnd);
    SetWindowLongPtrW(b.hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&b));
    b.panel.factory = b.factory.Get();
    b.panel.startWorker = [](mixer::Worker &w, HWND h, UINT gen) { w.start(h, gen); };
    b.panel.init(b.hwnd,b.settings.parent_path().parent_path());
    if (!b.arrange())
        return 1;
    consoleWindow = b.hwnd;
    SetConsoleCtrlHandler(consoleHandler,TRUE);
    BufferedPaintInit();
    ShowWindow(b.hwnd, SW_SHOWNOACTIVATE);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        // Search is already reachable via the configured global hotkey.
        if (msg.message == WM_KEYDOWN && msg.hwnd == b.overlay.hwnd && msg.wParam == VK_TAB) {
            HWND target = b.panel.visibleTrigger(GetKeyState(VK_SHIFT) < 0);
            if (IsWindowVisible(target)) {
                b.overlay.close();
                SetForegroundWindow(b.hwnd);
                SetFocus(target);
                continue;
            }
        }
        if (b.panel.key(msg)) continue;
        if (b.popup.translate(msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    SetConsoleCtrlHandler(consoleHandler,FALSE);
    b.shutdown();
    BufferedPaintUnInit();
    return b.replacement.guard.exhausted ? 2 : 0;
}
