#pragma once
#include "core/tracker.hpp"

#include <filesystem>

namespace pets {

PersistedState load_state(const std::filesystem::path& path);
bool save_state(const std::filesystem::path& path, const PersistedState& state);

} // namespace pets
