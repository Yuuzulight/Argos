#include "manager/ManagerWindow.h"
#include "measures/Measure.h"

#include "manager/Resource.h"

using namespace argos;

namespace {
constexpr float kRefreshButtonX = 12.0f;
constexpr float kRefreshButtonY = 12.0f;
constexpr float kRefreshButtonW = 88.0f;
constexpr float kRefreshButtonH = 28.0f;
constexpr float kListTop = 52.0f;
constexpr float kRowHeight = 36.0f;
constexpr float kRowLeft = 12.0f;
constexpr float kRowWidth = 296.0f;
constexpr float kToggleSize = 16.0f;
}

void ManagerWindow::SetEntries(std::vector<SkinEntry> entries) {
    m_entries = std::move(entries);
    Render();
}

void ManagerWindow::OnPaint(D2DContext& ctx, float dipWidth, float dipHeight) {
    auto format = ctx.CreateTextFormat(L"Segoe UI", 14.0f);

    if (panel.host && format) {
        const auto& p = panel.model.live();
        const auto& t = themes[p.theme];
        auto large = ctx.CreateTextFormat(L"Segoe UI", p.scale * .18f);
        ctx.FillRoundedRect({326, 76, dipWidth - 36, 184}, 16, D2D1::ColorF(t.background, p.tint / 100.f));
        if (large) ctx.DrawText({342, 82, dipWidth - 52, 132}, profiles[p.profile], large.Get(), D2D1::ColorF(t.text));
        ctx.DrawText({342, 136, dipWidth - 52, 180}, t.name, format.Get(), D2D1::ColorF(t.accent));
        if (auto& e = panel.model.strip()) {
            auto message = L"Line " + std::to_wstring(e->line) + L"  " + e->field + L"  " + e->expected;
            ctx.DrawText({326, 420, dipWidth - 24, 510}, message.c_str(), format.Get(), D2D1::ColorF(0x981515));
        }
        if (panel.edit.enabled) {
            for (auto x : panel.edit.guides(326, 874))
                ctx.FillRoundedRect({float(x), 570, float(x+1), dipHeight}, 0, D2D1::ColorF(0x404080));
        }
    }
    D2D1_RECT_F refreshRect{ kRefreshButtonX, kRefreshButtonY,
                             kRefreshButtonX + kRefreshButtonW, kRefreshButtonY + kRefreshButtonH };
    ctx.FillRoundedRect(refreshRect, 4.0f, D2D1::ColorF(0.30f, 0.30f, 0.32f));
    if (format) {
        ctx.DrawText(refreshRect, L"Refresh", format.Get(), D2D1::ColorF(D2D1::ColorF::White));
    }

    for (size_t i = 0; i < m_entries.size(); ++i) {
        const SkinEntry& entry = m_entries[i];
        float rowTop = kListTop + static_cast<float>(i) * kRowHeight;
        if (rowTop + kRowHeight > dipHeight) break; // v1 has no scrolling -- see class comment

        D2D1_RECT_F toggleRect{ kRowLeft, rowTop + (kRowHeight - kToggleSize) / 2.0f,
                                 kRowLeft + kToggleSize, rowTop + (kRowHeight - kToggleSize) / 2.0f + kToggleSize };
        D2D1_COLOR_F toggleColor = entry.loadFailed ? D2D1::ColorF(0.80f, 0.25f, 0.25f)
                                  : entry.enabled   ? D2D1::ColorF(0.35f, 0.70f, 0.40f)
                                                     : D2D1::ColorF(0.45f, 0.45f, 0.47f);
        ctx.FillRoundedRect(toggleRect, 3.0f, toggleColor);

        std::wstring label = entry.name;
        if (!entry.loadError.empty()) label += L" [details]";
        if (entry.loadFailed) {
            label += L" (failed to load)";
        } else if (entry.enabled) {
            label += L" (enabled)";
        }
        if (format) {
            D2D1_RECT_F labelRect{ kRowLeft + kToggleSize + 10.0f, rowTop,
                                    kRowLeft + kRowWidth, rowTop + kRowHeight };
            ctx.DrawText(labelRect, label.c_str(), format.Get(), D2D1::ColorF(D2D1::ColorF::Black));
        }
    }
}

