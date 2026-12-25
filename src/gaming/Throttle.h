#pragma once
#include <windows.h>
#include <functional>
#include <shellapi.h>
#include <string>
#include <tlhelp32.h>
namespace argos
{
inline bool FullScreen()
{
    QUERY_USER_NOTIFICATION_STATE state{};
    return SUCCEEDED(SHQueryUserNotificationState(&state)) && state == QUNS_RUNNING_D3D_FULL_SCREEN;
}
inline bool Running(const std::wstring &list)
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return false;
    PROCESSENTRY32W entry{sizeof(entry)};
    bool found = false;
    for (BOOL ok = Process32FirstW(snapshot, &entry); ok && !found; ok = Process32NextW(snapshot, &entry))
    {
        for (size_t start = 0; start < list.size();)
        {
            auto end = list.find(L';', start);
            if (!_wcsicmp(entry.szExeFile, list.substr(start, end - start).c_str()))
            {
                found = true;
                break;
            }
            if (end == std::wstring::npos)
                break;
            start = end + 1;
        }
    }
    CloseHandle(snapshot);
    return found;
}
struct Throttle
{
    std::function<bool()> fullscreen = FullScreen;
    std::function<bool(const std::wstring &)> running = Running;
    bool paused = false;
    bool Poll(const std::wstring &names)
    {
        bool next = fullscreen() || running(names);
        if (next == paused)
            return false;
        paused = next;
        return true;
    }
};
} // namespace argos
