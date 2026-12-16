#pragma once
#include <filesystem>

namespace pets {

std::filesystem::path home_dir();
std::filesystem::path runtime_dir();
std::filesystem::path socket_path();
std::filesystem::path state_file();
std::filesystem::path claude_config_dir();
std::filesystem::path mods_dir();

} // namespace pets
