#pragma once
#include <filesystem>

namespace argos {

// Sibling staging keeps interrupted copies outside the skin scanner.
std::filesystem::path SeedStage(const std::filesystem::path& root, const wchar_t* name,
                                unsigned long processId);

// Only install absent folders. Even an empty existing folder belongs to the user.
bool SeedSkins(const std::filesystem::path& bundle, const std::filesystem::path& root);

}
