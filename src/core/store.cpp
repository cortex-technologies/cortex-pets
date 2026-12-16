#include "core/store.hpp"

#include "core/session.hpp"

#include <cerrno>
#include <fstream>
#include <sstream>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace pets {

namespace {

PetState pet_from_json(const nlohmann::json& value) {
    PetState state;
    if (!value.is_object())
        return state;
    if (value.contains("seen") && value["seen"].is_boolean())
        state.seen = value["seen"].get<bool>();
    if (value.contains("hidden") && value["hidden"].is_string()) {
        std::string hidden = value["hidden"].get<std::string>();
        if (hidden == "until-prompt")
            state.hidden = Hidden::UntilPrompt;
        else if (hidden == "always")
            state.hidden = Hidden::Always;
        else
            state.hidden = Hidden::No;
    }
    return state;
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

} // namespace

PersistedState load_state(const std::filesystem::path& path) {
    PersistedState state;
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return state;
    std::ostringstream ss;
    ss << in.rdbuf();
    nlohmann::json root = parse_json_safe(ss.str());
    if (!root.is_object())
        return state;
    if (root.contains("pets") && root["pets"].is_object()) {
        const auto& pets = root["pets"];
        if (pets.contains("claude"))
            state.claude = pet_from_json(pets["claude"]);
        if (pets.contains("cmd"))
            state.cmd = pet_from_json(pets["cmd"]);
    }
    return state;
}

bool save_state(const std::filesystem::path& path, const PersistedState& state) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec)
        return false;
    ::chmod(path.parent_path().c_str(), 0700);
    nlohmann::ordered_json root = nlohmann::ordered_json::object();
    root["version"] = 1;
    nlohmann::ordered_json pets = nlohmann::ordered_json::object();
    auto make_pet = [](const PetState& pet) {
        nlohmann::ordered_json out = nlohmann::ordered_json::object();
        out["seen"] = pet.seen;
        out["hidden"] = hidden_name(static_cast<int>(pet.hidden));
        return out;
    };
    pets["claude"] = make_pet(state.claude);
    pets["cmd"] = make_pet(state.cmd);
    root["pets"] = pets;
    std::string content = root.dump(2, ' ', false, nlohmann::ordered_json::error_handler_t::replace) + "\n";
    std::string temp = path.string() + ".tmp." + std::to_string(static_cast<long>(::getpid()));
    int fd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) {
        if (errno == EEXIST) {
            ::unlink(temp.c_str());
            fd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        }
        if (fd < 0)
            return false;
    }
    bool ok = write_all(fd, content);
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

} // namespace pets
