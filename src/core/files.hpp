#pragma once
#include <filesystem>
#include <optional>
#include <string>

#include <sys/types.h>

namespace pets {

std::optional<std::string> read_file(const std::filesystem::path& path);
bool write_file_atomic(const std::filesystem::path& path, const std::string& content, mode_t mode);

}
