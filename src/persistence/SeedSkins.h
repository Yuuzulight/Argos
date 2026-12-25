#pragma once
#include <filesystem>

namespace argos {

// Only install absent folders. Even an empty existing folder belongs to the user.
bool SeedSkins(const std::filesystem::path& bundle, const std::filesystem::path& root);

}
