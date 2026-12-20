#include "core/store.hpp"

#include "core/files.hpp"
#include "core/session.hpp"

#include <filesystem>
#include <optional>
#include <string>

#include <sys/stat.h>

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
    if (value.contains("size")) {
        const auto& size = value["size"];
        if (size.is_number_integer() && (size == 50 || size == 75 || size == 100))
            state.size = size.get<int>();
    }
    return state;
}

}

PersistedState load_state(const std::filesystem::path& path) {
    PersistedState state;
    std::optional<std::string> content = read_file(path);
    if (!content)
        return state;
    nlohmann::json root = parse_json_safe(*content);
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
        out["size"] = pet.size;
        return out;
    };
    pets["claude"] = make_pet(state.claude);
    pets["cmd"] = make_pet(state.cmd);
    root["pets"] = pets;
    std::string content = root.dump(2, ' ', false, nlohmann::ordered_json::error_handler_t::replace) + "\n";
    return write_file_atomic(path, content, 0600);
}

}
