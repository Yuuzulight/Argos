#pragma once
#include <filesystem>
#include <map>
#include <optional>

namespace argos {

struct WidgetState {
    bool enabled = false;
    int monitor = 0;
    int x = 0;
    int y = 0;
    bool clickThrough = false;
    bool topmost = true;
    bool locked = false;
};

// Keys are folder names, never paths to load from disk.
using State = std::map<std::wstring, WidgetState>;
// Missing files yield an empty profile. Other failures return nullopt.
std::optional<State> LoadState(const std::filesystem::path& path);
bool SaveState(const std::filesystem::path& path, const State& state);

class Profile {
public:
    State widgets;
    bool Open(const std::filesystem::path& path);
    bool SaveChanges();
    bool SaveOnExit(bool hasActiveWidgets);

private:
    std::filesystem::path m_path;
    std::optional<std::string> m_baseline;
    bool m_writable = false;
    bool m_dirty = false;
};

}
