#pragma once
#include <cstdint>
#include <string>

namespace pets {

enum class SetupOutcome : std::uint8_t { Changed, Unchanged };

struct SetupResult {
    bool ok = true;
    SetupOutcome outcome = SetupOutcome::Unchanged;
    std::string path;
    std::string message;
};

SetupResult setup_claude_add();
SetupResult setup_claude_remove();
SetupResult setup_cmd_add();
SetupResult setup_cmd_remove();

}