void ManagerWindow::OnLButtonUp(float dipX, float dipY) {
    if (dipX >= kRefreshButtonX && dipX <= kRefreshButtonX + kRefreshButtonW &&
        dipY >= kRefreshButtonY && dipY <= kRefreshButtonY + kRefreshButtonH) {
        if (onRefreshRequested) onRefreshRequested();
        return;
    }
    for (size_t i = 0; i < m_entries.size(); ++i) {
        float rowTop = kListTop + static_cast<float>(i) * kRowHeight;
        if (dipY >= rowTop && dipY < rowTop + kRowHeight &&
            dipX >= kRowLeft && dipX <= kRowLeft + kRowWidth) {
            if(dipX>kRowLeft+kToggleSize && !m_entries[i].loadError.empty()){
                MessageBoxW(Handle(),ToWide(m_entries[i].loadError).c_str(),L"Skin diagnostics",MB_OK);
                return;
            }
            if (onToggleRequested) onToggleRequested(i);
            return;
        }
    }
}

namespace {
constexpr UINT kTrayMessage = WM_APP + 1;
enum Command : UINT { OpenManager = 1, Reload, Login, Exit };
}

void ManagerWindow::Open() {
    ShowWindow(Handle(), SW_RESTORE);
    SetForegroundWindow(Handle());
}

void ManagerWindow::StartTray(AutoStart& startup, bool hidden) {
    m_startup = &startup;
    m_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    m_icon.cbSize = sizeof(m_icon);
    m_icon.hWnd = Handle();
    m_icon.uID = 1;
    m_icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    m_icon.uCallbackMessage = kTrayMessage;
    auto icon = [](int metric) {
        int size = GetSystemMetrics(metric);
        auto handle = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),
            MAKEINTRESOURCEW(IDI_ARGOS), IMAGE_ICON, size, size, LR_SHARED));
        return handle ? handle : LoadIconW(nullptr, IDI_APPLICATION);
    };
    m_icon.hIcon = icon(SM_CXSMICON);
    SendMessageW(Handle(), WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(m_icon.hIcon));
    SendMessageW(Handle(), WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon(SM_CXICON)));
    wcscpy_s(m_icon.szTip, L"Argos");
    m_inTray = Shell_NotifyIconW(NIM_ADD, &m_icon) != FALSE;
    if (!hidden || !m_inTray) ShowWindow(Handle(), SW_SHOWNOACTIVATE);
}

void ManagerWindow::ShowMenu() {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, OpenManager, L"Open manager");
    AppendMenuW(menu, MF_STRING, Reload, L"Reload skins");
    auto enabled = m_startup->Enabled();
    AppendMenuW(menu, !enabled ? MF_GRAYED : *enabled ? MF_CHECKED : MF_STRING,
                Login, L"Start at login");
    if (onBuildWidgetMenu) onBuildWidgetMenu(menu);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, Exit, L"Exit");

    POINT cursor{};
    GetCursorPos(&cursor);
    SetForegroundWindow(Handle());
    UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                  cursor.x, cursor.y, 0, Handle(), nullptr);
    PostMessageW(Handle(), WM_NULL, 0, 0);
    DestroyMenu(menu);
    switch (command) {
    case 0: break;
    case OpenManager: Open(); break;
    case Reload: onRefreshRequested(); break;
    case Login:
        if (!m_startup->Toggle()) MessageBeep(MB_ICONERROR);
        break;
    case Exit: DestroyWindow(Handle()); break;
    default:
        if (onWidgetCommand) onWidgetCommand(command);
    }
}

LRESULT ManagerWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_COMMAND && panel.host) {
        panel.command(LOWORD(wParam), HIWORD(wParam));
        return 0;
    }
    if (msg == WM_HOTKEY && wParam == 1) {
        panel.command(SettingsPanel::Edit, BN_CLICKED);
        return 0;
    }
    if (msg == WM_GETMINMAXINFO) {
        auto limits = reinterpret_cast<MINMAXINFO*>(lParam);
        limits->ptMinTrackSize = {MulDiv(910, GetDpiForWindow(hwnd), 96), MulDiv(620, GetDpiForWindow(hwnd), 96)};
        return 0;
    }
    if (m_taskbarCreated && msg == m_taskbarCreated) {
        m_inTray = Shell_NotifyIconW(NIM_ADD, &m_icon) != FALSE;
        if (!m_inTray) ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        return 0;
    }
    if (msg == kTrayMessage && m_inTray) {
        if (lParam == WM_RBUTTONUP) ShowMenu();
        if (lParam == WM_LBUTTONUP) Open();
        return 0;
    }
    if (msg == WM_CLOSE && m_inTray) {
        ShowWindow(hwnd, SW_HIDE);
        return 0;
    }
    if(msg==WM_SETTINGCHANGE) PostMessageW(hwnd,WM_APP+78,0,0);
    if (msg == WM_QUERYENDSESSION && onSave) onSave();
    return D2DWindow::WndProc(hwnd, msg, wParam, lParam);
}

void ManagerWindow::OnDestroy() {
    if (onSave) onSave();
    if (m_inTray) Shell_NotifyIconW(NIM_DELETE, &m_icon);
    PostQuitMessage(0);
}
