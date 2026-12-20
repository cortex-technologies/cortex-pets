#include "cortex_pets_version.hpp"

#include "cli/cli.hpp"

#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

namespace {

using pets::cli::run_daemon;
using pets::cli::run_demo;
using pets::cli::run_hide;
using pets::cli::run_notify;
using pets::cli::run_service_verb;
using pets::cli::run_setup;
using pets::cli::run_show;
using pets::cli::run_size;
using pets::cli::run_status;

const char* kMainHelp = R"(Usage: cortex-pets <command> [options]

Small floating windows with a creature that plays while a coding agent works.

Commands:
  start, stop           Start or stop the service now
  enable, disable       Turn starting at login on or off
  status                Service, windows and sessions
  show, hide [pet]      Show or hide the windows
  size [pet] [percent]  Show or set the window size
  demo                  Run the window demo
  setup [tool]          Connect a tool
  setup --remove [tool] Disconnect a tool

Internal:
  daemon                Watch the agents and serve snapshots
  notify <tool>         Send a hook event to the daemon
  help [command]        Show help for a command

Options:
  -h, --help            Show this help
  -V, --version         Show version

See 'cortex-pets help <command>' for more.
)";

bool is_known_command(const std::string& name) {
    return name == "start" || name == "stop" || name == "enable" || name == "disable" || name == "status" ||
           name == "show" || name == "hide" || name == "size" || name == "demo" || name == "setup" ||
           name == "daemon" || name == "notify" || name == "help";
}

std::string command_help(const std::string& command) {
    if (command == "start") {
        return R"(Usage: cortex-pets start

Start the service now.

Options:
  -h, --help    Show this help
)";
    }
    if (command == "stop") {
        return R"(Usage: cortex-pets stop

Stop the service now.

Options:
  -h, --help    Show this help
)";
    }
    if (command == "enable") {
        return R"(Usage: cortex-pets enable

Start the service at login.

Options:
  -h, --help    Show this help
)";
    }
    if (command == "disable") {
        return R"(Usage: cortex-pets disable

Do not start the service at login.

Options:
  -h, --help    Show this help
)";
    }
    if (command == "status") {
        return R"(Usage: cortex-pets status [--json]

Service, windows and sessions; exit 3 if the service is off.

Options:
  --json        Print the raw snapshot
  -h, --help    Show this help
)";
    }
    if (command == "show") {
        return R"(Usage: cortex-pets show [pet]

Show the windows; needs the service.

Arguments:
  pet           claude or cmd

Options:
  -h, --help    Show this help
)";
    }
    if (command == "hide") {
        return R"(Usage: cortex-pets hide [pet]

Hide the windows until shown again; needs the service.

Arguments:
  pet           claude or cmd

Options:
  -h, --help    Show this help
)";
    }
    if (command == "size") {
        return R"(Usage: cortex-pets size [pet] [percent]

Show or set the size of the windows. Works with or without the service.

Arguments:
  pet           claude or cmd; both when left out
  percent       50, 75 or 100; prints the size when left out

Options:
  -h, --help    Show this help
)";
    }
    if (command == "demo") {
        return R"(Usage: cortex-pets demo

Show the window demo. Works with or without the service.

Options:
  -h, --help    Show this help
)";
    }
    if (command == "setup") {
        return R"(Usage: cortex-pets setup [--remove] [--all] [tool]

Connect a tool, or disconnect it with --remove.

Arguments:
  tool          claude or cmd

Options:
  --remove      Disconnect the tool
  --all         Disconnect every tool, with --remove
  -h, --help    Show this help
)";
    }
    if (command == "daemon") {
        return R"(Usage: cortex-pets daemon

Watch the agents and serve snapshots.

Options:
  -h, --help    Show this help
)";
    }
    if (command == "notify") {
        return R"(Usage: cortex-pets notify <tool>

Send a hook event from stdin to the daemon.

Arguments:
  tool          claude or cmd

Options:
  -h, --help    Show this help
)";
    }
    if (command == "help") {
        return R"(Usage: cortex-pets help [command]

Show help for a command.

Options:
  -h, --help    Show this help
)";
    }
    return {};
}

int usage_error(const std::string& message, const std::string& hint_command) {
    std::fprintf(stderr, "cortex-pets: %s\n", message.c_str());
    if (!hint_command.empty()) {
        std::fprintf(stderr, "Try 'cortex-pets help %s' for more information.\n", hint_command.c_str());
    } else {
        std::fprintf(stderr, "Try 'cortex-pets --help' for more information.\n");
    }
    return 2;
}

bool has_help_flag(const std::vector<std::string>& args, std::size_t start) {
    for (std::size_t i = start; i < args.size(); ++i) {
        if (args[i] == "-h" || args[i] == "--help")
            return true;
    }
    return false;
}

bool valid_pet(const std::string& pet) {
    return pet == "claude" || pet == "cmd";
}

int parse_size_value(const std::string& text) {
    std::string value = text;
    if (!value.empty() && value.back() == '%')
        value.pop_back();
    if (value == "50")
        return 50;
    if (value == "75")
        return 75;
    if (value == "100")
        return 100;
    return 0;
}

bool starts_with_digit(const std::string& text) {
    return !text.empty() && text[0] >= '0' && text[0] <= '9';
}

