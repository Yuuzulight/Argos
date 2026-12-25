#include "manager/SkinRegistry.h"
#include <cassert>
#include "watcher/SkinWatcher.h"
#include <cstdio>
#include <filesystem>
#include <fstream>

using namespace argos;
namespace fs = std::filesystem;

namespace {
void WriteFile(const fs::path& path, const std::string& content) {
    std::ofstream f(path, std::ios::binary);
    f << content;
}
}

int main() {
    fs::path root = fs::temp_directory_path() / "argos_skin_registry_test";
    std::error_code ec;
    fs::remove_all(root, ec); // clean slate if a prior run left it behind
    fs::create_directories(root / "Clock");
    fs::create_directories(root / "CPU");
    fs::create_directories(root / "Empty"); // no .ini -- must be skipped
    WriteFile(root / "Clock" / "aaa.ini", "[Other]\n");
    WriteFile(root / "Clock" / "skin.ini", "[Widget]\n");
    WriteFile(root / "CPU" / "cpu.ini", "[Widget]\n"); // non-"skin.ini" name, must still be found

    // ScanSkinsDirectory: finds Clock and CPU, skips Empty, sorted by name.
    {
        auto entries = ScanSkinsDirectory(root.wstring()).value();
        assert(entries.size() == 2);
        assert(entries[0].name == L"CPU");
        assert(entries[0].iniPath == (root / "CPU" / "cpu.ini").wstring());
        assert(entries[1].name == L"Clock");
        assert(entries[1].iniPath == (root / "Clock" / "skin.ini").wstring());
        assert(!entries[0].enabled && !entries[0].loadFailed);

        // Modify an existing fallback without a create or rename notification.
        SkinWatcher watcher(root.wstring());
        WriteFile(entries[0].iniPath, "[Widget]\nX=42\n");
        bool fired = false;
        for (int i = 0; i < 200 && !fired; ++i) {
            Sleep(10);
            fired = watcher.Poll();
        }
        assert(fired);
        assert(watcher.Changed(entries[0].iniPath));
        assert(!watcher.Changed(entries[1].iniPath));
    }

    // ScanSkinsDirectory on a missing and invalid roots must differ from a valid empty scan.
    {
        auto entries = ScanSkinsDirectory((root / "does_not_exist").wstring());
        assert(!entries);
        assert(!ScanSkinsDirectory((root / "Clock" / "skin.ini").wstring()));
        auto empty = ScanSkinsDirectory((root / "Empty").wstring());
        assert(empty && empty->empty());
    }

    // MergeSkinsScan: preserves enabled state for a skin still present,
    // drops one that's gone, adds a new one disabled by default.
    {
        std::vector<SkinEntry> existing = ScanSkinsDirectory(root.wstring()).value();
        existing[1].enabled = true; // Clock, per the sorted order above

        fs::remove_all(root / "CPU");
        fs::create_directories(root / "RAM");
        WriteFile(root / "RAM" / "skin.ini", "[Widget]\n");

        auto fresh = ScanSkinsDirectory(root.wstring());
        MergeSkinsScan(existing, fresh.value());

        assert(existing.size() == 2); // Clock, RAM -- CPU dropped
        assert(existing[0].name == L"Clock");
        assert(existing[0].enabled == true); // preserved
        assert(existing[1].name == L"RAM");
        assert(existing[1].enabled == false); // new entry starts disabled
    }

    fs::remove_all(root, ec);
    printf("SkinRegistry: all checks passed\n");
    return 0;
}
