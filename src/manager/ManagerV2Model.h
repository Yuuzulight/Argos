#pragma once
#include "measures/TilingIpc.h"
#include "persistence/IniFile.h"
#include "persistence/IniUpdate.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <vector>
#include <windows.h>
namespace argos
{
struct Theme
{
    const wchar_t *name;
    unsigned background, text, accent;
};
inline constexpr Theme managerThemes[] = {{L"Argos Indigo", 0x15172a, 0xffffff, 0xbfc4ff},
                                   {L"Catppuccin Mocha", 0x1e1e2e, 0xcdd6f4, 0xcba6f7},
                                   {L"Tokyo Night", 0x1a1b26, 0xc0caf5, 0x7aa2f7},
                                   {L"High Contrast", 0, 0xffffff, 0xffff00},
                                   {L"Chroma (Wallpaper)", 0, 0xffffff, 0xffff00}};
inline constexpr const wchar_t *profiles[] = {L"Coding", L"Minimal Gaming", L"Linux Rice Bar"};
struct Game
{
    std::wstring name;
    bool enabled = true;
};
struct ManagerPreferences
{
    int theme = 0, scale = 100, tint = 100, profile = 0;
    std::vector<Game> games;
    bool replaceTaskbar = false;
    int modifiers = MOD_ALT, key = VK_SPACE;
    std::string workspaceBackend = "Auto";
    std::wstring processes() const
    {
        std::wstring list;
        for (auto &g : games)
            if (g.enabled)
            {
                if (!list.empty())
                    list += L';';
                list += g.name;
            }
        return list;
    }
};
struct ErrorStrip
{
    int line;
    std::wstring field, expected, target;
};
class ManagerV2Model
{
    ManagerPreferences saved, preview;
    std::optional<std::string> baseline;
    std::optional<std::pair<size_t, Game>> removed;
    std::optional<ErrorStrip> error;
    static bool valid(const ManagerPreferences &p, const std::wstring &n)
    {
        return n.size() > 4 && n.size() <= 255 && n.front() != L' ' && n.find_first_of(L"<>:/\\|?*\";") == n.npos &&
               std::none_of(n.begin(), n.end(), [](wchar_t c) { return c < 32; }) &&
               !_wcsicmp(n.c_str() + n.size() - 4, L".exe") &&
               std::none_of(p.games.begin(), p.games.end(), [&](auto &g) {
                   return CompareStringOrdinal(n.c_str(), -1, g.name.c_str(), -1, TRUE) == CSTR_EQUAL;
               });
    }
    bool fail(int line, std::wstring field, std::wstring expected, std::wstring target)
    {
        error = ErrorStrip{line, field, expected, target};
        return false;
    }

  public:
    void replacement(bool enabled) { preview.replaceTaskbar = enabled; }
    void acceptDefaults()
    {
        saved = preview;
    }
    static constexpr int width = 920, height = 680;
    const ManagerPreferences &live() const
    {
        return preview;
    }
    const ManagerPreferences &applied() const
    {
        return saved;
    }
    const auto &strip() const
    {
        return error;
    }
    bool canApply() const
    {
        return !error;
    }
    bool appearance(int theme, int scale, int tint, int profile)
    {
        if (theme < 0 || theme > 4)
            return fail(2, L"Appearance.Theme", L"Choose a theme", L"Theme");
        if (scale < 80 || scale > 200 || scale % 5)
            return fail(3, L"Appearance.Scale", L"80 to 200 in steps of 5", L"Scale");
        if (theme == 3)
            tint = 100;
        if (tint < 97 || tint > 100)
            return fail(4, L"Appearance.Tint", L"97 to 100", L"Tint");
        if (profile < 0 || profile > 2)
            return fail(6, L"Layout.Profile", L"Choose a layout", L"Layout");
        preview.theme = theme;
        preview.scale = scale;
        preview.tint = tint;
        preview.profile = profile;
        if (error && error->target != L"Games" && error->target != L"Settings")
            error.reset();
        return true;
    }
    bool add(std::wstring name)
    {
        if (!valid(preview, name) || preview.games.size() >= 256)
            return fail(int(8 + preview.games.size()), L"Gaming.App", L"Enter a unique .exe name (up to 256 apps)",
                        L"Games");
        preview.games.push_back({name});
        if (error && error->target == L"Games")
            error.reset();
        return true;
    }
    void toggle(size_t i)
    {
        auto &g = preview.games.at(i);
        g.enabled = !g.enabled;
    }
    void remove(size_t i)
    {
        removed = {{i, preview.games.at(i)}};
        preview.games.erase(preview.games.begin() + i);
    }
    bool undo()
    {
        if (!removed || preview.games.size() >= 256 || !valid(preview, removed->second.name))
            return false;
        preview.games.insert(preview.games.begin() + removed->first, removed->second);
        removed.reset();
        return true;
    }
    void revert()
    {
        preview = saved;
        error.reset();
        removed.reset();
    }
  private:
    static std::optional<std::string> encode(const ManagerPreferences& preview)
    {
        std::wostringstream s;
        s << L"[Appearance]\nTheme=" << preview.theme << L"\nScale=" << preview.scale << L"\nTint=" << preview.tint
          << L"\n[Layout]\nProfile=" << preview.profile << L"\nWorkspaceBackend="
          << preview.workspaceBackend.c_str()
          << L"\nreplace_taskbar=" << (preview.replaceTaskbar ? L"true" : L"false")
          << L"\nswitcher_modifiers=" << preview.modifiers << L"\nswitcher_key=" << preview.key << L"\n[Gaming]\n";
        for (auto &g : preview.games)
            s << L"App=" << g.enabled << L"," << g.name << L"\n";
        auto data = s.str();
        std::string bytes(data.size() * 4, 0);
        int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, data.data(), int(data.size()), bytes.data(),
                                        int(bytes.size()), nullptr, nullptr);
        if (!count) return std::nullopt;
        bytes.resize(count);
        return bytes;
    }

