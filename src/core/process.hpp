#pragma once
#include <cstdint>
#include <optional>
#include <string>

namespace pets {

bool pid_exists(int pid);
std::optional<uint64_t> process_start_time(int pid);
std::optional<int> process_parent(int pid);
std::string process_comm(int pid);
std::string process_cmdline(int pid);
bool process_name_contains(int pid, const std::string& needle);
bool process_alive_with_start(int pid, uint64_t start_time);
int find_claude_pid(int start_pid);

} // namespace pets
