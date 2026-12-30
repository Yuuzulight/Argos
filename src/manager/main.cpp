#define NOMINMAX
#include <windows.h>
#include <fstream>
#include "persistence/State.h"
#include "persistence/SeedSkins.h"
#include <shlobj.h>
#include <shellapi.h>
#include <algorithm>
#include <map>
#include <memory>
#include <vector>
#include "engine/MonitorUtil.h"
#include "engine/Snap.h"
#include "manager/ManagerWindow.h"
#include "manager/SkinRegistry.h"
#include "manager/SkinWidgetWindow.h"

#include "gaming/Throttle.h"
#include "watcher/SkinWatcher.h"

using namespace argos;
namespace fs = std::filesystem;

namespace {

std::wstring g_skinsDir;
std::vector<SkinEntry> g_entries;
std::vector<MonitorInfo> g_monitors;
std::map<std::wstring, std::unique_ptr<SkinWidgetWindow>> g_activeWidgets; // keyed by iniPath
Throttle g_game;
ManagerWindow* g_manager = nullptr;

std::wstring DefaultSkinsDir() {
    PWSTR path = nullptr;
    std::wstring result;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) {
        result = std::wstring(path) + L"\\Argos\\Skins";
    }
    if (path) CoTaskMemFree(path);
    return result;
}

Profile g_profile;
fs::path g_statePath;

void Log(const std::string& message) {
    if (!g_statePath.empty())
        std::ofstream(g_statePath.parent_path() / L"argos.log", std::ios::app) << message << '\n';
}

