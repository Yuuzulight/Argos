#include "persistence/State.h"
#include "skin/IniParser.h"
#include <windows.h>
#include <charconv>
#include <string>

using namespace argos;
namespace fs = std::filesystem;

namespace {
constexpr size_t kMaxWidgets = 1024;

bool ValidName(const std::wstring& name) {
    if (name.empty() || name.size() > 255 || name.back() == L'.' || name.back() == L' ' ||
        name.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos) return false;
    for (auto c : name) if (c < 32) return false;
    return true;
}

bool ValidPosition(const WidgetState& w) {
    return w.monitor >= 0 && w.monitor < 128 &&
           w.x >= -65536 && w.x <= 65536 && w.y >= -65536 && w.y <= 65536;
}

bool Number(const IniSection& section, const char* key, int& value) {
    auto text = section.Find(key);
    if (!text) return false;
    auto end = text->data() + text->size();
    auto result = std::from_chars(text->data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

bool Flag(const IniSection& section, const char* key, bool& value) {
    auto text = section.Find(key);
    if (!text || (*text != "0" && *text != "1")) return false;
    value = *text == "1";
    return true;
}
}

std::optional<State> argos::LoadState(const fs::path& path) {
    // Classify the open itself. A separate existence check can race a lock.
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_FILE_NOT_FOUND) return State{};
        return std::nullopt;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > kMaxIniBytes) {
        CloseHandle(file);
        return std::nullopt;
    }
    std::string data(static_cast<size_t>(size.QuadPart), '\0');
    DWORD count = 0;
    bool ok = ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &count, nullptr);
    CloseHandle(file);
    if (!ok || count != data.size()) return std::nullopt;
    auto ini = ParseIni(data, kMaxWidgets);
    if (!ini.Ok()) return std::nullopt;

    State state;
    for (const auto& section : ini.sections) {
        if (section.name.compare(0, 5, "Skin:") != 0 || section.entries.size() != (section.Find("Locked") ? 7 : 6))
            return std::nullopt;
        wchar_t name[255];
        int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, section.name.data() + 5,
                                    static_cast<int>(section.name.size() - 5), name, 255);
        std::wstring key(name, n);
        WidgetState w;
        if (!ValidName(key) || (section.Find("Locked") && !Flag(section, "Locked", w.locked)) ||
             !Flag(section, "Enabled", w.enabled) ||
            !Number(section, "Monitor", w.monitor) || !Number(section, "X", w.x) ||
            !Number(section, "Y", w.y) || !Flag(section, "ClickThrough", w.clickThrough) ||
            !Flag(section, "Topmost", w.topmost) || !ValidPosition(w)) return std::nullopt;
        state.emplace(key, w);
    }
    return state;
}

bool argos::SaveState(const fs::path& path, const State& state) {
    if (state.size() > kMaxWidgets) return false;
    std::string data;
    for (const auto& [name, w] : state) {
        if (!ValidName(name) || !ValidPosition(w)) return false;
        char bytes[4 * 255];
        int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name.data(),
                                    static_cast<int>(name.size()), bytes, sizeof(bytes), nullptr, nullptr);
        if (!n) return false;
        data += "[Skin:" + std::string(bytes, n) + "]\nEnabled=" + std::to_string(w.enabled) +
                "\nMonitor=" + std::to_string(w.monitor) + "\nX=" + std::to_string(w.x) +
                "\nY=" + std::to_string(w.y) + "\nClickThrough=" + std::to_string(w.clickThrough) +
                "\nTopmost=" + std::to_string(w.topmost) + "\nLocked=" + std::to_string(w.locked) + "\n\n";
        if (data.size() > kMaxIniBytes) return false;
    }

    // Exclusive creation avoids truncating a stale file or following a link.
    auto temp = path.wstring() + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
              written == data.size() && FlushFileBuffers(file);
    if (!CloseHandle(file)) ok = false;
    if (ok && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(temp.c_str());
    return false;
}

bool Profile::Open(const fs::path& path) {
    m_path = path;
    auto loaded = LoadState(path);
    m_writable = loaded.has_value();
    m_dirty = false;
    widgets = std::move(loaded).value_or(State{});
    return m_writable;
}

bool Profile::SaveChanges() {
    // An incomplete startup snapshot remains unsafe even after unlock.
    if (!m_writable) return false;
    m_dirty = !SaveState(m_path, widgets);
    return !m_dirty;
}

bool Profile::SaveOnExit(bool hasActiveWidgets) {
    if (!hasActiveWidgets && !m_dirty) return true;
    return SaveChanges();
}
