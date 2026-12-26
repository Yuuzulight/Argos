#pragma once
#include <windows.h>
#include <string>
#include <sstream>

namespace argos {
// A successful ShowWindowAsync only queues work. Keep the ownership
// marker through a later enumeration that observes the visible tray.
template<class Show, class Mark, class Clear>
bool restoreTray(bool queued, bool visible, Show show, Mark mark, Clear clear) {
    if (queued && visible) return clear();
    if (show()) mark();
    return false;
}
template<class Pass, class Pause>
void restoreUntilConfirmed(Pass pass, Pause pause) {
    for (DWORD delay = 25; !pass(); delay = delay < 1000 ? delay * 2 : 1000)
        pause(delay > 1000 ? 1000 : delay);
}
// The parent cannot rely on a thread surviving shutdown. Keep the helper
// armed during this synchronous pass so it can still cover a parent crash.
inline constexpr unsigned closeAttempts = 10;
inline constexpr ULONGLONG closeBudgetMs = 1500;
template<class Pass, class Now, class Pause>
bool restoreBeforeExit(Pass pass, Now now, Pause pause) {
    const auto deadline = now() + closeBudgetMs;
    DWORD delay = 25;
    for (unsigned attempt = 0; attempt < closeAttempts; ++attempt) {
        if (now() >= deadline) break;
        bool confirmed = pass(deadline);
        auto current = now();
        if (confirmed) return current <= deadline;
        if (current >= deadline || attempt + 1 == closeAttempts) break;
        auto remaining = deadline - current;
        pause(remaining < delay ? DWORD(remaining) : delay);
        if (delay < 200) delay *= 2;
    }
    return false;
}
// Only visible taskbars acquire our property. It dies with the HWND, so a
// recycled handle cannot accidentally be restored after Explorer restarts.
struct Taskbars {
    std::wstring token;
    bool hiding = false, pending = false;
    ULONGLONG deadline = 0;
    bool expired() const { return deadline && GetTickCount64() >= deadline; }
    static BOOL CALLBACK visit(HWND h, LPARAM param) {
        auto &self = *reinterpret_cast<Taskbars *>(param);
        if (self.expired()) return FALSE;
        auto key = self.token.c_str();
        if (!self.hiding) {
            if (auto owned = GetPropW(h,key)) {
                if (!restoreTray(owned == HANDLE(2), IsWindowVisible(h) != FALSE,
                        [&]{ return !self.expired() && ShowWindowAsync(h,SW_SHOWNOACTIVATE); },
                        [&]{ SetPropW(h,key,HANDLE(2)); },
                        [&]{ return RemovePropW(h,key) != nullptr; }))
                    self.pending = true;
            }
            return TRUE;
        }
        wchar_t name[80]{};
        GetClassNameW(h, name, 80);
        if (wcscmp(name,L"Shell_TrayWnd") && wcscmp(name,L"Shell_SecondaryTrayWnd")) return TRUE;
        DWORD pid{}, shell{};
        GetWindowThreadProcessId(h, &pid);
        GetWindowThreadProcessId(GetShellWindow(), &shell);
        if (pid && pid == shell && IsWindowVisible(h) && SetPropW(h,key,HANDLE(1)))
            ShowWindowAsync(h, SW_HIDE);
        return TRUE;
    }
    bool apply(bool hide, ULONGLONG until = 0) {
        deadline = until;
        hiding = hide;
        pending = false;
        return EnumWindows(visit, reinterpret_cast<LPARAM>(this)) && !pending;
    }
};
inline int recover(std::wistringstream &args) {
    DWORD pid{};
    Taskbars bars;
    if (!(args >> pid >> bars.token) || bars.token.find(L"ArgosRecovery-") != 0) return 1;
    auto parent = OpenProcess(SYNCHRONIZE, FALSE, pid);
    auto stop = OpenEventW(SYNCHRONIZE, FALSE, bars.token.c_str());
    auto ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, (bars.token + L"-ready").c_str());
    BOOL inJob = TRUE;
    if (!IsProcessInJob(GetCurrentProcess(),nullptr,&inJob) || inJob) return 1;
    if (!parent || !stop || !ready || !SetEvent(ready)) return 1;
    HANDLE waits[]{parent,stop};
    WaitForMultipleObjects(2,waits,FALSE,INFINITE);
    restoreUntilConfirmed([&]{ return bars.apply(false); }, Sleep);
    return 0; // Standalone process exits here, closing all three handles.
}
struct Watchdog {
    Taskbars bars;
    HANDLE process{}, stop{};
    bool exhausted = false, attemptedHide = false;
    bool alive() const { return process && WaitForSingleObject(process,0) == WAIT_TIMEOUT; }
    bool arm() {
        if (exhausted) return false; // Never overwrite an unresolved ownership token.
        wchar_t exe[32768]{};
        auto n = GetModuleFileNameW(nullptr,exe,32768);
        if (!n || n >= 32768) return false;
        auto pid = std::to_wstring(GetCurrentProcessId());
        bars.token = L"ArgosRecovery-" + pid + L"-" + std::to_wstring(GetTickCount64());
        stop = CreateEventW(nullptr,TRUE,FALSE,bars.token.c_str());
        if (!stop || GetLastError() == ERROR_ALREADY_EXISTS) return false;
        auto ready = CreateEventW(nullptr,TRUE,FALSE,(bars.token + L"-ready").c_str());
        if (!ready) return false;
        bool fresh = GetLastError() != ERROR_ALREADY_EXISTS;
        STARTUPINFOW startup{sizeof(startup)};
        PROCESS_INFORMATION child{};
        auto cmd = L"\"" + std::wstring(exe) + L"\" --recover " + pid + L" " + bars.token;
        // A job that kills all children on parent exit defeats independent recovery.
        BOOL inJob = TRUE;
        DWORD flags = CREATE_NO_WINDOW;
        if (!IsProcessInJob(GetCurrentProcess(),nullptr,&inJob) || inJob)
            flags |= CREATE_BREAKAWAY_FROM_JOB;
        if (fresh && CreateProcessW(exe,cmd.data(),nullptr,nullptr,FALSE,flags,
                                    nullptr,nullptr,&startup,&child)) {
            CloseHandle(child.hThread);
            process = child.hProcess;
        }
        HANDLE waits[]{ready,process};
        bool ok = process && WaitForMultipleObjects(2,waits,FALSE,2500) == WAIT_OBJECT_0;
        CloseHandle(ready);
        return ok;
    }
    void hide() {
        attemptedHide = true;
        bars.apply(true);
    }
    void release() {
        releaseWith([&](ULONGLONG until){ return bars.apply(false,until); }, GetTickCount64, Sleep);
    }
    template<class Pass, class Now, class Pause>
    void releaseWith(Pass pass, Now now, Pause pause) {
        if (attemptedHide) {
            attemptedHide = false;
            exhausted = !restoreBeforeExit(pass,now,pause);
            if (exhausted)
                OutputDebugStringW(L"Argos: taskbar restoration unconfirmed after bounded retries; replacement disabled.\n");
        }
        if (process) {
            // No process wait or thread creation on the close path. A surviving
            // helper independently checks any outstanding markers on stop/exit.
            SetEvent(stop);
            CloseHandle(process);
            process = nullptr;
        }
        if (stop) CloseHandle(stop);
        stop = nullptr;
    }
};
template<class Backend = Watchdog> struct Replacement {
    Backend guard;
    bool active = false, failed = false;
    Replacement() = default;
    Replacement(const Replacement &) = delete;
    ~Replacement() { update(false); }
    void update(bool enable) {
        if (!enable) {
            if (active) guard.release();
            active = failed = false;
            return;
        }
        if (failed) return;
        if ((!active && !guard.arm()) || !guard.alive()) {
            guard.release();
            active = false;
            failed = true;
            return;
        }
        active = true;
        guard.hide();
        if (!guard.alive()) {
            guard.release();
            active = false;
            failed = true;
        }
    }
};
} // namespace argos
