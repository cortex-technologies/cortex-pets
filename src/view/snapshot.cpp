#include "view/snapshot.hpp"

#include <nlohmann/json.hpp>

namespace pets::view {
namespace {

std::string string_field(const nlohmann::json& object, const char* key, const std::string& fallback) {
    if (object.contains(key) && object[key].is_string()) {
        return object[key].get<std::string>();
    }
    return fallback;
}

int int_field(const nlohmann::json& object, const char* key, int fallback) {
    if (object.contains(key) && object[key].is_number_integer()) {
        return object[key].get<int>();
    }
    return fallback;
}

double double_field(const nlohmann::json& object, const char* key, double fallback) {
    if (object.contains(key) && object[key].is_number()) {
        return object[key].get<double>();
    }
    return fallback;
}

PetView parse_pet(const nlohmann::json& pets, const char* name) {
    PetView view;
    if (!pets.is_object() || !pets.contains(name) || !pets[name].is_object()) {
        return view;
    }
    const auto& object = pets[name];
    if (object.contains("seen") && object["seen"].is_boolean()) {
        view.seen = object["seen"].get<bool>();
    }
    std::string hidden;
    if (object.contains("hidden") && object["hidden"].is_string()) {
        hidden = object["hidden"].get<std::string>();
    }
    view.visible = view.seen && hidden == "no";
    if (object.contains("size") && object["size"].is_number_integer()) {
        const auto& size = object["size"];
        if (size == 50)
            view.size = 50;
        else if (size == 75)
            view.size = 75;
        else if (size == 100)
            view.size = 100;
    }
    return view;
}

std::vector<Helper> parse_helpers(const nlohmann::json& object) {
    std::vector<Helper> helpers;
    if (!object.contains("helpers") || !object["helpers"].is_array()) {
        return helpers;
    }
    for (const auto& item : object["helpers"]) {
        if (!item.is_object()) {
            continue;
        }
        Helper helper;
        helper.id = string_field(item, "id", "");
        helper.model = string_field(item, "model", "");
        helper.mood = string_field(item, "mood", "think");
        helpers.push_back(helper);
    }
    return helpers;
}

std::optional<Session> parse_session(const nlohmann::json& object) {
    if (!object.is_object()) {
        return std::nullopt;
    }
    Session session;
    session.id = string_field(object, "id", "");
    session.pet = string_field(object, "pet", "");
    if (session.id.empty() || (session.pet != "claude" && session.pet != "cmd")) {
        return std::nullopt;
    }
    session.project = string_field(object, "project", "");
    session.title = string_field(object, "title", "");
    session.model = string_field(object, "model", "");
    session.state = string_field(object, "state", "working");
    session.mood = string_field(object, "mood", "think");
    session.step = string_field(object, "step", "");
    session.said = string_field(object, "said", "");
    session.steps = int_field(object, "steps", 0);
    session.started = double_field(object, "started", 0);
    session.ended = double_field(object, "ended", 0);
    session.helpers = parse_helpers(object);
    return session;
}

}

std::optional<Snapshot> parse_snapshot(const std::string& line) {
    nlohmann::json root = parse_json_safe(line);
    if (!root.is_object()) {
        return std::nullopt;
    }
    if (!root.contains("type") || !root["type"].is_string() || root["type"].get<std::string>() != "state") {
        return std::nullopt;
    }
    Snapshot snapshot;
    if (root.contains("pets") && root["pets"].is_object()) {
        snapshot.claude = parse_pet(root["pets"], "claude");
        snapshot.cmd = parse_pet(root["pets"], "cmd");
    }
    if (root.contains("sessions") && root["sessions"].is_array()) {
        for (const auto& item : root["sessions"]) {
            std::optional<Session> session = parse_session(item);
            if (session) {
                snapshot.sessions.push_back(*session);
            }
        }
    }
    return snapshot;
}

}
