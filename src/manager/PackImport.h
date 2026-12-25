#pragma once
#include "packs/ThemePack.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <vector>

namespace argos::packs {
namespace fs = std::filesystem;
struct Selection {
    fs::path file;
    unsigned long error = 0;
};
using Picker = std::function<Selection()>;
using Approval = std::function<bool(const Manifest &, size_t)>;
struct ImportResult {
    size_t installed = 0;
    std::wstring error;
};

inline ImportResult importSelected(const fs::path &root, const Picker &pick, const Approval &approve) {
    auto selected = pick();
    if (selected.error)
        return {0, L"File dialog error " + std::to_wstring(selected.error)};
    if (selected.file.empty()) return {};
    if (_wcsicmp(selected.file.extension().c_str(), L".argos"))
        return {0, L"Select an .argos file."};
    std::ifstream input(selected.file, std::ios::binary);
    if (!input) return {0, L"Cannot open the selected pack."};
    auto files = readPack(input);
    if (!files) return {0, L"Invalid or unsafe ARGOS1 pack. Check the manifest, skin paths and actions."};
    auto manifest = audit(*files);
    if (!manifest || !approve(*manifest, files->size() - 1)) return {};

    // Only create new skin directories. The pack manifest is not a runtime theme.
    std::vector<fs::path> created;
    std::error_code ec;
    auto rollback = [&](std::wstring message) {
        for (const auto &dir : created) {
            fs::remove(dir / L"skin.ini", ec);
            fs::remove(dir, ec);
            if (ec) message += L" Check " + dir.wstring();
        }
        return ImportResult{0, message};
    };
    for (const auto &[name, bytes] : *files) {
        if (name == "theme.ini") continue;
        auto dir = root / fs::path(name).parent_path().filename();
        if (!fs::create_directory(dir, ec))
            return rollback(L"Skin already exists or cannot be created: " + dir.filename().wstring());
        created.push_back(dir);
        std::ofstream output(dir / L"skin.ini", std::ios::binary);
        output.write(bytes.data(), bytes.size());
        output.close();
        if (!output) return rollback(L"Cannot write skin: " + dir.filename().wstring());
    }
    return {created.size(), {}};
}
} // namespace argos::packs
