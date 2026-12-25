#pragma once
#include <string>
#include <filesystem>
#include <set>
#include <windows.h>
namespace argos
{
class SkinWatcher
{
    std::wstring root;
    std::set<std::wstring> pendingPaths, deliveredPaths;
    ULONGLONG retry = 0;
    HANDLE directory = INVALID_HANDLE_VALUE;
    OVERLAPPED io{};
    DWORD buffer[4096]{};
    ULONGLONG due = 0;
    bool pending = false;
    void Arm()
    {
        io = {};
        pending = ReadDirectoryChangesW(directory, buffer, sizeof(buffer), TRUE,
                                        FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_FILE_NAME |
                                            FILE_NOTIFY_CHANGE_DIR_NAME,
                                        nullptr, &io, nullptr) != FALSE;
    }

    void Open()
    {
        directory =
            CreateFileW(root.c_str(), FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
        if (directory != INVALID_HANDLE_VALUE)
            Arm();
    }
  public:
    explicit SkinWatcher(const std::wstring &path) : root(path) { Open(); }
    SkinWatcher(const SkinWatcher &) = delete;
    SkinWatcher &operator=(const SkinWatcher &) = delete;
    ~SkinWatcher()
    {
        if (directory == INVALID_HANDLE_VALUE)
            return;
        if (pending)
        {
            CancelIoEx(directory, &io);
            DWORD bytes;
            GetOverlappedResult(directory, &io, &bytes, TRUE);
        }
        CloseHandle(directory);
    }
    // The last completed batch remains available throughout the manager scan.
    bool Changed(const std::wstring& registeredPath) const
    {
        for (const auto& path : deliveredPaths)
            if (!_wcsicmp(path.c_str(), registeredPath.c_str())) return true;
        return false;
    }
    bool Poll(ULONGLONG now = GetTickCount64())
    {
        if (!pending && now >= retry)
        {
            retry = now + 2000;
            if (directory != INVALID_HANDLE_VALUE) CloseHandle(directory);
            Open();
            if (pending) due = now + 150;
        }
        if (pending && WaitForSingleObject(directory, 0) == WAIT_OBJECT_0)
        {
            DWORD bytes = 0;
            if (GetOverlappedResult(directory, &io, &bytes, FALSE))
            {
                if (!bytes)
                    due = now + 150;
                for (DWORD offset = 0; offset < bytes;)
                {
                    auto &record =
                        *reinterpret_cast<FILE_NOTIFY_INFORMATION *>(reinterpret_cast<BYTE *>(buffer) + offset);
                    std::wstring name(record.FileName, record.FileNameLength / sizeof(wchar_t));
                    std::filesystem::path path(name);
                    bool ini = !_wcsicmp(path.extension().c_str(), L".ini");
                    if (ini) pendingPaths.insert((std::filesystem::path(root) / path).wstring());
                    if (ini || record.Action != FILE_ACTION_MODIFIED)
                        due = now + 150;
                    if (!record.NextEntryOffset)
                        break;
                    offset += record.NextEntryOffset;
                }
            }
            else
                due = now + 150;
            Arm();
        }
        if (!due || now < due)
            return false;
        deliveredPaths.clear();
        deliveredPaths.swap(pendingPaths);
        due = 0;
        return true;
    }
};
} // namespace argos