void CaptureWidgets() {
    g_monitors = EnumerateMonitors();
    for (const auto& entry : g_entries) {
        auto it = g_activeWidgets.find(entry.iniPath);
        if (it == g_activeWidgets.end()) continue;
        auto& widget = *it->second;
        auto& state = g_profile.widgets[entry.name];
        state.enabled = true;
        state.clickThrough = widget.IsClickThrough();
        state.topmost = (GetWindowLongPtrW(widget.Handle(), GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        state.locked = widget.positionLocked;
        // Temporary placement on a different display is not a user move.
        if (widget.restoredAt && widget.restoredAt->x == widget.ScreenX() &&
            widget.restoredAt->y == widget.ScreenY()) continue;
        widget.restoredAt.reset();
        POINT p{ widget.ScreenX(), widget.ScreenY() };
        int index = MonitorIndexAtPoint(g_monitors, p);
        if (index < 0) index = 0;
        if (!g_monitors.empty()) {
            p.x -= g_monitors[index].rect.left;
            p.y -= g_monitors[index].rect.top;
        }
        state.monitor = index;
        state.x = p.x;
        state.y = p.y;
    }
}

void Save() {
    CaptureWidgets();
    if (!g_statePath.empty() && !g_profile.SaveChanges())
        Log("Could not save state.ini");
}

void SetTopmost(HWND hwnd, bool topmost) {
    SetWindowPos(hwnd, topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

constexpr UINT kWidgetBase = 100;

enum WidgetAction : UINT { Lock, PassThrough, Topmost, OpenIni, ReloadSkin, Hide, ActionCount };

HMENU WidgetMenu(size_t index, const SkinWidgetWindow& widget) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return nullptr;
    UINT_PTR base = kWidgetBase + ActionCount * index;
    bool topmost = (GetWindowLongPtrW(widget.Handle(), GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    AppendMenuW(menu, widget.positionLocked ? MF_CHECKED : MF_STRING, base + Lock, L"Lock Position");
    AppendMenuW(menu, widget.IsClickThrough() ? MF_CHECKED : MF_STRING, base + PassThrough, L"Click-Through");
    AppendMenuW(menu, topmost ? MF_CHECKED : MF_STRING, base + Topmost, L"Always on Top");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, base + OpenIni, L"Open skin.ini");
    AppendMenuW(menu, MF_STRING, base + ReloadSkin, L"Reload Skin");
    AppendMenuW(menu, MF_STRING, base + Hide, L"Hide Widget");
    return menu;
}

void BuildWidgetMenu(HMENU menu) {
    for (size_t i = 0; i < g_entries.size(); ++i) {
        const auto& entry = g_entries[i];
        auto it = g_activeWidgets.find(entry.iniPath);
        if (it == g_activeWidgets.end()) continue;
        HMENU options = WidgetMenu(i, *it->second);
        if (options && !AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(options), entry.name.c_str()))
            DestroyMenu(options);
    }
}

void ToggleSkin(size_t index);

std::string Diagnostics(const SkinLoadResult& loaded) {
    std::string details;
    for(auto& d:loaded.diagnostics)
        details+=fs::path(d.file).u8string()+":"+std::to_string(d.line)+" "+d.key+" "+d.reason+"\n";
    return details.empty()?loaded.error:details;
}

void ReloadWidget(SkinEntry& entry, SkinWidgetWindow& widget) {
    // Retain the existing window and settings on a failed edit.
    auto loaded = LoadSkin(entry.iniPath, widget.Context());
    entry.loadFailed = !loaded.skin;
    entry.loadError = Diagnostics(loaded);
    if (loaded.skin) {
        auto interval = loaded.skin->widget.updateIntervalMs;
        widget.SetSkin(std::move(loaded.skin),entry.name,g_manager->Handle());
        if (!g_game.paused) {
            widget.SetUpdateTimer(interval);
            widget.OnTimer();
        }
    } else {
        Log(loaded.error);
    }
}

void WidgetCommand(UINT command) {
    if (command < kWidgetBase) return;
    size_t index = (command - kWidgetBase) / ActionCount;
    if (index >= g_entries.size()) return;
    auto& entry = g_entries[index];
    auto it = g_activeWidgets.find(entry.iniPath);
    if (it == g_activeWidgets.end()) return;
    auto& widget = *it->second;
    switch ((command - kWidgetBase) % ActionCount) {
    case Lock:
        widget.positionLocked = !widget.positionLocked;
        break;
    case PassThrough:
        widget.SetClickThrough(!widget.IsClickThrough());
        break;
    case Topmost:
        SetTopmost(widget.Handle(), !(GetWindowLongPtrW(widget.Handle(), GWL_EXSTYLE) & WS_EX_TOPMOST));
        break;
    case OpenIni:
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(widget.Handle(), L"open", entry.iniPath.c_str(),
                                                    nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
            Log("Could not open skin file");
        return;
    case ReloadSkin: {
        ReloadWidget(entry, widget);
        g_manager->SetEntries(g_entries);
        return;
    }
    case Hide:
        ToggleSkin(index);
        return;
    }
    Save();
}

// Handle the queued mouse release outside the widget WndProc so Hide can
// destroy the window without invalidating an executing member function.
bool ShowWidgetMenu(HWND hwnd) {
    for (size_t i = 0; i < g_entries.size(); ++i) {
        auto it = g_activeWidgets.find(g_entries[i].iniPath);
        if (it == g_activeWidgets.end() || it->second->Handle() != hwnd) continue;
        HMENU menu = WidgetMenu(i, *it->second);
        if (!menu) return false;
        POINT cursor{};
        GetCursorPos(&cursor);
        SetForegroundWindow(hwnd);
        UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                      cursor.x, cursor.y, 0, hwnd, nullptr);
        DestroyMenu(menu);
        WidgetCommand(command);
        return true;
    }
    return false;
}

POINT SnapDrag(const SkinWidgetWindow& widget, POINT p) {
    RECT current{};
    if (!GetWindowRect(widget.Handle(), &current)) return p;
    RECT proposed{ p.x, p.y, p.x + current.right - current.left, p.y + current.bottom - current.top };
    MONITORINFO monitor{ sizeof(MONITORINFO) };
    if (!GetMonitorInfoW(MonitorFromRect(&proposed, MONITOR_DEFAULTTONEAREST), &monitor)) return p;
    auto bounds = [](RECT r) {
        return Bounds{ int(r.left), int(r.top), int(r.right), int(r.bottom) };
    };
    std::vector<Bounds> siblings;
    for (const auto& pair : g_activeWidgets) {
        RECT rect{};
        if (pair.second.get() != &widget && GetWindowRect(pair.second->Handle(), &rect))
            siblings.push_back(bounds(rect));
    }
    auto result = SnapPosition(bounds(proposed), bounds(monitor.rcWork), siblings,
                               widget.Dpi(), (GetKeyState(VK_SHIFT) & 0x8000) != 0);
    return { result.x, result.y };
}

// Loads entry.iniPath and, on success, creates and shows its widget
// window (added to g_activeWidgets); on failure, marks the entry failed
// and leaves it out of g_activeWidgets. Always leaves entry.enabled
// consistent with whether a widget now exists for it.
void SpawnWidget(SkinEntry& entry) {
    auto widget = std::make_unique<SkinWidgetWindow>();
    // Create() needs an initial size before a skin is loaded; every v1
    // bundled skin (and this canvas convention generally) targets the
    // same 260x140 DIP canvas argos_skin_demo.exe uses (design spec
    // section 7 / docs/2026-08-22-argos-plan-03-bundled-skins.md).
    if (!widget->Create(entry.name.c_str(), 0, 0, kSkinCanvas)) {
        entry.loadFailed = true;
        entry.loadError = "failed to create widget window";
        entry.enabled = false;
        return;
    }

    SkinLoadResult loaded = LoadSkin(entry.iniPath, widget->Context());
    auto details=Diagnostics(loaded);
    if (!loaded.skin) {
        entry.loadFailed = true;
        entry.loadError = details.empty()?loaded.error:details;
        Log(loaded.error);
        entry.enabled = false;
        return; // widget destructs here (goes out of scope), nothing shown
    }

    entry.loadFailed = false;
    entry.loadError=details;
    loaded.skin->UpdateMeasures();
    int intervalMs = loaded.skin->widget.updateIntervalMs;
    int monitorIndex = loaded.skin->widget.monitorIndex;
    int x = loaded.skin->widget.x;
    int y = loaded.skin->widget.y;
    bool clickThrough = loaded.skin->widget.clickThrough;
    auto saved = g_profile.widgets.find(entry.name);
    if (saved != g_profile.widgets.end()) {
        const auto& state = saved->second;
        monitorIndex = state.monitor;
        x = state.x;
        y = state.y;
        POINT p = MonitorRelativeToVirtualDesktop(g_monitors, monitorIndex, x, y);
        if (MonitorIndexAtPoint(g_monitors, p) < 0) x = y = 0;
        clickThrough = state.clickThrough;
        widget->positionLocked = state.locked;
        SetTopmost(widget->Handle(), state.topmost);
    }
    auto dragStarted = std::make_shared<bool>(false);
    widget->snap = [self = widget.get(), dragStarted](POINT p) {
        if (!*dragStarted && g_manager->panel.edit.enabled) {
            EditMode::Layout before;
            for (auto& pair : g_activeWidgets) {
                RECT r{};
                if (!GetWindowRect(pair.second->Handle(), &r)) return SnapDrag(*self, p);
                before.push_back(r);
            }
            g_manager->panel.edit.history.push_back(std::move(before));
            *dragStarted = true;
        }
        return SnapDrag(*self, p);
    };
    widget->onMoved = [dragStarted] { *dragStarted = false; Save(); };
    widget->SetClickThrough(clickThrough);
    widget->SetSkin(std::move(loaded.skin),entry.name,g_manager->Handle());
    widget->editing = g_manager->panel.edit.enabled;
    widget->PlaceOnMonitor(g_monitors, monitorIndex, x, y);
    if (saved != g_profile.widgets.end())
        widget->restoredAt = POINT{widget->ScreenX(), widget->ScreenY()};
    widget->Render();
    widget->SetUpdateTimer(static_cast<UINT>(intervalMs));
    g_manager->panel.edit.history.clear();
    g_activeWidgets[entry.iniPath] = std::move(widget);
}

// Reconciles g_activeWidgets against g_entries' current enabled flags:
// drops widgets for entries that are gone or disabled, spawns widgets for
// entries that are enabled but don't have one yet. The single place that
// makes "what's on screen" match "what's marked enabled" -- called after
// every mutation (a toggle, or a refresh).
void SyncWidgetsToEntries() {
    for (auto it = g_activeWidgets.begin(); it != g_activeWidgets.end();) {
        auto entryIt = std::find_if(g_entries.begin(), g_entries.end(),
            [&](const SkinEntry& e) { return e.iniPath == it->first; });
        if (entryIt == g_entries.end() || !entryIt->enabled) {
            g_manager->panel.edit.history.clear();
            it = g_activeWidgets.erase(it);
        } else {
            ++it;
        }
    }
    for (auto& entry : g_entries) {
        if (!g_game.paused && entry.enabled && g_activeWidgets.find(entry.iniPath) == g_activeWidgets.end()) {
            SpawnWidget(entry);
        }
    }
}
void RefreshSkins(const SkinWatcher* changes = nullptr) {
    auto &panel = g_manager->panel;
    int preset = panel.model.applied().theme;
    if (preset) appliedTheme = liveTheme.tokens(preset, windowsContrast());
    else appliedTheme.reset();
    panel.popup.recolor(panel.model.live().theme);
    auto fresh = ScanSkinsDirectory(g_skinsDir);
    if (!fresh) return; // Keep the last complete snapshot and all live widgets.

    // Snapshot each known entry's old lastWriteTime before MergeSkinsScan
    // overwrites it in place, so a changed file can be detected below.
    std::map<std::wstring, FILETIME> oldTimes;
    for (const auto& e : g_entries) oldTimes[e.iniPath] = e.lastWriteTime;

    CaptureWidgets();
    MergeSkinsScan(g_entries, *fresh);

    for (auto& entry : g_entries) {
        auto it = oldTimes.find(entry.iniPath);
        if (it == oldTimes.end()) {
            auto saved = g_profile.widgets.find(entry.name);
            entry.enabled = saved != g_profile.widgets.end() && saved->second.enabled;
        }
        bool changed = !changes || changes->Changed((fs::path(g_skinsDir) / L"theme.ini").wstring()) ||
                       (it != oldTimes.end() &&
                       (CompareFileTime(&it->second, &entry.lastWriteTime) != 0 ||
                        (changes && changes->Changed(entry.iniPath))));
        if (changed && entry.enabled) {
            auto live = g_activeWidgets.find(entry.iniPath);
            if (live == g_activeWidgets.end()) continue;
            ReloadWidget(entry, *live->second);
        }
    }

    SyncWidgetsToEntries();
    g_manager->SetEntries(g_entries);
}

void ToggleSkin(size_t index) {
    if (index >= g_entries.size()) return;
    CaptureWidgets();
    auto& entry = g_entries[index];
    if (entry.enabled) g_profile.widgets[entry.name].enabled = false;
    entry.enabled = !entry.enabled;
    if (entry.enabled && g_game.paused) {
        auto saved = g_profile.widgets.find(entry.name);
        if (saved != g_profile.widgets.end()) saved->second.enabled = true;
    }
    SyncWidgetsToEntries();
    Save();
    g_manager->SetEntries(g_entries);
}

}

int APIENTRY wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    struct Apartment {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        ~Apartment() { if (SUCCEEDED(hr)) CoUninitialize(); }
    } apartment;
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;
    bool hidden = argc > 1 && std::wstring(argv[1]) == L"--tray";
    bool custom = argc > 1 && argv[1][0] && !hidden;
    g_skinsDir = custom ? argv[1] : DefaultSkinsDir();
    LocalFree(argv);
    if (g_skinsDir.empty()) return 1;
    wchar_t exe[32768];
    DWORD length = GetModuleFileNameW(nullptr, exe, 32768);
    if (!length || length >= 32768) return 1;
    AutoStart startup(CurrentUserRunValue(), exe);
    if (!custom) {
        // Keep one writer for the default profile for the process lifetime.
        HANDLE lock = CreateMutexW(nullptr, FALSE, L"Local\\ArgosManager");
        if (!lock || GetLastError() == ERROR_ALREADY_EXISTS) return 1;
        std::error_code ec;
        fs::create_directories(g_skinsDir, ec);
        if (ec) return 1;
        g_statePath = fs::path(g_skinsDir).parent_path() / L"state.ini";
        if (!SeedSkins(fs::path(exe).parent_path() / L"defaults" / L"skins", g_skinsDir))
            Log("Could not install all bundled skins");
        if (!g_profile.Open(g_statePath))
            Log("Could not load state.ini. Saving disabled until a successful restart.");
    }

    ManagerWindow manager;
    if (!manager.Create(L"Argos Manager", CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(920, GetDpiForSystem(), 96), MulDiv(680, GetDpiForSystem(), 96), false)) return 1;
    g_manager = &manager;
    manager.onToggleRequested = [](size_t index) { ToggleSkin(index); };
    manager.onRefreshRequested = []() { RefreshSkins(); };

    manager.onSave = []() {
        if (g_statePath.empty()) return;
        CaptureWidgets();
        if (!g_profile.SaveOnExit(!g_activeWidgets.empty()))
            Log("Could not save state.ini on exit");
    };
    manager.onBuildWidgetMenu = BuildWidgetMenu;
    manager.onWidgetCommand = WidgetCommand;
    auto& panel = manager.panel;
    panel.skinsRoot = g_skinsDir;
    panel.create(manager.Handle(), (custom ? fs::path(g_skinsDir) : g_statePath.parent_path()) / L"settings.ini");
    RegisterHotKey(manager.Handle(), 1, MOD_WIN | MOD_ALT | MOD_NOREPEAT, 'E');
    panel.layout = [&](int command) {
        if (command == SettingsPanel::Edit) {
            for (auto& pair : g_activeWidgets) {
                pair.second->editing = panel.edit.enabled;
                pair.second->Render();
            }
            return;
        }
        MONITORINFO monitor{sizeof(MONITORINFO)};
        if (!GetMonitorInfoW(MonitorFromWindow(manager.Handle(), MONITOR_DEFAULTTONEAREST), &monitor)) return;
        EditMode::Layout positions, defaults;
        EditMode::ProfileCursor cursor;
        for (auto& pair : g_activeWidgets) {
            RECT r{};
            if (!GetWindowRect(pair.second->Handle(), &r)) return;
            positions.push_back(r);
            auto origin = pair.second->DefaultPosition();
            LONG width = r.right - r.left, height = r.bottom - r.top;
            LONG x = monitor.rcWork.left + origin.x, y = monitor.rcWork.top + origin.y;
            if (command == SettingsPanel::Profile) {
                auto placed = cursor.place(monitor.rcWork, panel.model.applied().profile, width, height);
                if (!placed) {
                    // The full layout is staged before any widget moves.
                    MessageBoxW(manager.Handle(), L"These widgets do not fit on this screen. Positions are unchanged.",
                                L"Argos layout", MB_OK | MB_ICONINFORMATION);
                    return;
                }
                defaults.push_back(*placed);
                continue;
            }
            x = std::clamp(x, monitor.rcWork.left, std::max(monitor.rcWork.left, monitor.rcWork.right - width));
            y = std::clamp(y, monitor.rcWork.top, std::max(monitor.rcWork.top, monitor.rcWork.bottom - height));
            defaults.push_back({x, y, x + r.right - r.left, y + r.bottom - r.top});
        }
        if (command == SettingsPanel::Back) {
            if (!panel.edit.undo(positions) || positions.size() != g_activeWidgets.size()) return;
        } else if (command == SettingsPanel::Rescue) {
            EditMode::Layout areas;
            for (auto& display : EnumerateMonitors()) {
                MONITORINFO info{sizeof(info)};
                if (!GetMonitorInfoW(display.handle, &info)) return;
                areas.push_back(info.rcWork);
            }
            if (areas.empty()) return;
            panel.edit.rescue(positions, monitor.rcWork, areas);
        }
        else panel.edit.restoreDefaultSkin(positions, defaults);
        size_t i = 0;
        for (auto& pair : g_activeWidgets) {
            auto r = positions[i++];
            pair.second->restoredAt.reset();
            if (command == SettingsPanel::Rescue || command == SettingsPanel::Back)
                pair.second->SetBounds(r);
            else pair.second->SetPosition(r.left, r.top);
        }
        Save();
    };
    g_game.Poll(panel.model.applied().processes());
    SkinWatcher watcher(g_skinsDir);
    RefreshSkins(); // initial scan
    manager.StartTray(startup, hidden);
    UINT_PTR poll = SetTimer(nullptr, 0, g_game.paused ? 2000 : 50, nullptr);
    ULONGLONG nextGameCheck = GetTickCount64() + 2000;

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (panel.popup.translate(msg)) continue;
        if (msg.message == WM_RBUTTONUP && ShowWidgetMenu(msg.hwnd)) continue;
        if (!msg.hwnd && msg.message == WM_TIMER && msg.wParam == poll) {
            auto now = GetTickCount64();
            if (now >= nextGameCheck) {
                nextGameCheck = now + 2000;
                if (g_game.Poll(panel.model.applied().processes())) {
                    SetTimer(nullptr, poll, g_game.paused ? 2000 : 50, nullptr);
                    for (auto& pair : g_activeWidgets) pair.second->Pause(g_game.paused);
                    if (!g_game.paused) {
                        SyncWidgetsToEntries();
                        Save();
                        g_manager->SetEntries(g_entries);
                    }
                }
            }
            if (!g_game.paused) {
                if (watcher.Poll(now)) RefreshSkins(&watcher);
            }
            continue;
        }
        if(msg.hwnd==manager.Handle() && msg.message==widgetRequest){
            for(size_t i=0;i<g_entries.size();++i){
                auto& entry=g_entries[i];
                auto it=g_activeWidgets.find(entry.iniPath);
                if(it==g_activeWidgets.end() || it->second->Handle()!=reinterpret_cast<HWND>(msg.lParam)) continue;
                if(msg.wParam==1) ToggleSkin(i);
                if(msg.wParam==2) WidgetCommand(kWidgetBase+ActionCount*UINT(i)+ReloadSkin);
                if(msg.wParam==3)
                    ShellExecuteW(manager.Handle(),L"explore",fs::path(entry.iniPath).parent_path().c_str(),nullptr,nullptr,SW_SHOW);
                break;
            }
            continue;
        }
        if(msg.hwnd==manager.Handle() && msg.message==WM_APP+78) RefreshSkins();
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && IsChild(manager.Handle(), msg.hwnd)) {
            int id = GetDlgCtrlID(msg.hwnd);
            if (id >= SettingsPanel::Calendar && id <= SettingsPanel::System) {
                panel.command(id, BN_CLICKED);
                continue;
            }
        }
        if (IsChild(manager.Handle(), msg.hwnd) && IsDialogMessageW(manager.Handle(), &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    KillTimer(nullptr, poll);
    return 0;
}
