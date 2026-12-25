#pragma once
#include <map>
#include <optional>
#include <string>

namespace argos
{
using Tokens = std::map<std::string, std::string>;
inline const std::map<std::string, Tokens> themes = [] {
    std::map<std::string, Tokens> result;
    auto add = [&](auto name, auto bg, auto surface, auto text, auto muted, auto accent, auto danger) {
        result[name] = {{"bg", bg},        {"surface", surface}, {"text", text},
                        {"muted", muted},  {"accent", accent},   {"danger", danger},
                        {"border", muted}, {"radius", "10"},     {"font", "Segoe UI"}};
    };
    add("Argos Indigo", "FF101225", "FF202442", "FFF4F5FF", "FFBCC3EB", "FFA6ADFF", "FFFF919D");
    add("Catppuccin Mocha", "FF1E1E2E", "FF313244", "FFCDD6F4", "FFBAC2DE", "FFCBA6F7", "FFF38BA8");
    add("Tokyo Night", "FF1A1B26", "FF24283B", "FFC0CAF5", "FFA9B1D6", "FF7AA2F7", "FFF7768E");
    add("High Contrast", "FF000000", "FF000000", "FFFFFFFF", "FFFFFFFF", "FFFFFF00", "FFFF9090");
    return result;
}();

inline std::optional<Tokens> appliedTheme;
inline Tokens Preset(std::string name, bool high)
{
    if (!high && appliedTheme) return *appliedTheme;
    if (high)
        name = "High Contrast";
    return themes.at(themes.count(name) ? name : "Argos Indigo");
}

// Bound substitutions even for branching cycles and oversized expansions.
inline std::optional<std::string> Expand(std::string value, const Tokens &vars)
{
    size_t pos = 0;
    int budget = 128;
    while ((pos = value.find('@', pos)) != std::string::npos)
    {
        size_t end =
            value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_", pos + 1);
        if (end == std::string::npos)
            end = value.size();
        auto it = vars.find(value.substr(pos + 1, end - pos - 1));
        if (it == vars.end())
        {
            pos = end;
            continue;
        }
        if (!budget-- || value.size() + it->second.size() - (end - pos) > 16384)
            return {};
        value.replace(pos, end - pos, it->second);
    }
    return value;
}
} // namespace argos
