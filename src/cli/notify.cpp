#include "cli/cli.hpp"
#include "core/paths.hpp"
#include "core/process.hpp"
#include "core/session.hpp"
#include "core/socket.hpp"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <nlohmann/json.hpp>
#include <unistd.h>

namespace {

std::string env_string(const char* name) {
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string();
}

bool all_digits(const std::string& value) {
    if (value.empty())
        return false;
    for (char c : value) {
        if (c < '0' || c > '9')
            return false;
    }
    return true;
}

int resolve_pid() {
    std::string claude_pid = env_string("CLAUDE_PID");
    if (all_digits(claude_pid)) {
        long value = std::strtol(claude_pid.c_str(), nullptr, 10);
        if (value > 0 && value <= 4194304)
            return static_cast<int>(value);
    }
    int parent = static_cast<int>(::getppid());
    return pets::find_claude_pid(parent);
}

bool read_stdin_limited(std::string& out) {
    const std::size_t limit = 1024 * 1024;
    out.clear();
    char buffer[8192];
    while (true) {
        ssize_t got = ::read(STDIN_FILENO, buffer, sizeof(buffer));
        if (got == 0)
            return true;
        if (got < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        out.append(buffer, static_cast<std::size_t>(got));
        if (out.size() > limit)
            return false;
    }
}

std::string field_string(const nlohmann::json& object, const char* key) {
    if (!object.contains(key) || !object[key].is_string())
        return {};
    return object[key].get<std::string>();
}

void notify_send(const std::string& tool) {
    auto start = std::chrono::steady_clock::now();
    std::string entrypoint = env_string("CLAUDE_CODE_ENTRYPOINT");
    if (entrypoint.rfind("sdk", 0) == 0)
        return;
    std::string input;
    if (!read_stdin_limited(input))
        return;
    nlohmann::json hook = pets::parse_json_safe(input);
    if (!hook.is_object())
        return;
    std::string session = field_string(hook, "session_id");
    std::string event_name = field_string(hook, "hook_event_name");
    if (session.empty() || event_name.empty())
        return;
    std::string transcript = field_string(hook, "transcript_path");
    std::string cwd = field_string(hook, "cwd");
    std::string notification = field_string(hook, "notification_type");
    nlohmann::json message = nlohmann::json::object();
    message["source"] = tool;
    message["event"] = event_name;
    message["session"] = session;
    message["pid"] = resolve_pid();
    message["cwd"] = cwd;
    if (!transcript.empty())
        message["transcript"] = transcript;
    if (!notification.empty())
        message["kind"] = notification;
    std::string line = pets::dump_safe(message);
    std::string path = pets::socket_path().string();
    auto elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    int remaining = static_cast<int>(250 - elapsed);
    if (remaining <= 0)
        return;
    int fd = pets::connect_unix_socket(path, 200);
    if (fd < 0)
        return;
    elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    remaining = static_cast<int>(250 - elapsed);
    if (remaining > 0)
        pets::socket_send_line(fd, line, remaining);
    pets::socket_close(fd);
}

} // namespace

namespace pets::cli {

int run_notify(const std::string& tool) {
    try {
        notify_send(tool);
    } catch (...) {
    }
    return 0;
}

} // namespace pets::cli
