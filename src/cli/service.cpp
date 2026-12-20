#include "cortex_pets_version.hpp"

#include "cli/cli.hpp"
#include "core/paths.hpp"
#include "core/session.hpp"
#include "core/socket.hpp"
#include "core/store.hpp"
#include "core/text.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

struct CaptureResult {
    bool spawned = false;
    int code = 1;
    std::string output;
};

CaptureResult run_capture(const std::vector<std::string>& args) {
    CaptureResult result;
    int pipe_fds[2];
    if (::pipe(pipe_fds) != 0)
        return result;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addclose(&actions, pipe_fds[0]);
    posix_spawn_file_actions_adddup2(&actions, pipe_fds[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, pipe_fds[1], STDERR_FILENO);
    posix_spawn_file_actions_addclose(&actions, pipe_fds[1]);
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const std::string& arg : args)
        argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);
    pid_t pid = -1;
    int rc = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    ::close(pipe_fds[1]);
    if (rc != 0) {
        ::close(pipe_fds[0]);
        return result;
    }
    result.spawned = true;
    char buffer[4096];
    while (true) {
        ssize_t got = ::read(pipe_fds[0], buffer, sizeof(buffer));
        if (got > 0) {
            result.output.append(buffer, static_cast<std::size_t>(got));
            continue;
        }
        if (got < 0 && errno == EINTR)
            continue;
        break;
    }
    ::close(pipe_fds[0]);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    if (WIFEXITED(status))
        result.code = WEXITSTATUS(status);
    else
        result.code = 1;
    return result;
}

std::string lower_string(std::string value) {
    for (char& c : value) {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return value;
}

bool unit_missing(const std::string& output) {
    std::string lower = lower_string(output);
    return lower.find("not found") != std::string::npos || lower.find("does not exist") != std::string::npos ||
           lower.find("no such file") != std::string::npos;
}

std::optional<std::string> request(const std::string& line) {
    int fd = pets::connect_unix_socket(pets::socket_path().string(), 200);
    if (fd < 0)
        return std::nullopt;
    bool sent = pets::socket_send_line(fd, line, 500);
    if (!sent) {
        pets::socket_close(fd);
        return std::nullopt;
    }
    std::optional<std::string> reply = pets::socket_read_line(fd, 1000);
    pets::socket_close(fd);
    return reply;
}

int service_off() {
    std::fprintf(stderr, "The service is not running. Start it with: cortex-pets start\n");
    return 3;
}

std::string pet_window_state(const nlohmann::json& snapshot, const std::string& pet) {
    if (!snapshot.is_object() || !snapshot.contains("pets") || !snapshot["pets"].is_object())
        return "unknown";
    const auto& pets = snapshot["pets"];
    if (!pets.contains(pet) || !pets[pet].is_object())
        return "unknown";
    const auto& item = pets[pet];
    bool seen = item.contains("seen") && item["seen"].is_boolean() && item["seen"].get<bool>();
    std::string hidden =
        item.contains("hidden") && item["hidden"].is_string() ? item["hidden"].get<std::string>() : "no";
    if (!seen)
        return "not yet";
    if (hidden == "no")
        return "shown";
    return "hidden";
}

int snapshot_size(const nlohmann::json& snapshot, const std::string& pet) {
    if (!snapshot.is_object() || !snapshot.contains("pets") || !snapshot["pets"].is_object())
        return 100;
    const auto& pets = snapshot["pets"];
    if (!pets.contains(pet) || !pets[pet].is_object())
        return 100;
    const auto& item = pets[pet];
    if (!item.contains("size") || !item["size"].is_number_integer())
        return 100;
    const auto& size = item["size"];
    if (size == 50)
        return 50;
    if (size == 75)
        return 75;
    if (size == 100)
        return 100;
    return 100;
}

void print_sizes(const std::string& pet, int claude, int cmd) {
    if (pet.empty() || pet == "claude")
        std::printf("claude %d%%\n", claude);
    if (pet.empty() || pet == "cmd")
        std::printf("cmd %d%%\n", cmd);
}

int write_size_offline(const std::string& pet, int size) {
    std::filesystem::path path = pets::state_file();
    pets::PersistedState state = pets::load_state(path);
    if (pet.empty() || pet == "claude")
        state.claude.size = size;
    if (pet.empty() || pet == "cmd")
        state.cmd.size = size;
    if (!pets::save_state(path, state)) {
        std::fprintf(stderr, "cortex-pets: cannot write %s\n", path.string().c_str());
        return 1;
    }
    return 0;
}

}

