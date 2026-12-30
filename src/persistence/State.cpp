#include "persistence/State.h"
#include "persistence/IniFile.h"
#include "persistence/IniUpdate.h"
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

std::optional<State> DecodeState(const std::string& data) {
    if (data.find('\0') != data.npos) return std::nullopt;
    auto ini = ParseIni(data, kMaxWidgets);
    if (!ini.Ok()) return std::nullopt;

    State state;
    for (const auto& section : ini.sections) {
        if (section.name.compare(0, 5, "Skin:") != 0) continue;
        if (!UniqueFields(section, {"Enabled", "Monitor", "X", "Y", "ClickThrough", "Topmost", "Locked"}))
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

bool EncodeState(const State& state, std::string& data) {
    if (state.size() > kMaxWidgets) return false;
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

    return true;
}

bool CommitState(const fs::path& path, std::optional<std::string>& baseline, const State& state) {
    std::string data;
    if (!EncodeState(state, data)) return false;
    if (baseline) {
        auto loaded = DecodeState(*baseline);
        std::string before;
        if (!loaded || !EncodeState(*loaded, before)) return false;
        auto merged = UpdateIni(*baseline, before, data);
        if (!merged) return false;
        data = std::move(*merged);
        if (data == *baseline) return true;
    }
    if (!PublishIni(path, baseline, data)) return false;
    baseline = std::move(data);
    return true;
}
}

std::optional<State> argos::LoadState(const fs::path& path) {
    std::optional<std::string> bytes;
    if (!ReadIniFile(path, bytes)) return std::nullopt;
    return DecodeState(bytes.value_or(""));
}

bool argos::SaveState(const fs::path& path, const State& state) {
    std::optional<std::string> bytes;
    return ReadIniFile(path, bytes) && CommitState(path, bytes, state);
}

bool Profile::Open(const fs::path& path) {
    m_path = path;
    auto loaded = ReadIniFile(path, m_baseline) ? DecodeState(m_baseline.value_or("")) : std::nullopt;
    m_writable = loaded.has_value();
    m_dirty = false;
    widgets = std::move(loaded).value_or(State{});
    return m_writable;
}

bool Profile::SaveChanges() {
    // An incomplete startup snapshot remains unsafe even after unlock.
    if (!m_writable) return false;
    m_dirty = !CommitState(m_path, m_baseline, widgets);
    return !m_dirty;
}

bool Profile::SaveOnExit(bool hasActiveWidgets) {
    if (!hasActiveWidgets && !m_dirty) return true;
    return SaveChanges();
}