  public:
    bool apply(const std::filesystem::path& path)
    {
        if (error) return false;
        std::optional<std::string> disk;
        if (!ReadIniFile(path, disk))
            return fail(0, L"settings.ini", L"Cannot verify settings file. Check size and access.", L"Settings");
        if (disk) {
            ManagerV2Model check;
            if (!check.parse(*disk)) {
                error = check.error;
                return false;
            }
        }
        if (disk != baseline)
            return fail(0, L"settings.ini", L"Settings changed outside Argos. Restart to reload.", L"Settings");
        auto before = encode(saved);
        auto bytes = encode(preview);
        if (baseline && before && bytes) bytes = UpdateIni(*baseline, *before, *bytes);
        if (!before || !bytes || (bytes != baseline && !PublishIni(path, baseline, *bytes)))
            return fail(0, L"settings.ini", L"Cannot save. Check folder access and revert.", L"Settings");
        baseline = std::move(bytes);
        saved = preview;
        removed.reset();
        return true;
    }
    bool load(const std::filesystem::path &path)
    {
        std::optional<std::string> disk;
        if (!ReadIniFile(path, disk) || !disk)
            return fail(0, L"settings.ini", L"Cannot read settings file", L"Settings");
        return parse(*disk);
    }

  private:
    bool parse(const std::string &bytes)
    {
        auto ini = ParseIni(bytes, 1024);
        auto bad = [&](int line) { return fail(line, L"settings.ini", L"Check the settings file", L"Settings"); };
        if (bytes.find('\0') != bytes.npos || !ini.Ok())
            return bad(ini.error ? ini.error->line : 0);
        auto a = ini.FindSection("Appearance"), l = ini.FindSection("Layout"), g = ini.FindSection("Gaming");
        if (!a || !l || !g || !UniqueFields(*a, {"Theme", "Scale", "Tint"}) ||
            !UniqueFields(*l, {"Profile", "WorkspaceBackend", "replace_taskbar", "switcher_modifiers", "switcher_key"}))
            return bad(0);
        auto number = [](const std::string *v) {
            return v && !v->empty() && v->size() < 5 && v->find_first_not_of("0123456789") == v->npos ? std::stoi(*v)
                                                                                                      : -1;
        };
        ManagerV2Model next;
        if (auto value = l->Find("replace_taskbar")) {
            if (*value != "true" && *value != "false") return bad(l->lines.back());
            next.preview.replaceTaskbar = *value == "true";
        }
        if (auto value = l->Find("switcher_modifiers")) {
            int n = number(value);
            if (n < 1 || n > 15) return bad(l->lines.back());
            next.preview.modifiers = n;
        }
        if (auto value = l->Find("switcher_key")) {
            int n = number(value);
            if (n < 1 || n > 254) return bad(l->lines.back());
            next.preview.key = n;
        }
        if (l->Find("WorkspaceBackend"))
        {
            auto value = l->Find("WorkspaceBackend");
            if (!value || !tiling::backend(*value)) return bad(l->lines.back());
            next.preview.workspaceBackend = *value;
        }
        auto field = [&](const std::string* v, int fallback) { return v ? number(v) : fallback; };
        if (auto tint = a->Find("Tint"); tint && (number(tint) < 97 || number(tint) > 100))
            return fail(a->Line("Tint"), L"Appearance.Tint", L"97 to 100", L"Tint");
        if (!next.appearance(field(a->Find("Theme"), next.preview.theme),
                             field(a->Find("Scale"), next.preview.scale),
                             field(a->Find("Tint"), next.preview.tint),
                             field(l->Find("Profile"), next.preview.profile)))
        {
            error = next.error;
            auto section = error->target == L"Layout" ? l : a;
            auto key = error->target == L"Layout" ? L"Profile" : error->target;
            error->line = 0;
            for (size_t i = 0; i < section->entries.size(); i++)
            {
                auto &name = section->entries[i].first;
                if (std::wstring(name.begin(), name.end()) == key)
                    error->line = section->lines[i];
            }
            return false;
        }
        for (size_t i = 0; i < g->entries.size(); ++i)
        {
            const auto& [key, v] = g->entries[i];
            if (key != "App") continue;
            if (v.size() < 3 || v[1] != ',' || (v[0] != '0' && v[0] != '1'))
                return bad(g->lines[i]);
            wchar_t name[256]{};
            int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, v.data() + 2, int(v.size() - 2), name, 255);
            if (!next.add(std::wstring(name, len)))
            {
                error = next.error;
                error->line = g->lines[i];
                return false;
            }
            next.preview.games.back().enabled = v[0] == '1';
        }
        next.baseline = bytes;
        next.saved = next.preview;
        *this = std::move(next);
        return true;
    }
};
} // namespace argos
