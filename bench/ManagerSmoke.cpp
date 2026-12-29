#include <windows.h>
#include <string>

// Only interact with this test's Manager instance, launched in custom
// directory mode so it never loads or persists the user's widget profile.
static HWND WaitForWindow(DWORD pid, const wchar_t* type) {
    for (int i = 0; i < 100; ++i) {
        HWND hwnd = nullptr;
        while ((hwnd = FindWindowExW(nullptr, hwnd, type, nullptr))) {
            DWORD owner = 0;
            GetWindowThreadProcessId(hwnd, &owner);
            if (owner == pid && IsWindowVisible(hwnd)) return hwnd;
        }
        Sleep(50);
    }
    return nullptr;
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 1;
    std::wstring command = L"\"" + std::wstring(argv[1]) + L"\" \"" + argv[2] + L"\"";
    PROCESS_INFORMATION child{};
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    if (!CreateProcessW(argv[1], command.data(), nullptr, nullptr, FALSE, 0,
                        nullptr, nullptr, &startup, &child)) return 2;
    bool ok = false;
    if (auto manager = WaitForWindow(child.dwProcessId, L"ArgosD2DWindowClass")) {
        // First skin row, inside its toggle (20, 70 DIPs).
        UINT dpi = GetDpiForWindow(manager);
        PostMessageW(manager, WM_LBUTTONUP, 0, MAKELPARAM(MulDiv(20, dpi, 96), MulDiv(70, dpi, 96)));
        if (auto widget = WaitForWindow(child.dwProcessId, L"ArgosLayeredWindowClass")) {
            PostMessageW(manager, WM_THEMECHANGED, 0, 0);
            ok = WaitForSingleObject(child.hProcess, 1250) == WAIT_TIMEOUT &&
                 IsWindowVisible(widget) && (GetWindowLongPtrW(widget, GWL_EXSTYLE) & WS_EX_LAYERED);
        }
        PostThreadMessageW(child.dwThreadId, WM_QUIT, 0, 0);
    }
    if (WaitForSingleObject(child.hProcess, 3000) != WAIT_OBJECT_0) {
        TerminateProcess(child.hProcess, 3);
        ok = false;
    }
    DWORD code = 1;
    GetExitCodeProcess(child.hProcess, &code);
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return ok && !code ? 0 : 3;
}