namespace pets::cli {

int run_service_verb(const std::string& verb) {
    std::vector<std::string> args = {"systemctl", "--user", verb, "cortex-pets.service"};
    CaptureResult result = run_capture(args);
    if (!result.spawned) {
        std::fprintf(stderr, "cortex-pets: cannot run systemctl\n");
        return 1;
    }
    if (result.code == 0)
        return 0;
    if (unit_missing(result.output)) {
        std::fprintf(stderr, "The cortex-pets service unit is not installed.\n");
        return 1;
    }
    std::string output = trim(result.output);
    if (!output.empty())
        std::fprintf(stderr, "%s\n", output.c_str());
    else
        std::fprintf(stderr, "cortex-pets: systemctl %s failed\n", verb.c_str());
    return 1;
}

int run_status(bool json) {
    std::optional<std::string> reply = request(R"({"command":"status"})");
    if (!reply)
        return service_off();
    if (json) {
        std::printf("%s\n", reply->c_str());
        return 0;
    }
    nlohmann::json snapshot = parse_json_safe(*reply);
    if (!snapshot.is_object()) {
        std::fprintf(stderr, "cortex-pets: invalid snapshot from the service\n");
        return 1;
    }
    std::printf("Service: running\n");
    std::printf("Windows: claude %s, cmd %s\n", pet_window_state(snapshot, "claude").c_str(),
                pet_window_state(snapshot, "cmd").c_str());
    if (!snapshot.contains("sessions") || !snapshot["sessions"].is_array() || snapshot["sessions"].empty()) {
        std::printf("Sessions: none\n");
        return 0;
    }
    std::printf("Sessions:\n");
    for (const auto& session : snapshot["sessions"]) {
        if (!session.is_object())
            continue;
        auto text = [&](const char* key) {
            if (!session.contains(key) || !session[key].is_string())
                return std::string();
            return session[key].get<std::string>();
        };
        std::printf("  %s %s %s (%s) %s\n", text("pet").c_str(), text("id").c_str(), text("state").c_str(),
                    text("project").c_str(), text("step").c_str());
    }
    return 0;
}

int run_hide(const std::string& pet) {
    nlohmann::json command = nlohmann::json::object();
    command["command"] = "hide";
    if (!pet.empty())
        command["pet"] = pet;
    std::optional<std::string> reply = request(dump_safe(command));
    if (!reply)
        return service_off();
    return 0;
}

int run_show(const std::string& pet) {
    nlohmann::json command = nlohmann::json::object();
    command["command"] = "show";
    if (!pet.empty())
        command["pet"] = pet;
    std::optional<std::string> reply = request(dump_safe(command));
    if (!reply)
        return service_off();
    std::optional<std::string> status_reply = request(R"({"command":"status"})");
    if (status_reply) {
        nlohmann::json snapshot = parse_json_safe(*status_reply);
        bool seen = false;
        if (snapshot.is_object() && snapshot.contains("pets") && snapshot["pets"].is_object()) {
            const auto& pets = snapshot["pets"];
            if (pet.empty()) {
                bool claude_seen =
                    pets.contains("claude") && pets["claude"].is_object() && pets["claude"].value("seen", false);
                bool cmd_seen = pets.contains("cmd") && pets["cmd"].is_object() && pets["cmd"].value("seen", false);
                seen = claude_seen || cmd_seen;
            } else if (pets.contains(pet) && pets[pet].is_object()) {
                seen = pets[pet].value("seen", false);
            }
        }
        if (!seen) {
            std::printf("No creature yet. A creature appears after the first prompt.\n");
        }
    }
    return 0;
}

int run_size(const std::string& pet, int size) {
    int fd = pets::connect_unix_socket(pets::socket_path().string(), 200);
    if (fd < 0) {
        if (size != 0)
            return write_size_offline(pet, size);
        pets::PersistedState state = pets::load_state(pets::state_file());
        print_sizes(pet, state.claude.size, state.cmd.size);
        return 0;
    }
    if (size != 0) {
        nlohmann::json command = nlohmann::json::object();
        command["command"] = "size";
        command["size"] = size;
        if (!pet.empty())
            command["pet"] = pet;
        bool sent = pets::socket_send_line(fd, dump_safe(command), 500);
        std::optional<std::string> reply;
        if (sent)
            reply = pets::socket_read_line(fd, 1000);
        pets::socket_close(fd);
        if (reply) {
            nlohmann::json parsed = parse_json_safe(*reply);
            if (parsed.is_object() && parsed.contains("ok") && parsed["ok"].is_boolean() && parsed["ok"].get<bool>())
                return 0;
        }
        std::fprintf(stderr, "The running service is older than this command. Restart it with: cortex-pets stop && "
                             "cortex-pets start\n");
        return 1;
    }
    bool usable = false;
    int claude = 100;
    int cmd = 100;
    if (pets::socket_send_line(fd, R"({"command":"status"})", 500)) {
        std::optional<std::string> reply = pets::socket_read_line(fd, 1000);
        if (reply) {
            nlohmann::json snapshot = parse_json_safe(*reply);
            if (snapshot.is_object()) {
                usable = true;
                claude = snapshot_size(snapshot, "claude");
                cmd = snapshot_size(snapshot, "cmd");
            }
        }
    }
    pets::socket_close(fd);
    if (!usable) {
        pets::PersistedState state = pets::load_state(pets::state_file());
        claude = state.claude.size;
        cmd = state.cmd.size;
    }
    print_sizes(pet, claude, cmd);
    return 0;
}

int run_demo() {
    std::string env_program = env_or_empty("CORTEX_PETS_WINDOW");
    std::string program = env_program.empty() ? std::string(CORTEX_PETS_WINDOW_PATH) : env_program;
    if (access(program.c_str(), X_OK) != 0) {
        std::fprintf(stderr, "cortex-pets: window program not found: %s\n", program.c_str());
        return 1;
    }
    char* argv_array[] = {const_cast<char*>(program.c_str()), const_cast<char*>("--demo"), nullptr};
    if (program.find('/') == std::string::npos)
        execvp(program.c_str(), argv_array);
    else
        execv(program.c_str(), argv_array);
    std::fprintf(stderr, "cortex-pets: cannot run %s: %s\n", program.c_str(), std::strerror(errno));
    return 1;
}

}
