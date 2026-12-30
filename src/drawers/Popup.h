#pragma once
#include "LiveData.h"
#include "Transient.h"
#include "engine/D2DContext.h"
#include "theme/LiveTheme.h"
#include <windowsx.h>
namespace argos::drawers
{
class Popup
{
    HWND hwnd{};
    HWND buttons[3]{};
    void invoke(int i)
    {
        if (!motion.open || kind != Kind::Media || i < 0 || i >= 3)
            return;
        presented.invoke(i);
    }
    LocalMedia localMedia;
    void resetMedia()
    {
        if (external) presented.reset();
        else localMedia.close(data, presented);
    }
    void arrangeButtons()
    {
        for (int i = 0; i < 3; ++i)
        {
            float y = 152 * scale - layout.scroll;
            if (kind != Kind::Media || y + 44 * scale <= 0 || y >= h)
            {
                ShowWindow(buttons[i], SW_HIDE);
                continue;
            }
            SetWindowPos(buttons[i], nullptr, int((margin + (102 + 56 * i) * factor()) * dpi), int((margin + y) * dpi),
                         int(44 * factor() * dpi), int(44 * scale * dpi),
                         SWP_NOACTIVATE | SWP_NOZORDER | SWP_SHOWWINDOW);
        }
    }
    Transient lifetime;
    std::optional<D2DContext> ctx;
    void hidden() {
        KillTimer(hwnd, 1);
        KillTimer(hwnd, 2);
        motion.open = false;
        motion.restore = {};
        resetMedia();
        data = LiveData{};
        ctx.reset();
        if (lifetime.hide()) PostMessageW(hwnd, Transient::idle, 0, 0);
    }
    DrawerController motion;
    DrawerLayout layout{};
    Calendar calendar{{2000, 1, 1}};
    LiveData data;
    PresentedMedia presented;
    SystemSampler sampler;
    bool external = false;
    System &system = data.system;
    Kind kind{};
    Theme theme{};
    float dpi = 1, scale = 1, w = 0, h = 0;
    bool reduced = false;
    static constexpr float margin = 26;
    DrawerAccess access;
    HWND source{};
    std::optional<RECT> anchorRect;
    int currentPreset = 0;
    bool throttled = false;
    bool refreshLayout()
    {
        HWND button = source;
        RECT pill{};
        MONITORINFO info{sizeof(info)};
        if (!GetWindowRect(button, &pill) ||
            !GetMonitorInfoW(MonitorFromWindow(button, MONITOR_DEFAULTTONEAREST), &info))
            return false;
        HIGHCONTRASTW hc{sizeof(hc)};
        std::optional<bool> high, animations;
        if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0))
            high = (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
        BOOL animate = FALSE;
        if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0))
            animations = animate != FALSE;
        if (anchorRect) pill = *anchorRect;
        DWORD percent = 100, size = sizeof(percent);
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Accessibility", L"TextScaleFactor", RRF_RT_REG_DWORD,
                         nullptr, &percent, &size) != ERROR_SUCCESS)
            percent = 100;
        scale = std::clamp(percent / 100.f, 1.f, 3.f);
        dpi = GetDpiForWindow(button) / 96.f;
        auto rect = [&](RECT r) { return Rect{r.left / dpi, r.top / dpi, r.right / dpi, r.bottom / dpi}; };
        access.refresh(layout, motion, kind, rect(pill), rect(info.rcWork), scale,
                       currentPreset == 3, throttled, high, animations);
        reduced = access.reduced;
        theme = liveTheme.preview(currentPreset, access.contrast);
        w = layout.bounds.right - layout.bounds.left;
        h = layout.bounds.bottom - layout.bounds.top;
        if (!ctx) ctx.emplace();
        if (w < 8 || h < 8 ||
            !ctx->Resize(int((w + 2 * margin) * dpi), int((h + 2 * margin) * dpi), GetDpiForWindow(button)))
            return false;
        return true;
    }
    static LRESULT CALLBACK proc(HWND window, UINT msg, WPARAM key, LPARAM lp)
    {
        auto self = reinterpret_cast<Popup *>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!self)
            return DefWindowProcW(window, msg, key, lp);
        switch (msg)
        {
        case Transient::idle:
            Transient::trim();
            return 0;
        case WM_SHOWWINDOW:
            if (!key) self->hidden();
            break;
        case WM_SETTINGCHANGE:
        case WM_THEMECHANGED:
            self->recolor(self->currentPreset);
            return 0;
        case WM_COMMAND:
            if (HIWORD(key) == BN_CLICKED)
                self->invoke(int(LOWORD(key)) - 1);
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(key) == WA_INACTIVE)
                self->close(false);
            return DefWindowProcW(window, msg, key, lp);
        case WM_KILLFOCUS:
            if (IsChild(window, (HWND)key))
                return 0;
            self->close(false);
            return 0;
        case WM_CLOSE:
            self->close(true);
            return 0;
        case WM_TIMER:
            if (!self->ctx || (key == 2 && (!self->motion.open || self->external))) return 0;
            if (key == 2 && self->kind == Kind::Media)
                self->localMedia.sample(self->data, NativeMediaReader);
            if (key == 2 && self->kind == Kind::System)
                {
                    self->sampler.sample();
                    self->system = self->sampler.system;
                }
            self->draw();
            return 0;
        case WM_MOUSEWHEEL:
            self->layout.wheel(-GET_WHEEL_DELTA_WPARAM(key) / 120.f * 48);
            self->draw();
            return 0;
        case WM_KEYDOWN:
            if (key == VK_ESCAPE)
                self->close(true);
            else
            {
                if (key == VK_NEXT || key == VK_PRIOR)
                    self->layout.wheel((key == VK_NEXT ? 1 : -1) * self->h * .8f);
                if (self->kind == Kind::Calendar)
                    self->calendar.key(int(key));
                self->draw();
            }
            return 0;
        case WM_LBUTTONUP:
            self->click(GET_X_LPARAM(lp) / self->dpi - margin,
                        GET_Y_LPARAM(lp) / self->dpi - margin + self->layout.scroll);
            return 0;
        }
        return DefWindowProcW(window, msg, key, lp);
    }
    void close(bool restore)
    {
        if (!motion.open)
            return;
        resetMedia();
        KillTimer(hwnd, 2);
        if (!restore)
            motion.restore = {};
        motion.key(VK_ESCAPE, GetTickCount64(), reduced);
        SetTimer(hwnd, 1, 16, nullptr);
        draw();
    }
    float factor() const
    {
        return (std::min)(scale, w / (kind == Kind::Calendar ? 336.f : kind == Kind::Media ? 360.f : 384.f));
    }
    void click(float x, float y)
    {
        auto f = factor();
        if (f <= 0)
            return;
        x /= f;
        y /= scale;
        if (kind == Kind::Calendar)
        {
            if (y >= 16 && y < 56 && (x < 56 || x >= 280))
                calendar.month(x < 56 ? -1 : 1);
            if (x >= 28 && x < 308 && y >= 108 && y < 348)
            {
                auto cell = calendar.grid()[int((y - 108) / 40) * 7 + int((x - 28) / 40)];
                if (cell.day)
                    calendar.selected.day = cell.day;
            }
        }
        else if (kind == Kind::Media && y >= 120 && y < 152 && x >= 16 && x <= 344)
            presented.seek((x - 16) / 328);
        else if (kind == Kind::Media && y >= 152 && y < 196)
        {
            for (int i = 0; i < 3; ++i)
                if (x >= 102 + i * 56 && x < 146 + i * 56)
                    invoke(i);
        }
        draw();
    }
    void draw()
    {
        if (!ctx || !ctx->IsReady())
            return;
        auto now = GetTickCount64();
        auto alpha = motion.opacity(now, reduced);
        if (!motion.open && !alpha)
        {
            KillTimer(hwnd, 1);
            ShowWindow(hwnd, SW_HIDE);
            return;
        }
        if (alpha == 1 && motion.open)
            KillTimer(hwnd, 1);
        arrangeButtons();
        const auto frame = data;
        ctx->BeginDraw();
        auto target = ctx->DrawingTarget();
        target->SetTransform(D2D1::Matrix3x2F::Translation(margin, margin));
        auto color = [&](unsigned rgb) { return D2D1::ColorF(rgb, alpha); };
        // Composite twenty nested silhouettes to soften the edge on a DC target.
        if (layout.shadowAlpha)
            for (int i = 20; i > 0; --i)
                ctx->FillRoundedRect({-float(i), 6.f - i, w + i, h + 6 + i}, 16.f + i, D2D1::ColorF(0, .0111f * alpha));
        ctx->FillRoundedRect({0, 0, w, h}, 16, color(theme.accent));
        float inset = 1 / dpi;
        ctx->FillRoundedRect({inset, inset, w - inset, h - inset}, 16 - inset, color(theme.background));
        target->PushAxisAlignedClip({2, 4, w - 2, h - 4}, D2D1_ANTIALIAS_MODE_ALIASED);
        target->SetTransform(D2D1::Matrix3x2F::Scale(factor(), scale) *
                             D2D1::Matrix3x2F::Translation(margin, margin - layout.scroll));
        auto font = ctx->CreateTextFormat(L"Segoe UI", 15);
        if (font)
        {
            font->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            auto label = [&](float x, float y, float width, float height, std::wstring text) {
                ctx->DrawText({x, y, x + width, y + height}, text.c_str(), font.Get(), color(theme.text));
            };
            if (kind == Kind::Calendar)
            {
                auto d = calendar.selected;
                label(16, 16, 40, 40, L"<");
                label(280, 16, 40, 40, L">");
                label(56, 16, 224, 40, std::to_wstring(d.month) + L" / " + std::to_wstring(d.year));
                auto grid = calendar.grid();
                for (int i = 0; i < 42; i++)
                {
                    float x = 28.f + i % 7 * 40, y = 108.f + i / 7 * 40;
                    if (i < 7)
                    {
                        std::string name = calendar.weekdays[i];
                        label(x, 68, 40, 40, {name.begin(), name.end()});
                    }
                    auto cell = grid[i];
                    if (!cell.day)
                        continue;
                    if (cell.outline)
                    {
                        ctx->FillRoundedRect({x + 1, y + 1, x + 39, y + 39}, 12, color(theme.accent));
                        ctx->FillRoundedRect({x + 3, y + 3, x + 37, y + 37}, 10, color(theme.background));
                    }
                    if (cell.underline)
                        ctx->FillRoundedRect({x + 10, y + 33, x + 30, y + 35}, 1, color(theme.accent));
                    label(x, y, 40, 40, std::to_wstring(cell.day));
                }
            }
            else if (kind == Kind::Media)
            {
                ctx->FillRoundedRect({16, 16, 88, 88}, 12, color(theme.accent));
                label(100, 16, 244, 36, media.title.empty() ? L"No media information" : media.title);
                label(100, 52, 244, 36, media.artist);
                label(16, 94, 328, 28, frame.timeline());
                ctx->FillBar({16, 132, 344, 138}, media.duration > 0 ? float(media.elapsed) / media.duration : 0,
                            color(theme.accent), color(0x626575));
                for (int i = 0; i < 3; ++i)
                    if (GetFocus() == buttons[i])
                        ctx->FillRoundedRect({102.f + 56 * i, 193, 146.f + 56 * i, 196}, 1, color(theme.accent));
                label(102, 152, 44, 44, L"|<");
                label(158, 152, 44, 44, L"> ||");
                label(214, 152, 44, 44, L">|");
            }
            else
            {
                for (int i = 0; i < 5; i++)
                {
                    float y = 16.f + i * 41;
                    std::string name = system.labels[i], value = system.value(i);
                    label(16, y, 84, 28, {name.begin(), name.end()});
                    label(200, y, 168, 28, {value.begin(), value.end()});
                    if (system.percent[i])
                        ctx->FillBar({16, y + 29, 368, y + 35}, *system.percent[i] / 100.f, color(theme.accent),
                                    color(0x626575));
                }
            }
        }
        target->PopAxisAlignedClip();
        target->SetTransform(D2D1::Matrix3x2F::Identity());
        bool ok = ctx->EndDrawAndPresent(hwnd, int((layout.bounds.left - margin) * dpi),
                              int((layout.bounds.top - margin + motion.offset(now, reduced, layout.above)) * dpi));
        presented.commit(frame, ok && font && alpha > 0 && motion.open && kind == Kind::Media);
    }

  public:
    void dismiss() {
        if (hwnd && IsWindowVisible(hwnd)) {
            ShowWindow(hwnd, SW_HIDE);
        }
    }
    Media &media = data.media;
    void publish(const LiveData &next, int preset, bool gaming) {
        if (!motion.open) return;
        throttled = gaming;
        external = true;
        data = next;
        recolor(preset);
    }
    void recolor(int preset) {
        if (motion.open) {
            currentPreset = preset;
            if (!refreshLayout()) {
                resetMedia();
                ShowWindow(hwnd, SW_HIDE);
                motion.open = false;
                KillTimer(hwnd, 1);
                KillTimer(hwnd, 2);
                return;
            }
            draw();
        }
    }
    ~Popup()
    {
        if (IsWindow(hwnd))
            DestroyWindow(hwnd);
    }
    bool translate(const MSG &msg)
    {
        if (!motion.open || kind != Kind::Media || msg.message != WM_KEYDOWN ||
            (msg.hwnd != hwnd && !IsChild(hwnd, msg.hwnd)))
            return false;
        int focused = msg.hwnd == hwnd ? -1 : GetDlgCtrlID(msg.hwnd) - 1;
        if (msg.wParam == VK_ESCAPE)
        {
            close(true);
            return true;
        }
        if (msg.wParam == VK_TAB)
        {
            bool reverse = GetKeyState(VK_SHIFT) < 0;
            int i = focused < 0 ? (reverse ? 2 : 0) : (focused + (reverse ? 2 : 1)) % 3;
            layout.wheel(layout.maxScroll);
            arrangeButtons();
            SetFocus(buttons[i]);
            draw();
            return true;
        }
        int i = Media::command(int(msg.wParam), focused);
        if (i < 0)
            return false;
        if (!(msg.lParam & (1LL << 30)))
            invoke(i);
        return true;
    }
    void show(HWND button, Kind type, int preset, const RECT *anchor = nullptr, bool gaming = false, const LiveData *frame = nullptr)
    {
        if (motion.open)
            close(false);
        if (!hwnd)
        {
            WNDCLASSW wc{};
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = L"ArgosDrawer";
            wc.lpfnWndProc = proc;
            wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
            RegisterClassW(&wc);
            hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW, wc.lpszClassName, L"Argos", WS_POPUP, 0, 0, 0, 0,
                                   anchor ? button : GetParent(button), nullptr, wc.hInstance, nullptr);
            if (!hwnd)
                return;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)this);
            // Standard push buttons provide UI Automation names and Invoke via the Windows proxy.
            for (int i = 0; i < 3; ++i)
                buttons[i] =
                    CreateWindowExW(0, L"BUTTON", Media::controls[i].name, WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON, 0, 0,
                                    0, 0, hwnd, (HMENU)(INT_PTR)(i + 1), wc.hInstance, nullptr);
        }
        source = button;
        anchorRect = anchor ? std::optional<RECT>(*anchor) : std::nullopt;
        kind = type;
        layout = {};
        currentPreset = preset;
        throttled = gaming;
        if (!refreshLayout()) {
            ShowWindow(hwnd, SW_HIDE);
            hidden();
            return;
        }
        lifetime.show();
        external = frame != nullptr;
        if (frame) data = *frame;
        SYSTEMTIME now{};
        GetLocalTime(&now);
        calendar = Calendar({now.wYear, now.wMonth, now.wDay});
        if (kind == Kind::Media && !external)
        {
            localMedia.sample(data, NativeMediaReader);
            SetTimer(hwnd, 2, 1000, nullptr);
        }
        if (kind == Kind::System && !external)
        {
            sampler.previousTotal = 0;
            sampler.sample();
            system = sampler.system;
            SetTimer(hwnd, 2, 1000, nullptr);
        }
        motion.key(VK_RETURN, GetTickCount64(), reduced, [button] { SetFocus(button); });
        SetTimer(hwnd, 1, 16, nullptr);
        draw();
        ShowWindow(hwnd, SW_SHOW);
        SetFocus(hwnd);
    }
};
} // namespace argos::drawers
