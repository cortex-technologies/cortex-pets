#include "core/setup.hpp"

#include "core/mod_source.hpp"
#include "core/paths.hpp"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <fcntl.h>
#include <nlohmann/json.hpp>
#include <sys/stat.h>
#include <unistd.h>

namespace pets {

namespace {

const char* kHookCommand = "cortex-pets notify claude 2>/dev/null || true";
const char* kMarker = "cortex-pets notify";
const char* kEvents[] = {"UserPromptSubmit", "Stop", "StopFailure", "Notification", "PermissionRequest", "SessionEnd"};

std::filesystem::path resolve_target(const std::filesystem::path& path) {
    std::filesystem::path current = path;
    for (int depth = 0; depth < 40; ++depth) {
        std::error_code link_ec;
        std::filesystem::file_status status = std::filesystem::symlink_status(current, link_ec);
        if (link_ec || !std::filesystem::is_symlink(status))
            break;
        std::filesystem::path target = std::filesystem::read_symlink(current, link_ec);
        if (link_ec)
            break;
        if (target.is_absolute())
            current = target;
        else
            current = current.parent_path() / target;
    }
    std::error_code canonical_ec;
    std::filesystem::path canonical = std::filesystem::weakly_canonical(current, canonical_ec);
    if (!canonical_ec)
        return canonical;
    return current.lexically_normal();
}

bool read_file_bytes(const std::filesystem::path& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

bool write_all(int fd, const std::string& content) {
    std::size_t offset = 0;
    while (offset < content.size()) {
        ssize_t written = ::write(fd, content.data() + offset, content.size() - offset);
        if (written < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        offset += static_cast<std::size_t>(written);
    }
    return true;
}

bool atomic_write(const std::filesystem::path& path, const std::string& content, mode_t mode) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec)
        return false;
    static int counter = 0;
    ++counter;
    std::filesystem::path temp = path;
    temp += ".tmp." + std::to_string(static_cast<long>(::getpid())) + "." + std::to_string(counter);
    int fd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode);
    if (fd < 0)
        return false;
    bool ok = write_all(fd, content);
    if (ok)
        ok = ::fchmod(fd, mode) == 0;
    if (ok)
        ok = ::fsync(fd) == 0;
    ::close(fd);
    if (!ok) {
        ::unlink(temp.c_str());
        return false;
    }
    if (::rename(temp.c_str(), path.c_str()) != 0) {
        ::unlink(temp.c_str());
        return false;
    }
    return true;
}

std::string timestamp_name() {
    std::time_t now = std::time(nullptr);
    struct tm parts {};
    localtime_r(&now, &parts);
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y%m%d-%H%M%S", &parts);
    return std::string(buffer);
}

bool write_backup(const std::filesystem::path& target, const std::string& original, mode_t mode) {
    std::filesystem::path backup = target;
    backup += ".cortex-pets-" + timestamp_name();
    return atomic_write(backup, original, mode);
}

bool contains_marker(const nlohmann::ordered_json& object) {
    if (!object.is_object())
        return false;
    if (object.contains("command") && object["command"].is_string()) {
        if (object["command"].get<std::string>().find(kMarker) != std::string::npos)
            return true;
    }
    if (object.contains("hooks") && object["hooks"].is_array()) {
        for (const auto& hook : object["hooks"]) {
            if (hook.is_object() && hook.contains("command") && hook["command"].is_string()) {
                if (hook["command"].get<std::string>().find(kMarker) != std::string::npos)
                    return true;
            }
        }
    }
    return false;
}

nlohmann::ordered_json hook_entry() {
    nlohmann::ordered_json entry = nlohmann::ordered_json::object();
    nlohmann::ordered_json hook = nlohmann::ordered_json::object();
    hook["type"] = "command";
    hook["command"] = kHookCommand;
    hook["timeout"] = 5;
    entry["hooks"] = nlohmann::ordered_json::array();
    entry["hooks"].push_back(hook);
    return entry;
}

bool validate_hooks_for_add(const nlohmann::ordered_json& root, std::string& error) {
    if (!root.contains("hooks"))
        return true;
    if (!root["hooks"].is_object()) {
        error = "settings.json: \"hooks\" is not an object";
        return false;
    }
    const auto& hooks = root["hooks"];
    for (const char* event : kEvents) {
        if (hooks.contains(event) && !hooks[event].is_array()) {
            error = std::string("settings.json: hooks.") + event + " is not an array";
            return false;
        }
    }
    return true;
}

bool validate_hooks_for_remove(const nlohmann::ordered_json& root, std::string& error) {
    if (!root.contains("hooks"))
        return true;
    if (!root["hooks"].is_object()) {
        error = "settings.json: \"hooks\" is not an object";
        return false;
    }
    const auto& hooks = root["hooks"];
    for (const char* event : kEvents) {
        if (hooks.contains(event) && !hooks[event].is_array()) {
            error = std::string("settings.json: hooks.") + event + " is not an array";
            return false;
        }
    }
    return true;
}

struct ClaudeFile {
    bool exists = false;
    std::filesystem::path target;
    std::string original;
    mode_t mode = 0644;
    nlohmann::ordered_json root;
};

bool load_claude_file(std::filesystem::path requested, ClaudeFile& file, std::string& error) {
    file.target = resolve_target(requested);
    std::error_code ec;
    file.exists = std::filesystem::exists(file.target, ec);
    if (file.exists) {
        struct stat info {};
        if (::stat(file.target.c_str(), &info) != 0) {
            error = "cannot read " + file.target.string();
            return false;
        }
        file.mode = static_cast<mode_t>(info.st_mode & 07777);
        if (!read_file_bytes(file.target, file.original)) {
            error = "cannot read " + file.target.string();
            return false;
        }
        nlohmann::ordered_json parsed;
        try {
            parsed = nlohmann::ordered_json::parse(file.original, nullptr, false);
        } catch (...) {
            parsed = nlohmann::ordered_json::value_t::discarded;
        }
        if (parsed.is_discarded() || !parsed.is_object()) {
            error = file.target.string() + " is not valid JSON";
            return false;
        }
        file.root = std::move(parsed);
    } else {
        file.mode = 0644;
        file.root = nlohmann::ordered_json::object();
    }
    return true;
}

bool write_claude_file(const ClaudeFile& file, const nlohmann::ordered_json& root, std::string& error) {
    std::string content = root.dump(2, ' ', false, nlohmann::ordered_json::error_handler_t::replace) + "\n";
    if (file.exists) {
        if (!write_backup(file.target, file.original, file.mode)) {
            error = "cannot write backup next to " + file.target.string();
            return false;
        }
    }
    if (!atomic_write(file.target, content, file.mode)) {
        error = "cannot write " + file.target.string();
        return false;
    }
    return true;
}

SetupResult claude_add() {
    SetupResult result;
    std::filesystem::path requested = claude_config_dir() / "settings.json";
    result.path = requested.string();
    ClaudeFile file;
    std::string error;
    if (!load_claude_file(requested, file, error)) {
        result.ok = false;
        result.message = error;
        return result;
    }
    if (!validate_hooks_for_add(file.root, error)) {
        result.ok = false;
        result.message = error;
        return result;
    }
    bool changed = false;
    if (!file.root.contains("hooks")) {
        file.root["hooks"] = nlohmann::ordered_json::object();
    }
    auto& hooks = file.root["hooks"];
    for (const char* event : kEvents) {
        if (!hooks.contains(event)) {
            hooks[event] = nlohmann::ordered_json::array();
        }
        auto& list = hooks[event];
        bool present = false;
        for (const auto& entry : list) {
            if (entry.is_object() && contains_marker(entry)) {
                present = true;
                break;
            }
        }
        if (!present) {
            list.push_back(hook_entry());
            changed = true;
        }
    }
    if (!changed) {
        result.outcome = SetupOutcome::Unchanged;
        result.path = file.target.string();
        return result;
    }
    if (!write_claude_file(file, file.root, error)) {
        result.ok = false;
        result.message = error;
        return result;
    }
    result.outcome = SetupOutcome::Changed;
    result.path = file.target.string();
    return result;
}

SetupResult claude_remove() {
    SetupResult result;
    std::filesystem::path requested = claude_config_dir() / "settings.json";
    result.path = requested.string();
    ClaudeFile file;
    std::string error;
    if (!load_claude_file(requested, file, error)) {
        result.ok = false;
        result.message = error;
        return result;
    }
    result.path = file.target.string();
    if (!file.exists) {
        result.outcome = SetupOutcome::Unchanged;
        return result;
    }
    if (!validate_hooks_for_remove(file.root, error)) {
        result.ok = false;
        result.message = error;
        return result;
    }
    if (!file.root.contains("hooks")) {
        result.outcome = SetupOutcome::Unchanged;
        return result;
    }
    bool changed = false;
    auto& hooks = file.root["hooks"];
    std::vector<std::string> keys;
    for (auto it = hooks.begin(); it != hooks.end(); ++it)
        keys.push_back(it.key());
    for (const std::string& key : keys) {
        if (!hooks.contains(key) || !hooks[key].is_array())
            continue;
        nlohmann::ordered_json filtered = nlohmann::ordered_json::array();
        bool array_changed = false;
        for (const auto& entry : hooks[key]) {
            if (entry.is_object() && entry.contains("hooks") && entry["hooks"].is_array()) {
                nlohmann::ordered_json new_hooks = nlohmann::ordered_json::array();
                bool inner_changed = false;
                for (const auto& hook : entry["hooks"]) {
                    bool ours = hook.is_object() && hook.contains("command") && hook["command"].is_string() &&
                                hook["command"].get<std::string>().find(kMarker) != std::string::npos;
                    if (ours) {
                        inner_changed = true;
                        array_changed = true;
                    } else {
                        new_hooks.push_back(hook);
                    }
                }
                if (!inner_changed) {
                    filtered.push_back(entry);
                } else if (!new_hooks.empty()) {
                    nlohmann::ordered_json copy = entry;
                    copy["hooks"] = new_hooks;
                    filtered.push_back(copy);
                }
            } else if (entry.is_object() && entry.contains("command") && entry["command"].is_string() &&
                       entry["command"].get<std::string>().find(kMarker) != std::string::npos) {
                array_changed = true;
            } else {
                filtered.push_back(entry);
            }
        }
        if (array_changed) {
            changed = true;
            if (filtered.empty())
                hooks.erase(key);
            else
                hooks[key] = filtered;
        }
    }
    if (!changed) {
        result.outcome = SetupOutcome::Unchanged;
        return result;
    }
    if (hooks.empty())
        file.root.erase("hooks");
    if (!write_claude_file(file, file.root, error)) {
        result.ok = false;
        result.message = error;
        return result;
    }
    result.outcome = SetupOutcome::Changed;
    return result;
}

SetupResult cmd_add() {
    SetupResult result;
    std::filesystem::path target = mods_dir() / "cortex-pets.ts";
    result.path = target.string();
    std::string content(cortex_pets_mod_source());
    std::error_code ec;
    bool exists = std::filesystem::exists(target, ec);
    mode_t mode = 0644;
    if (exists) {
        struct stat info {};
        if (::stat(target.c_str(), &info) == 0)
            mode = static_cast<mode_t>(info.st_mode & 07777);
        std::string existing;
        if (read_file_bytes(target, existing) && existing == content) {
            result.outcome = SetupOutcome::Unchanged;
            return result;
        }
    }
    if (!atomic_write(target, content, mode)) {
        result.ok = false;
        result.message = "cannot write " + target.string();
        return result;
    }
    result.outcome = SetupOutcome::Changed;
    return result;
}

SetupResult cmd_remove() {
    SetupResult result;
    std::filesystem::path target = mods_dir() / "cortex-pets.ts";
    result.path = target.string();
    std::error_code ec;
    if (!std::filesystem::exists(target, ec)) {
        result.outcome = SetupOutcome::Unchanged;
        return result;
    }
    std::string content;
    if (!read_file_bytes(target, content)) {
        result.ok = false;
        result.message = "cannot read " + target.string();
        return result;
    }
    std::size_t newline = content.find('\n');
    std::string first = newline == std::string::npos ? content : content.substr(0, newline);
    if (first.rfind("const CORTEX_PETS_MOD", 0) != 0) {
        result.ok = false;
        result.message = target.string() + " was not created by cortex-pets";
        return result;
    }
    if (std::filesystem::remove(target, ec) == false || ec) {
        result.ok = false;
        result.message = "cannot remove " + target.string();
        return result;
    }
    result.outcome = SetupOutcome::Changed;
    return result;
}

} // namespace

SetupResult setup_claude_add() {
    return claude_add();
}

SetupResult setup_claude_remove() {
    return claude_remove();
}

SetupResult setup_cmd_add() {
    return cmd_add();
}

SetupResult setup_cmd_remove() {
    return cmd_remove();
}

} // namespace pets
