#pragma once
#include "skin/IniParser.h"
#include <algorithm>
#include <map>
#include <set>
#include <sstream>

namespace argos {

// Only the generated documents describe fields owned by this version.
// Patch changed fields in the original file so future keys, sections,
// comments and omitted defaults survive unrelated edits.
inline std::optional<std::string> UpdateIni(const std::string& original,
                                            const std::string& before,
                                            const std::string& after) {
    if (before == after) return original;
    auto disk = ParseIni(original, 1024);
    auto old = ParseIni(before, 1024);
    auto next = ParseIni(after, 1024);
    if (!disk.Ok() || !old.Ok() || !next.Ok()) return std::nullopt;

    using Values = std::map<std::string, std::vector<std::string>>;
    auto fields = [](const IniSection& section) {
        Values values;
        for (const auto& [key, value] : section.entries) values[key].push_back(value);
        return values;
    };
    std::set<int> skip;
    std::map<int, std::string> insert, replacements;
    const auto firstLF = original.find('\n', original.find('['));
    const char* newline = firstLF != std::string::npos && firstLF && original[firstLF - 1] == '\r'
                            ? "\r\n" : "\n";
    for (const auto& section : old.sections) {
        auto source = disk.FindSection(section.name);
        if (!source) return std::nullopt;
        auto dest = next.FindSection(section.name);
        if (!dest) { // Explicit removal of a widget.
            skip.insert(source->header);
            skip.insert(source->lines.begin(), source->lines.end());
            continue;
        }
        auto was = fields(section);
        auto now = fields(*dest);
        for (const auto& entry : was) now.try_emplace(entry.first);
        for (const auto& [key, values] : now) {
            if (was[key] == values) continue;
            // Keep each edited row in place, preserving indentation,
            // spacing, its actual terminator and a missing final newline.
            if (!values.empty() && values.size() == was[key].size() && source->Find(key)) {
                size_t index = 0;
                for (size_t i = 0; i < source->entries.size(); ++i) {
                    if (source->entries[i].first != key) continue;
                    if (index >= values.size()) return std::nullopt;
                    if (values[index] != was[key][index])
                        replacements[source->lines[i]] = values[index];
                    ++index;
                }
                if (index != values.size()) return std::nullopt;
                continue;
            }
            int line = source->header + 1;
            for (size_t i = 0; i < source->entries.size(); ++i) {
                if (source->entries[i].first != key) continue;
                line = source->lines[i];
                skip.insert(line);
            }
            for (const auto& value : values) insert[line] += key + "=" + value + newline;
        }
    }

    std::string result, line;
    std::istringstream input(original);
    int number = 1;
    auto append = [&](const std::string& text) {
        if (!result.empty() && result.back() != '\n') result += newline;
        result += text;
    };
    while (std::getline(input, line)) {
        if (insert.count(number)) append(insert.at(number));
        if (!skip.count(number)) {
            if (auto it = replacements.find(number); it != replacements.end()) {
                auto eq = line.find('=');
                if (eq == line.npos) return std::nullopt;
                auto begin = line.find_first_not_of(" \t\r", eq + 1);
                if (begin == line.npos) return std::nullopt;
                auto end = line.find_last_not_of(" \t\r") + 1;
                line.replace(begin, end - begin, it->second);
            }
            result += line;
            if (!input.eof()) result += '\n';
        }
        ++number;
    }
    if (insert.count(number)) append(insert.at(number));
    for (const auto& section : next.sections) {
        if (old.FindSection(section.name)) continue;
        append("[" + section.name + "]" + newline);
        for (const auto& [key, value] : section.entries) result += key + "=" + value + newline;
    }
    if (!ParseIni(result, 1024).Ok()) return std::nullopt;
    return result;
}

inline bool UniqueFields(const IniSection& section, std::initializer_list<const char*> keys) {
    for (auto key : keys)
        if (std::count_if(section.entries.begin(), section.entries.end(),
                          [&](const auto& e) { return e.first == key; }) > 1) return false;
    return true;
}

}
