#include "ThemePack.h"
#include "manager/PackImport.h"
#include <process.h>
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
    auto root = fs::temp_directory_path() / ("ArgosPackTest-" + std::to_string(_getpid()));
    assert(fs::create_directory(root));
    auto file = root / L"Winter.ARGOS";
    Picker pick = [&] { return Selection{file}; };
    int approvals = 0;
    Approval approve = [&](const Manifest &m, size_t count) {
        ++approvals;
        return m.name == "Winter" && m.requested.count("OpenCalendar") && count == 1;
    };
    auto cancelled = importSelected(root, [] { return Selection{}; }, approve);
    assert(!cancelled.installed && cancelled.error.empty());
    assert(!importSelected(root, [] { return Selection{{}, 42}; }, approve).error.empty());
    assert(!importSelected(root, pick, approve).error.empty());
    std::ofstream(file, std::ios::binary) << bytes << "trailing";
    assert(!importSelected(root, pick, approve).error.empty() && approvals == 0);
    std::ofstream(file, std::ios::binary) << bytes;
    assert(!importSelected(root, pick, [](auto &, size_t) { return false; }).installed);
    assert(!fs::exists(root / "Clock"));
    assert(importSelected(root, pick, approve).installed == 1 && approvals == 1);
    auto installed = root / "Clock" / "skin.ini";
    std::ifstream imported(installed, std::ios::binary);
    std::stringstream content;
    content << imported.rdbuf();
    imported.close();
    assert(content.str() == files.at("skins/Clock/skin.ini"));
    Bundle conflict = files;
    conflict["skins/Alarm/skin.ini"] = "[Widget]\n";
    std::ofstream duplicate(file, std::ios::binary);
    assert(exportPack(duplicate, conflict));
    duplicate.close();
    assert(!importSelected(root, pick, [](auto &, size_t) { return true; }).error.empty());
    assert(!fs::exists(root / "Alarm") && fs::exists(installed));
    assert(fs::remove(installed) && fs::remove(root / "Clock") && fs::remove(file) && fs::remove(root));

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
