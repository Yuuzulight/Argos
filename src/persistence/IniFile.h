#pragma once
#include "skin/IniParser.h"
#include <filesystem>
#include <windows.h>

namespace argos {

// Missing is distinct from empty, inaccessible, oversized or partially read.
inline bool ReadIniFile(const std::filesystem::path& path, std::optional<std::string>& bytes) {
    bytes.reset();
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(file, &size) && size.QuadPart >= 0 && size.QuadPart <= kMaxIniBytes;
    if (ok) {
        bytes.emplace(size_t(size.QuadPart), 0);
        DWORD n = 0;
        ok = ReadFile(file, bytes->data(), DWORD(bytes->size()), &n, nullptr) && n == bytes->size();
    }
    CloseHandle(file);
    return ok;
}

// Compare immediately before publication. Never replace a newly created
// file when the session started without one.
inline bool PublishIni(const std::filesystem::path& path, const std::optional<std::string>& baseline,
                       const std::string& data) {
    if (data.size() > kMaxIniBytes) return false;
    auto temp = path.wstring() + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = WriteFile(file, data.data(), DWORD(data.size()), &written, nullptr) &&
              written == data.size() && FlushFileBuffers(file);
    if (!CloseHandle(file)) ok = false;
    std::optional<std::string> current;
    DWORD flags = MOVEFILE_WRITE_THROUGH | (baseline ? MOVEFILE_REPLACE_EXISTING : 0);
    if (ok && ReadIniFile(path, current) && current == baseline &&
        MoveFileExW(temp.c_str(), path.c_str(), flags)) return true;
    DeleteFileW(temp.c_str());
    return false;
}

}