bool starts_with_dash(const std::string& text) {
    return !text.empty() && text[0] == '-';
}

int unknown_command(const std::string& name) {
    return usage_error("unknown command '" + name + "'", "");
}

int no_arguments(const std::string& command, const std::vector<std::string>& args, std::size_t start) {
    for (std::size_t i = start; i < args.size(); ++i) {
        return usage_error("unexpected argument '" + args[i] + "'", command);
    }
    return 0;
}

}

int main(int argc, char** argv) {
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i)
        args.emplace_back(argv[i]);
    if (args.empty()) {
        std::cout << kMainHelp;
        return 0;
    }
    const std::string& first = args[0];
    if (first == "-h" || first == "--help") {
        std::cout << kMainHelp;
        return 0;
    }
    if (first == "-V" || first == "--version") {
        std::cout << "cortex-pets " << CORTEX_PETS_VERSION << "\n";
        return 0;
    }
    if (!is_known_command(first))
        return unknown_command(first);
    if (has_help_flag(args, 1)) {
        std::cout << command_help(first);
        return 0;
    }
    if (first == "help") {
        if (args.size() == 1) {
            std::cout << kMainHelp;
            return 0;
        }
        if (args.size() > 2)
            return usage_error("unexpected argument '" + args[2] + "'", "help");
        if (!is_known_command(args[1]))
            return unknown_command(args[1]);
        std::cout << command_help(args[1]);
        return 0;
    }
    if (first == "start" || first == "stop" || first == "enable" || first == "disable" || first == "daemon") {
        int rc = no_arguments(first, args, 1);
        if (rc != 0)
            return rc;
        if (first == "daemon")
            return run_daemon();
        return run_service_verb(first);
    }
    if (first == "status") {
        bool json = false;
        for (std::size_t i = 1; i < args.size(); ++i) {
            if (args[i] == "--json") {
                json = true;
            } else {
                return usage_error("unexpected argument '" + args[i] + "'", "status");
            }
        }
        return run_status(json);
    }
    if (first == "show" || first == "hide") {
        if (args.size() > 2)
            return usage_error("unexpected argument '" + args[2] + "'", first);
        std::string pet;
        if (args.size() == 2) {
            pet = args[1];
            if (!pet.empty() && pet[0] == '-')
                return usage_error("unexpected argument '" + pet + "'", first);
            if (!valid_pet(pet))
                return usage_error("unknown pet '" + pet + "'", first);
        }
        if (first == "show")
            return run_show(pet);
        return run_hide(pet);
    }
    if (first == "size") {
        std::string pet;
        int size = 0;
        if (args.size() >= 2) {
            const std::string& first_arg = args[1];
            if (valid_pet(first_arg)) {
                pet = first_arg;
                if (args.size() >= 3) {
                    int parsed = parse_size_value(args[2]);
                    if (parsed == 0) {
                        if (starts_with_dash(args[2]))
                            return usage_error("unexpected argument '" + args[2] + "'", "size");
                        return usage_error("unknown size '" + args[2] + "'; choose 50, 75 or 100", "size");
                    }
                    size = parsed;
                    if (args.size() > 3)
                        return usage_error("unexpected argument '" + args[3] + "'", "size");
                }
            } else {
                int parsed = parse_size_value(first_arg);
                if (parsed != 0) {
                    size = parsed;
                    if (args.size() > 2)
                        return usage_error("unexpected argument '" + args[2] + "'", "size");
                } else if (starts_with_digit(first_arg)) {
                    return usage_error("unknown size '" + first_arg + "'; choose 50, 75 or 100", "size");
                } else if (starts_with_dash(first_arg)) {
                    return usage_error("unexpected argument '" + first_arg + "'", "size");
                } else {
                    return usage_error("unknown pet '" + first_arg + "'", "size");
                }
            }
        }
        return run_size(pet, size);
    }
    if (first == "demo") {
        int rc = no_arguments("demo", args, 1);
        if (rc != 0)
            return rc;
        return run_demo();
    }
    if (first == "notify") {
        if (args.size() < 2)
            return usage_error("notify requires a tool", "notify");
        if (args.size() > 2)
            return usage_error("unexpected argument '" + args[2] + "'", "notify");
        if (!valid_pet(args[1]))
            return usage_error("unknown pet '" + args[1] + "'", "notify");
        return run_notify(args[1]);
    }
    if (first == "setup") {
        bool remove = false;
        bool all = false;
        std::string tool;
        for (std::size_t i = 1; i < args.size(); ++i) {
            if (args[i] == "--remove") {
                remove = true;
            } else if (args[i] == "--all") {
                all = true;
            } else if ((!args[i].empty() && args[i][0] == '-') || !tool.empty()) {
                return usage_error("unexpected argument '" + args[i] + "'", "setup");
            } else {
                tool = args[i];
            }
        }
        if (all && !remove)
            return usage_error("--all needs --remove", "setup");
        if (all && !tool.empty())
            return usage_error("--all cannot be combined with a tool", "setup");
        if (!tool.empty() && tool != "claude" && tool != "cmd" && tool != "codex" && tool != "gemini") {
            return usage_error("unknown tool '" + tool + "'", "setup");
        }
        return run_setup(tool, remove, all);
    }
    return unknown_command(first);
}
