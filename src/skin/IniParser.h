#pragma once
#include <iosfwd>
#include <string>
#include <vector>
#include <optional>

namespace argos {

// One `[Section]` block: its name and its `key=value` entries, in the
// order they appeared in the file.
struct IniSection {
    std::string name;
    std::vector<std::pair<std::string, std::string>> entries;

    int header=0;
    std::vector<int> lines;
    int Line(const std::string& key) const {
        for (size_t i=0;i<lines.size();++i)
            if (entries[i].first==key) return lines[i];
        return header;
    }

    // Returns nullptr if key isn't present in this section.
    const std::string* Find(const std::string& key) const {
        for (const auto& kv : entries) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }
};

struct IniParseError {
    int line;
    std::string message;
    std::string key;
};

struct IniParseResult {
    std::vector<IniSection> sections;
    std::optional<IniParseError> error;

    bool Ok() const { return !error.has_value(); }

    // Returns nullptr if no section with this name exists.
    const IniSection* FindSection(const std::string& name) const {
        for (const auto& s : sections) {
            if (s.name == name) return &s;
        }
        return nullptr;
    }
};

inline constexpr size_t kMaxIniBytes = 1024 * 1024;
inline constexpr size_t kMaxIniLineBytes = 16 * 1024; // excludes LF or CRLF

// Stream read and file size errors use line zero.
IniParseResult ParseIni(std::istream& input, size_t maxSections = kMaxIniBytes);

// Parses INI-style text: `[Section]` headers, `key=value` entries, full-line
// `;` or `#` comments, blank lines ignored (every line is trimmed of
// leading/trailing whitespace first). Stops at the first malformed line --
// a non-blank/non-comment line before any `[Section]` header, a line inside
// a section that's neither `[Section]` nor `key=value`, or a duplicate
// section name -- and reports it via IniParseResult::error rather than
// throwing: a skin's config is untrusted, hand-edited input, so a bad line
// is a data problem for the caller to surface, not a crash.
IniParseResult ParseIni(const std::string& text, size_t maxSections = kMaxIniBytes);

}
