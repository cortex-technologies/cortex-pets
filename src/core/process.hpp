#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace pets {

bool pid_exists(int pid);
std::optional<uint64_t> process_start_time(int pid);
std::optional<int> process_parent(int pid);
std::string process_comm(int pid);
std::vector<std::string> process_arguments(int pid);
bool is_claude_program(const std::string& comm, const std::vector<std::string>& arguments);
bool process_alive_with_start(int pid, uint64_t start_time);
int find_claude_pid(int start_pid);

}
