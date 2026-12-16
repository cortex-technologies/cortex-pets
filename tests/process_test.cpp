#include "check.hpp"

#include "core/process.hpp"

#include <string>
#include <vector>

namespace {

void test_is_claude_program() {
    CHECK(pets::is_claude_program("claude", {}));
    CHECK(pets::is_claude_program("other", {"/usr/local/bin/claude"}));
    CHECK(pets::is_claude_program("node", {"/usr/bin/node", "/x/bin/claude"}));
    CHECK(pets::is_claude_program("node", {"/usr/bin/node", "/x/node_modules/@anthropic-ai/claude-code/cli.js"}));
    CHECK(pets::is_claude_program("bun", {"bun", "claude"}));
    CHECK(!pets::is_claude_program("sh", {"sh", "-c", "cortex-pets notify claude 2>/dev/null || true"}));
    CHECK(!pets::is_claude_program("vim", {"vim", "claude.md"}));
    CHECK(!pets::is_claude_program("claude-notes", {}));
    CHECK(!pets::is_claude_program("other", {"claude-notes"}));
    CHECK(!pets::is_claude_program("node", {"node", "server.js"}));
    CHECK(!pets::is_claude_program("", {}));
    CHECK(!pets::is_claude_program("node", {"node"}));
}

}

int main() {
    test_is_claude_program();
    return check_failures == 0 ? 0 : 1;
}
