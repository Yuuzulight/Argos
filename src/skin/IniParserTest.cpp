#include "skin/IniParser.h"
#include <cassert>
#include <cstdio>
#include <sstream>

using namespace argos;

int main() {
    {
        std::string text(kMaxIniBytes, '\n');
        std::istringstream exact(text);
        assert(ParseIni(exact).Ok());
        text += '\n';
        std::istringstream oversized(text);
        auto result = ParseIni(oversized);
        assert(result.error && result.error->line == 0);
        assert(!ParseIni(text).Ok());
        std::istringstream broken;
        broken.setstate(std::ios::badbit);
        assert(!ParseIni(broken).Ok());
    }
    {
        const auto text = "[Widget]\r\nX=" + std::string(kMaxIniLineBytes - 2, 'x');
        assert(ParseIni(text).Ok());
        assert(ParseIni(text + "\r\n").Ok());
        auto result = ParseIni(text + "x");
        assert(result.error && result.error->line == 2);
        assert(!ParseIni(text + "x\r\n").Ok());
    }

    // Valid: sections, key=value, comments, blank lines.
    {
        auto result = ParseIni(
            "; comment\n"
            "[Widget]\n"
            "X=40\n"
            "Y=40\n"
            "\n"
            "# also a comment\n"
            "[MeasureClock]\n"
            "Measure=Clock\n");
        assert(result.Ok());
        assert(result.sections.size() == 2);
        assert(result.sections[0].name == "Widget");
        assert(*result.sections[0].Find("X") == "40");
        assert(result.sections[0].Find("Missing") == nullptr);
        assert(result.FindSection("MeasureClock") != nullptr);
        assert(*result.FindSection("MeasureClock")->Find("Measure") == "Clock");
    }

    // Error: key=value before any section header.
    {
        auto result = ParseIni("X=40\n");
        assert(!result.Ok());
        assert(result.error->line == 1);
    }

    // Error: line inside a section that isn't key=value.
    {
        auto result = ParseIni("[Widget]\nnotakeyvalue\n");
        assert(!result.Ok());
        assert(result.error->line == 2);
    }

    // Error: duplicate section name.
    {
        auto result = ParseIni("[Widget]\nX=1\n[Widget]\nY=2\n");
        assert(!result.Ok());
        assert(result.error->line == 3);
    }

    // Error: empty section name.
    {
        auto result = ParseIni("[]\n");
        assert(!result.Ok());
        assert(result.error->line == 1);
    }

    // Error: empty key.
    {
        auto result = ParseIni("[Widget]\n=value\n");
        assert(!result.Ok());
        assert(result.error->line == 2);
    }

    printf("IniParser: all checks passed\n");
    return 0;
}
