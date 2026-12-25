#include "persistence/SeedSkins.h"
#include <windows.h>
#include <string>
#include <cassert>
#include <fstream>

namespace fs = std::filesystem;

int main() {
    auto root = fs::temp_directory_path() / ("argos-seed-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(root));
    auto source = root / "bundle";
    auto target = root / "Argos" / "Skins";
    assert(!argos::SeedSkins(source, target));
    assert(fs::is_empty(target));
    for (auto name : { "CPU", "RAM", "Clock", "Disk", "Extra" }) {
        fs::create_directories(source / name);
        std::ofstream(source / name / "skin.ini") << name;
    }
    assert(argos::SeedSkins(source, target));
    assert(!fs::exists(target / "Extra"));
    for (auto name : { "CPU", "RAM", "Clock", "Disk" }) {
        std::string value;
        std::ifstream(target / name / "skin.ini") >> value;
        assert(value == name);
    }
    std::ofstream(target / "CPU" / "skin.ini") << "edited";
    fs::rename(target / "RAM" / "skin.ini", target / "RAM" / "custom.ini");
    fs::remove_all(target / "Clock");
    fs::remove_all(target / "Disk");
    std::ofstream(target / "Disk") << "occupied";
    assert(!argos::SeedSkins(source, target));
    assert(fs::is_regular_file(target / "Disk"));
    assert(fs::exists(target / "Clock" / "skin.ini"));
    fs::remove(target / "Disk");
    assert(argos::SeedSkins(source, target));
    assert(argos::SeedSkins(source, target));
    assert(!fs::exists(target / "RAM" / "skin.ini"));
    assert(fs::exists(target / "RAM" / "custom.ini"));
    std::string value;
    std::ifstream(target / "CPU" / "skin.ini") >> value;
    assert(value == "edited");
    fs::remove_all(root);
}
