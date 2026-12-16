#include "core/process.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <csignal>
#include <fstream>
#include <sstream>
#include <vector>

namespace pets {

namespace {

std::string lower(std::string value) {
    for (char& c : value)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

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

} // namespace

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

std::string process_cmdline(int pid) {
    std::string content;
    if (!read_file("/proc/" + std::to_string(pid) + "/cmdline", content))
        return {};
    for (char& c : content) {
        if (c == '\0')
            c = ' ';
    }
    while (!content.empty() && (content.back() == ' ' || content.back() == '\n'))
        content.pop_back();
    return content;
}

bool process_name_contains(int pid, const std::string& needle) {
    if (pid <= 0)
        return false;
    std::string target = lower(needle);
    std::string comm = lower(process_comm(pid));
    if (!comm.empty() && comm.find(target) != std::string::npos)
        return true;
    std::string cmdline = lower(process_cmdline(pid));
    return cmdline.find(target) != std::string::npos;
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
        return start_pid;
    int pid = start_pid;
    for (int depth = 0; depth < 64 && pid > 1; ++depth) {
        if (process_name_contains(pid, "claude"))
            return pid;
        std::optional<int> parent = process_parent(pid);
        if (!parent || *parent <= 0 || *parent == pid)
            break;
        pid = *parent;
    }
    return start_pid;
}

} // namespace pets
