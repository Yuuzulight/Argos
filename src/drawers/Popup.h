#pragma once
#include "Drawers.h"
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
        INPUT input[2]{};
        for (auto &event : input)
        {
            event.type = INPUT_KEYBOARD;
            event.ki.wVk = WORD(Media::controls[i].key);
        }
        input[1].ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(2, input, sizeof(INPUT));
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
    D2DContext ctx;
    DrawerController motion;
    DrawerLayout layout{};
    Calendar calendar{{2000, 1, 1}};
    System system;
    uint64_t previousIdle = 0, previousTotal = 0;
    void sample()
    {
        system = {};
        FILETIME idle{}, kernel{}, user{};
        auto ticks = [](FILETIME t) { return (uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
        if (GetSystemTimes(&idle, &kernel, &user))
        {
            auto total = ticks(kernel) + ticks(user);
            if (previousTotal && total > previousTotal)
            {
                double busy = 1. - double(ticks(idle) - previousIdle) / (total - previousTotal);
                system.percent[0] = int(100 * std::clamp(busy, 0., 1.));
            }
            previousIdle = ticks(idle);
            previousTotal = total;
        }
        MEMORYSTATUSEX mem{sizeof(mem)};
        if (GlobalMemoryStatusEx(&mem))
            system.percent[2] = mem.dwMemoryLoad;
        ULARGE_INTEGER total{}, free{};
        if (GetDiskFreeSpaceExW(nullptr, nullptr, &total, &free) && total.QuadPart)
            system.percent[3] = int(100 - 100. * free.QuadPart / total.QuadPart);
    }
    Kind kind{};
    Theme theme{};
    float dpi = 1, scale = 1, w = 0, h = 0;
    bool reduced = false;
    static constexpr float margin = 26;
    static LRESULT CALLBACK proc(HWND window, UINT msg, WPARAM key, LPARAM lp)
    {
        auto self = reinterpret_cast<Popup *>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!self)
            return DefWindowProcW(window, msg, key, lp);
        switch (msg)
        {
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
            if (key == 2 && self->kind == Kind::System && self->motion.open)
                self->sample();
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
        else if (kind == Kind::Media && media.duration > 0 && y >= 120 && y < 152 && x >= 16 && x <= 344)
            media.scrub((x - 16) / 328);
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
        if (!ctx.IsReady())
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
        ctx.BeginDraw();
        auto target = ctx.DrawingTarget();
        target->SetTransform(D2D1::Matrix3x2F::Translation(margin, margin));
        auto color = [&](unsigned rgb) { return D2D1::ColorF(rgb, alpha); };
        // Composite twenty nested silhouettes to soften the edge on a DC target.
        if (layout.shadowAlpha)
            for (int i = 20; i > 0; --i)
                ctx.FillRoundedRect({-float(i), 6.f - i, w + i, h + 6 + i}, 16.f + i, D2D1::ColorF(0, .0111f * alpha));
        ctx.FillRoundedRect({0, 0, w, h}, 16, color(theme.accent));
        float inset = 1 / dpi;
        ctx.FillRoundedRect({inset, inset, w - inset, h - inset}, 16 - inset, color(theme.background));
        target->PushAxisAlignedClip({2, 4, w - 2, h - 4}, D2D1_ANTIALIAS_MODE_ALIASED);
        target->SetTransform(D2D1::Matrix3x2F::Scale(factor(), scale) *
                             D2D1::Matrix3x2F::Translation(margin, margin - layout.scroll));
        auto font = ctx.CreateTextFormat(L"Segoe UI", 15);
        if (font)
        {
            font->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            auto label = [&](float x, float y, float width, float height, std::wstring text) {
                ctx.DrawText({x, y, x + width, y + height}, text.c_str(), font.Get(), color(theme.text));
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
                        ctx.FillRoundedRect({x + 1, y + 1, x + 39, y + 39}, 12, color(theme.accent));
                        ctx.FillRoundedRect({x + 3, y + 3, x + 37, y + 37}, 10, color(theme.background));
                    }
                    if (cell.underline)
                        ctx.FillRoundedRect({x + 10, y + 33, x + 30, y + 35}, 1, color(theme.accent));
                    label(x, y, 40, 40, std::to_wstring(cell.day));
                }
            }
            else if (kind == Kind::Media)
            {
                ctx.FillRoundedRect({16, 16, 88, 88}, 12, color(theme.accent));
                label(100, 16, 244, 36, media.title.empty() ? L"No media information" : media.title);
                label(100, 52, 244, 36, media.artist);
                auto time = [](int n) {
                    return std::to_wstring(n / 60) + (n % 60 < 10 ? L":0" : L":") + std::to_wstring(n % 60);
                };
                label(16, 94, 328, 28,
                      media.duration > 0 ? time(media.elapsed) + L" / " + time(media.duration) : L"--:-- / --:--");
                ctx.FillBar({16, 132, 344, 138}, media.duration > 0 ? float(media.elapsed) / media.duration : 0,
                            color(theme.accent), color(0x626575));
                for (int i = 0; i < 3; ++i)
                    if (GetFocus() == buttons[i])
                        ctx.FillRoundedRect({102.f + 56 * i, 193, 146.f + 56 * i, 196}, 1, color(theme.accent));
                label(102, 152, 44, 44, L"|<");
                label(158, 152, 44, 44, L"> ||");
                label(214, 152, 44, 44, L">|");
            }
            else
            {
                for (int i = 0; i < 4; i++)
                {
                    float y = 16.f + i * 52;
                    std::string name = system.labels[i], value = system.value(i);
                    label(16, y, 84, 28, {name.begin(), name.end()});
                    label(200, y, 168, 28, {value.begin(), value.end()});
                    if (system.percent[i])
                        ctx.FillBar({16, y + 34, 368, y + 40}, *system.percent[i] / 100.f, color(theme.accent),
                                    color(0x626575));
                }
            }
        }
        target->PopAxisAlignedClip();
        target->SetTransform(D2D1::Matrix3x2F::Identity());
        ctx.EndDrawAndPresent(hwnd, int((layout.bounds.left - margin) * dpi),
                              int((layout.bounds.top - margin + motion.offset(now, reduced, layout.above)) * dpi));
    }

  public:
    Media media;
    void recolor(int preset) {
        if (motion.open) {
            theme = liveTheme.preview(preset, windowsContrast());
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
    void show(HWND button, Kind type, int preset)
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
                                   GetParent(button), nullptr, wc.hInstance, nullptr);
            if (!hwnd)
                return;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)this);
            // Standard push buttons provide UI Automation names and Invoke via the Windows proxy.
            for (int i = 0; i < 3; ++i)
                buttons[i] =
                    CreateWindowExW(0, L"BUTTON", Media::controls[i].name, WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON, 0, 0,
                                    0, 0, hwnd, (HMENU)(INT_PTR)(i + 1), wc.hInstance, nullptr);
        }
        RECT pill{};
        MONITORINFO info{sizeof(info)};
        if (!GetWindowRect(button, &pill) ||
            !GetMonitorInfoW(MonitorFromWindow(button, MONITOR_DEFAULTTONEAREST), &info))
            return;
        HIGHCONTRASTW hc{sizeof(hc)};
        SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
        BOOL animate = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
        reduced = !animate;
        DWORD percent = 100, size = sizeof(percent);
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Accessibility", L"TextScaleFactor", RRF_RT_REG_DWORD,
                         nullptr, &percent, &size) != ERROR_SUCCESS)
            percent = 100;
        scale = std::clamp(percent / 100.f, 1.f, 3.f);
        dpi = GetDpiForWindow(button) / 96.f;
        auto rect = [&](RECT r) { return Rect{r.left / dpi, r.top / dpi, r.right / dpi, r.bottom / dpi}; };
        kind = type;
        bool contrast = (hc.dwFlags & HCF_HIGHCONTRASTON) || preset == 3;
        theme = liveTheme.preview(preset, contrast);
        layout = DrawerLayout::place(type, rect(pill), rect(info.rcWork), scale, contrast);
        w = layout.bounds.right - layout.bounds.left;
        h = layout.bounds.bottom - layout.bounds.top;
        if (w < 8 || h < 8 ||
            !ctx.Resize(int((w + 2 * margin) * dpi), int((h + 2 * margin) * dpi), GetDpiForWindow(button)))
            return;
        SYSTEMTIME now{};
        GetLocalTime(&now);
        calendar = Calendar({now.wYear, now.wMonth, now.wDay});
        if (kind == Kind::System)
        {
            previousTotal = 0;
            sample();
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
