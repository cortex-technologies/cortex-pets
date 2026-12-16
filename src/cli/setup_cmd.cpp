#include "cli/cli.hpp"
#include "core/setup.hpp"

#include <cstdio>
#include <iostream>
#include <string>

#include <unistd.h>

namespace {

std::string trim(const std::string& value) {
    const char* ws = " \t\n\r\f\v";
    std::size_t begin = value.find_first_not_of(ws);
    if (begin == std::string::npos)
        return {};
    std::size_t end = value.find_last_not_of(ws);
    return value.substr(begin, end - begin + 1);
}

int choose_tool(std::string& tool) {
    if (!isatty(STDIN_FILENO)) {
        std::fprintf(stderr, "cortex-pets: setup needs a tool name when not on a terminal\n");
        std::fprintf(stderr, "Try 'cortex-pets help setup' for more information.\n");
        return 2;
    }
    std::cout << "Choose a tool:\n";
    std::cout << "  1) claude\n";
    std::cout << "  2) cmd\n";
    std::cout << "> " << std::flush;
    std::string line;
    if (!std::getline(std::cin, line)) {
        std::fprintf(stderr, "Cancelled.\n");
        return 1;
    }
    std::string answer = trim(line);
    if (answer.empty()) {
        std::fprintf(stderr, "Cancelled.\n");
        return 1;
    }
    if (answer == "1") {
        tool = "claude";
        return 0;
    }
    if (answer == "2") {
        tool = "cmd";
        return 0;
    }
    std::fprintf(stderr, "cortex-pets: invalid choice '%s'\n", answer.c_str());
    return 2;
}

int apply_one(const std::string& tool, bool remove) {
    if (tool == "codex" || tool == "gemini") {
        std::fprintf(stderr, "%s is coming soon.\n", tool.c_str());
        return 1;
    }
    pets::SetupResult result;
    if (tool == "claude") {
        result = remove ? pets::setup_claude_remove() : pets::setup_claude_add();
    } else {
        result = remove ? pets::setup_cmd_remove() : pets::setup_cmd_add();
    }
    if (!result.ok) {
        std::fprintf(stderr, "cortex-pets: %s\n", result.message.c_str());
        return 1;
    }
    if (remove) {
        if (result.outcome == pets::SetupOutcome::Changed)
            std::printf("%s is no longer set up.\n", tool.c_str());
        else
            std::printf("%s is not set up.\n", tool.c_str());
    } else {
        if (result.outcome == pets::SetupOutcome::Changed)
            std::printf("%s is set up.\n", tool.c_str());
        else
            std::printf("%s is already set up.\n", tool.c_str());
    }
    return 0;
}

} // namespace

namespace pets::cli {

int run_setup(const std::string& tool, bool remove, bool all) {
    if (all) {
        int rc = 0;
        if (apply_one("claude", true) != 0)
            rc = 1;
        if (apply_one("cmd", true) != 0)
            rc = 1;
        return rc;
    }
    std::string chosen = tool;
    if (chosen.empty()) {
        int choice = choose_tool(chosen);
        if (choice != 0)
            return choice;
    }
    if (chosen != "claude" && chosen != "cmd" && chosen != "codex" && chosen != "gemini") {
        std::fprintf(stderr, "cortex-pets: unknown tool '%s'\n", chosen.c_str());
        return 2;
    }
    return apply_one(chosen, remove);
}

} // namespace pets::cli
