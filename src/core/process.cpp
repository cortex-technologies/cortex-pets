#include "core/process.hpp"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <fstream>
#include <sstream>
#include <vector>

namespace pets {

namespace {

bool read_file(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

std::vector<std::string> stat_fields_after_comm(int pid) {
    std::string content;
    if (!read_file("/proc/" + std::to_string(pid) + "/stat", content))
        return {};
    std::size_t close = content.rfind(')');
    if (close == std::string::npos)
        return {};
    std::string rest = content.substr(close + 1);
    std::istringstream in(rest);
    std::vector<std::string> fields;
    std::string field;
    while (in >> field)
        fields.push_back(field);
    return fields;
}

}

bool pid_exists(int pid) {
    if (pid <= 0)
        return false;
    if (kill(static_cast<pid_t>(pid), 0) == 0)
        return true;
    return errno == EPERM;
}

std::optional<uint64_t> process_start_time(int pid) {
    if (pid <= 0)
        return std::nullopt;
    std::vector<std::string> fields = stat_fields_after_comm(pid);
    if (fields.size() <= 19)
        return std::nullopt;
    const std::string& raw = fields[19];
    if (raw.empty())
        return std::nullopt;
    char* end = nullptr;
    errno = 0;
    unsigned long long value = std::strtoull(raw.c_str(), &end, 10);
    if (errno != 0 || !end || *end != '\0')
        return std::nullopt;
    return static_cast<uint64_t>(value);
}

std::optional<int> process_parent(int pid) {
    if (pid <= 0)
        return std::nullopt;
    std::vector<std::string> fields = stat_fields_after_comm(pid);
    if (fields.size() <= 1)
        return std::nullopt;
    const std::string& raw = fields[1];
    if (raw.empty())
        return std::nullopt;
    char* end = nullptr;
    errno = 0;
    long value = std::strtol(raw.c_str(), &end, 10);
    if (errno != 0 || !end || *end != '\0' || value < 0)
        return std::nullopt;
    return static_cast<int>(value);
}

std::string process_comm(int pid) {
    std::string content;
    if (!read_file("/proc/" + std::to_string(pid) + "/comm", content))
        return {};
    while (!content.empty() && (content.back() == '\n' || content.back() == '\r'))
        content.pop_back();
    return content;
}

std::vector<std::string> process_arguments(int pid) {
    std::vector<std::string> arguments;
    if (pid <= 0)
        return arguments;
    std::string content;
    if (!read_file("/proc/" + std::to_string(pid) + "/cmdline", content))
        return arguments;
    if (!content.empty() && content.back() == '\0')
        content.pop_back();
    std::size_t start = 0;
    while (start < content.size()) {
        std::size_t end = content.find('\0', start);
        if (end == std::string::npos) {
            arguments.push_back(content.substr(start));
            break;
        }
        arguments.push_back(content.substr(start, end - start));
        start = end + 1;
    }
    return arguments;
}

bool is_claude_program(const std::string& comm, const std::vector<std::string>& arguments) {
    if (comm == "claude")
        return true;
    if (arguments.empty())
        return false;
    auto base_name = [](const std::string& path) {
        std::size_t slash = path.find_last_of('/');
        return slash == std::string::npos ? path : path.substr(slash + 1);
    };
    std::string program = base_name(arguments[0]);
    if (program == "claude")
        return true;
    if (program != "node" && program != "bun")
        return false;
    if (arguments.size() < 2)
        return false;
    if (base_name(arguments[1]) == "claude")
        return true;
    return arguments[1].find("/claude-code/") != std::string::npos;
}

bool process_alive_with_start(int pid, uint64_t start_time) {
    if (pid <= 0)
        return false;
    if (start_time != 0) {
        std::optional<uint64_t> current = process_start_time(pid);
        return current && *current == start_time;
    }
    return pid_exists(pid);
}

int find_claude_pid(int start_pid) {
    if (start_pid <= 1)
        return 0;
    int pid = start_pid;
    for (int depth = 0; depth <= 64; ++depth) {
        if (pid <= 1)
            break;
        if (is_claude_program(process_comm(pid), process_arguments(pid)))
            return pid;
        if (depth == 64)
            break;
        std::optional<int> parent = process_parent(pid);
        if (!parent || *parent <= 0 || *parent == pid)
            break;
        pid = *parent;
    }
    return 0;
}

}
