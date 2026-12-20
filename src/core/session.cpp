#include "core/session.hpp"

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
