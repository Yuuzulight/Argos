#include "skin/IniParser.h"
#include <istream>

namespace {

std::string Trim(const std::string& s) {
    size_t begin = s.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(begin, end - begin + 1);
}

argos::IniParseResult TooLarge() {
    return { {}, argos::IniParseError{ 0, "skin file exceeds 1 MiB" } };
}

}

argos::IniParseResult argos::ParseIni(std::istream& input, size_t maxSections) {
    std::string text;
    char chunk[8192];
    size_t lineBytes = 0;
    int lineNumber = 1;
    bool pendingCR = false;
    auto tooLong = [&]() -> IniParseResult {
        return { {}, IniParseError{ lineNumber, "INI line exceeds 16 KiB" } };
    };
    for (;;) {
        input.read(chunk, sizeof(chunk));
        const auto count = static_cast<size_t>(input.gcount());
        if (count > kMaxIniBytes - text.size() - pendingCR) return TooLarge();
        for (size_t i = 0; i < count; ++i) {
            const char c = chunk[i];
            if (pendingCR) {
                if (c != '\n') return tooLong();
                text.push_back('\r');
                pendingCR = false;
            }
            if (c == '\n') {
                ++lineNumber;
                lineBytes = 0;
            } else if (lineBytes == kMaxIniLineBytes) {
                // Hold a possible CRLF terminator even across chunk boundaries.
                if (c != '\r') return tooLong();
                pendingCR = true;
                continue;
            } else {
                ++lineBytes;
            }
            text.push_back(c);
        }
        if (input.bad() || (input.fail() && !input.eof())) {
            return { {}, IniParseError{ 0, "could not read skin file" } };
        }
        if (input.eof()) return pendingCR ? tooLong() : ParseIni(text, maxSections);
    }
}

argos::IniParseResult argos::ParseIni(const std::string& text, size_t maxSections) {
    if (text.size() > kMaxIniBytes) return TooLarge();
    IniParseResult result;
    IniSection* current = nullptr;
    size_t begin = 0;
    int lineNumber = 0;
    while (begin < text.size()) {
        ++lineNumber;
        const auto newline = text.find('\n', begin);
        auto end = newline == std::string::npos ? text.size() : newline;
        if (newline != std::string::npos && end > begin && text[end - 1] == '\r') --end;
        if (end - begin > kMaxIniLineBytes) {
            result.error = IniParseError{ lineNumber, "INI line exceeds 16 KiB" };
            return result;
        }
        std::string line = Trim(text.substr(begin, end - begin));
        begin = newline == std::string::npos ? text.size() : newline + 1;

        if (line.empty() || line[0] == ';' || line[0] == '#') {
            continue;
        }

        if (line.size() >= 2 && line.front() == '[' && line.back() == ']') {
            std::string name = Trim(line.substr(1, line.size() - 2));
            if (name.empty()) {
                result.error = IniParseError{ lineNumber, "empty section name" };
                return result;
            }
            if (result.sections.size() >= maxSections) {
                result.error = IniParseError{ lineNumber, "too many sections" };
                return result;
            }
            if (result.FindSection(name) != nullptr) {
                result.error = IniParseError{ lineNumber, "duplicate section [" + name + "]" };
                return result;
            }
            result.sections.push_back(IniSection{ name, {}, lineNumber });
            current = &result.sections.back();
            continue;
        }

        if (current == nullptr) {
            result.error = IniParseError{ lineNumber, "expected a [Section] header before this line" };
            return result;
        }

        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            result.error = IniParseError{ lineNumber, "expected key=value or a [Section] header", line };
            return result;
        }

        std::string key = Trim(line.substr(0, eq));
        std::string value = Trim(line.substr(eq + 1));
        if (key.empty()) {
            result.error = IniParseError{ lineNumber, "empty key" };
            return result;
        }
        current->lines.push_back(lineNumber);
        current->entries.emplace_back(key, value);
    }

    return result;
}
