#include "core/paths.hpp"

#include <cstdlib>
#include <string>

#include <pwd.h>
#include <unistd.h>

namespace pets {

namespace {

std::string env_value(const char* name) {
    const char* value = std::getenv(name);
    return value && value[0] ? std::string(value) : std::string();
}

} // namespace

std::filesystem::path home_dir() {
    std::string home = env_value("HOME");
    if (!home.empty())
        return std::filesystem::path(home);
    struct passwd* pw = getpwuid(getuid());
    if (pw && pw->pw_dir)
        return std::filesystem::path(pw->pw_dir);
    return std::filesystem::path("/");
}

std::filesystem::path runtime_dir() {
    std::string runtime = env_value("XDG_RUNTIME_DIR");
    if (!runtime.empty())
        return std::filesystem::path(runtime);
    return std::filesystem::path("/run/user") / std::to_string(getuid());
}

std::filesystem::path socket_path() {
    return runtime_dir() / "cortex-pets" / "socket";
}

std::filesystem::path state_file() {
    std::filesystem::path base = env_value("XDG_STATE_HOME");
    if (base.empty())
        base = home_dir() / ".local" / "state";
    return base / "cortex-pets" / "state.json";
}

std::filesystem::path claude_config_dir() {
    std::string config = env_value("CLAUDE_CONFIG_DIR");
    if (!config.empty())
        return std::filesystem::path(config);
    return home_dir() / ".claude";
}

std::filesystem::path mods_dir() {
    return home_dir() / ".commandcode" / "mods";
}

} // namespace pets
