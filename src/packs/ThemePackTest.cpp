#include "ThemePack.h"
#include <cassert>
#include <sstream>
using namespace argos::packs;
int main()
{
    for (auto path : {"../theme.ini", "/theme.ini", "C:/theme.ini", "skins/a/../skin.ini", "skins/../skin.ini",
                      "skins/C:/skin.ini", "skins/CON/skin.ini", "skins/COM1/skin.ini", "skins/a./skin.ini",
                      "skins/a:stream/skin.ini", "skins/a\\b/skin.ini", "skins//skin.ini", "//server/a"})
        assert(!safePath(path));
    Bundle files = {{"theme.ini", "[Theme]\nName=Winter\nVersion=1\n"},
                    {"skins/Clock/skin.ini", "[Widget]\nAction=OpenCalendar\n"}};
    std::stringstream out;
    assert(exportPack(out, files));
    auto bytes = out.str();
    Bundle active = {{"old", "unchanged"}};
    assert(!importPack(out, {}, active) && active.count("old"));
    std::istringstream ok(bytes);
    assert(importPack(ok, {"OpenCalendar"}, active) && active == files);
    for (size_t i = 0; i < bytes.size(); ++i)
    {
        std::istringstream truncated(bytes.substr(0, i));
        assert(!readPack(truncated));
    }
    auto corrupt = bytes;
    corrupt.replace(corrupt.find("Clock"), 5, "../xx");
    std::istringstream traversal(corrupt);
    assert(!importPack(traversal, {"OpenCalendar"}, active) && active == files);
    std::istringstream extra(bytes + "x");
    assert(!readPack(extra));
    corrupt = bytes;
    corrupt[9] = 127;
    std::istringstream huge(corrupt);
    assert(!readPack(huge));
    auto bad = files;
    bad["skins/clock/skin.ini"] = "[Widget]";
    assert(!audit(bad));
    auto &skin = files["skins/Clock/skin.ini"];
    skin += "MouseAction=Run\n";
    assert(!audit(files));
    skin = "[Widget]\nAction=Run";
    assert(!exportPack(out, files));
    skin = "[Widget]\n" + std::string(argos::kMaxIniBytes, '\n');
    assert(!audit(files));
    skin = "[Widget]\n;" + std::string(argos::kMaxIniLineBytes, 'x');
    assert(!audit(files));
}
