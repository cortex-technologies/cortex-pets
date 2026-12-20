#pragma once
#include "core/session.hpp"

#include <optional>
#include <string>
#include <vector>

namespace pets::view {

struct PetView {
    bool seen = false;
    bool visible = false;
    int size = 100;
};

struct Snapshot {
    PetView claude;
    PetView cmd;
    std::vector<Session> sessions;
};

std::optional<Snapshot> parse_snapshot(const std::string& line);

}
