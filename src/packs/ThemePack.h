#pragma once
#include "skin/IniParser.h"
#include <algorithm>
#include <istream>
#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <string>
namespace argos::packs
{
using Bundle = std::map<std::string, std::string>;
using Permissions = std::set<std::string>;
struct Manifest
{
    std::string name;
    Permissions requested;
};
inline std::string fold(std::string s)
{
    for (auto &c : s)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    return s;
}
inline bool safePath(const std::string &path)
{
    if (path == "theme.ini")
        return true;
    if (path.size() < 16 || path.size() > 95 || path.compare(0, 6, "skins/") ||
        path.compare(path.size() - 9, 9, "/skin.ini"))
        return false;
    auto stem = fold(path.substr(6, path.size() - 15));
    if (stem.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_ ") != stem.npos || stem.front() == ' ' ||
        stem.back() == ' ')
        return false;
    if (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul")
        return false;
    return !(stem.size() == 4 && (stem.substr(0, 3) == "com" || stem.substr(0, 3) == "lpt") && stem[3] >= '0' &&
             stem[3] <= '9');
}
inline constexpr size_t maxFiles = 65, maxPayload = 8 * kMaxIniBytes;
inline std::optional<Manifest> audit(const Bundle &files)
{
    if (files.size() < 2 || files.size() > maxFiles || !files.count("theme.ini"))
        return {};
    Manifest manifest;
    std::set<std::string> seen;
    size_t remaining = maxPayload;
    for (auto &[path, data] : files)
    {
        if (!safePath(path) || !seen.insert(fold(path)).second || data.size() > remaining ||
            data.find('\0') != data.npos)
            return {};
        remaining -= data.size();
        auto ini = ParseIni(data, 512);
        if (!ini.Ok())
            return {};
        if (path == "theme.ini")
        {
            auto t = ini.FindSection("Theme");
            if (!t || ini.sections.size() != 1 || t->entries.size() != 2 || !t->Find("Name") ||
                t->Find("Name")->empty() || !t->Find("Version") || *t->Find("Version") != "1")
                return {};
            manifest.name = *t->Find("Name");
            continue;
        }
        if (!ini.FindSection("Widget"))
            return {};
        for (auto &s : ini.sections)
        {
            if (fold(s.name).find("action") != std::string::npos)
                return {};
            for (auto &[key, value] : s.entries)
            {
                auto k = fold(key);
                if (k.find("action") != k.npos)
                {
                    if (k != "action" || (value != "OpenCalendar" && value != "OpenMedia" && value != "OpenSystem"))
                        return {};
                    manifest.requested.insert(value);
                }
            }
        }
    }
    return manifest;
}
// Binary streams: magic, then little-endian uint32 count, followed by
// length-prefixed path and contents. No extraction to user-controlled paths.
inline bool exportPack(std::ostream &out, const Bundle &files)
{
    if (!audit(files))
        return false;
    out.write("ARGOS1", 6);
    auto number = [&](size_t n) {
        for (int i = 0; i < 4; i++, n >>= 8)
            out.put(char(n & 255));
    };
    number(files.size());
    for (auto &[path, data] : files)
    {
        number(path.size());
        out << path;
        number(data.size());
        out << data;
    }
    return bool(out);
}
inline std::optional<Bundle> readPack(std::istream &in)
{
    char magic[6];
    if (!in.read(magic, 6) || std::string(magic, 6) != "ARGOS1")
        return {};
    auto number = [&]() {
        size_t n = 0;
        for (int i = 0; i < 4; i++)
            n |= size_t(in.get()) << (8 * i);
        return n;
    };
    size_t count = number(), remaining = maxPayload;
    if (!in || count > maxFiles)
        return {};
    Bundle files;
    while (count--)
    {
        auto n = number();
        if (!in || n > 95)
            return {};
        std::string path(n, 0);
        if (!in.read(path.data(), n) || !safePath(path) || files.count(path))
            return {};
        auto size = number();
        if (!in || size > remaining || size > kMaxIniBytes)
            return {};
        remaining -= size;
        auto &data = files[path];
        data.resize(size);
        if (!in.read(data.data(), size))
            return {};
    }
    if (in.peek() != EOF || in.bad() || !audit(files))
        return {};
    return files;
}
inline bool importPack(std::istream &in, const Permissions &approved, Bundle &active)
{
    auto candidate = readPack(in);
    if (!candidate)
        return false;
    auto manifest = audit(*candidate);
    for (auto &permission : manifest->requested)
        if (!approved.count(permission))
            return false;
    active.swap(*candidate);
    return true;
}
} // namespace argos::packs
