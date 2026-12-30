#include "persistence/IniUpdate.h"
#include <cassert>

using namespace argos;

int main() {
    const std::string before = "[Appearance]\nTheme=2\nScale=125\nTint=98\n"
        "[Layout]\nProfile=1\nWorkspaceBackend=Komorebi\nreplace_taskbar=false\n"
        "switcher_modifiers=1\nswitcher_key=32\n[Gaming]\nApp=0,Game.exe\n";
    auto after = before;
    after.replace(after.find("Theme=2"), 7, "Theme=1");

    // The Windows fixture is written in text mode. Only the theme digit
    // may change, including when the source has mixed line endings.
    for (std::string eol : {"\r\n", "\n"}) {
        auto file = "; keep this comment\r\n[Appearance]" + eol + "Theme=2" + eol +
            "Scale=125\r\nTint=98\r\n[Layout]\r\nProfile=1\r\nWorkspaceBackend=Komorebi\r\n"
            "[Gaming]\r\nApp=0,Game.exe\r\n[Extra]\r\nKeep=yes\r\n";
        auto expected = file;
        expected.replace(expected.find("Theme=2"), 7, "Theme=1");
        assert(UpdateIni(file, before, after) == expected);
        assert(UpdateIni(expected, after, before) == file);
    }
    assert(UpdateIni("[Appearance]\r\n  Theme = 2  ", "[Appearance]\nTheme=2\n",
                     "[Appearance]\nTheme=1\n") == "[Appearance]\r\n  Theme = 1  ");
}
