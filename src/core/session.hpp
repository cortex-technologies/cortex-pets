#pragma once
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace pets {

struct Helper {
    std::string id;
    std::string model;
    std::string mood = "think";
};

bool operator==(const Helper& a, const Helper& b);
bool operator!=(const Helper& a, const Helper& b);

struct Session {
    std::string id;
    std::string pet;
    std::string project;
    std::string title;
    std::string model;
    std::string state = "working";
    std::string mood = "think";
    std::string step;
    std::string said;
    int steps = 0;
    double started = 0;
    double ended = 0;
    std::vector<Helper> helpers;
};

std::string hidden_name(int hidden);
bool valid_size(int size);
std::optional<int> size_from_json(const nlohmann::json& object);
nlohmann::json parse_json_safe(const std::string& text);
std::string dump_safe(const nlohmann::json& value);
std::string dump_safe(const nlohmann::ordered_json& value);

}
