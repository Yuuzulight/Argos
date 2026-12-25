#include "persistence/SeedSkins.h"
#include <windows.h>
#include <string>

namespace fs = std::filesystem;

bool argos::SeedSkins(const fs::path& bundle, const fs::path& root) {
    std::error_code ec;
    fs::create_directories(root, ec);
    if (ec) return false;
    bool complete = true;
    for (auto name : { L"Clock", L"CPU", L"RAM", L"Disk" }) {
        auto target = root / name;
        if (fs::is_directory(target, ec)) continue;

        // Publish a complete folder without replacing anything created
        // concurrently. A missing source must remain retryable next run.
        auto stage = root / (std::wstring(L".seed-") + name + L"-" +
                             std::to_wstring(GetCurrentProcessId()));
        if (!fs::create_directory(stage, ec)) {
            complete = false;
            continue;
        }
        auto file = stage / L"skin.ini";
        if (!fs::copy_file(bundle / name / L"skin.ini", file, ec) ||
            !MoveFileW(stage.c_str(), target.c_str())) {
            complete = false;
            fs::remove(file, ec);
            fs::remove(stage, ec);
        }
    }
    return complete;
}
