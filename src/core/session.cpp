#include "core/session.hpp"

#include <cstdint>

namespace pets {

bool operator==(const Helper& a, const Helper& b) {
    return a.id == b.id && a.model == b.model && a.mood == b.mood;
}

bool operator!=(const Helper& a, const Helper& b) {
    return !(a == b);
}

std::string hidden_name(int hidden) {
    if (hidden == 1)
        return "until-prompt";
    if (hidden == 2)
        return "always";
    return "no";
}

bool valid_size(int size) {
    return size == 50 || size == 75 || size == 100;
}

std::optional<int> size_from_json(const nlohmann::json& object) {
    if (!object.is_object())
        return std::nullopt;
    auto it = object.find("size");
    if (it == object.end() || !it->is_number_integer())
        return std::nullopt;
    if (it->is_number_unsigned()) {
        std::uint64_t raw = it->get<std::uint64_t>();
        if (raw == 50 || raw == 75 || raw == 100)
            return static_cast<int>(raw);
        return std::nullopt;
    }
    std::int64_t raw = it->get<std::int64_t>();
    if (raw == 50 || raw == 75 || raw == 100)
        return static_cast<int>(raw);
    return std::nullopt;
}

nlohmann::json parse_json_safe(const std::string& text) {
    try {
        nlohmann::json value = nlohmann::json::parse(text, nullptr, false);
        if (value.is_discarded())
            return nlohmann::json();
        return value;
    } catch (...) {
        return nlohmann::json();
    }
}

std::string dump_safe(const nlohmann::json& value) {
    return value.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

std::string dump_safe(const nlohmann::ordered_json& value) {
    return value.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

}
