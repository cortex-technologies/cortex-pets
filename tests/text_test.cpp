#include "check.hpp"

#include "core/session.hpp"
#include "core/text.hpp"

#include <string>

#include <nlohmann/json.hpp>

namespace {

bool valid_utf8(const std::string& text) {
    std::size_t i = 0;
    while (i < text.size()) {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) {
            ++i;
            continue;
        }
        std::size_t len;
        if ((c & 0xE0) == 0xC0) {
            len = 2;
        } else if ((c & 0xF0) == 0xE0) {
            len = 3;
        } else if ((c & 0xF8) == 0xF0) {
            len = 4;
        } else {
            return false;
        }
        if (i + len > text.size())
            return false;
        for (std::size_t k = 1; k < len; ++k) {
            if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80)
                return false;
        }
        i += len;
    }
    return true;
}

}

int main() {
    using namespace pets;

    CHECK(trim("  hello \t\n") == "hello");
    CHECK(trim("") == "");
    CHECK(trim(" \t\n") == "");
    CHECK(trim("hello") == "hello");

    CHECK(short_text("  **hello**   _world_  ") == "hello world");
    CHECK(short_text("one two three", 9) == "one two\xE2\x80\xA6");
    CHECK(short_text("abcdef", 4) == "abc\xE2\x80\xA6");
    CHECK(short_text("abcdef", 10) == "abcdef");

    std::string accents = "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9";
    std::string cut = short_text(accents, 3);
    CHECK(valid_utf8(cut));
    CHECK(cut == "\xC3\xA9\xC3\xA9\xE2\x80\xA6");

    std::string emoji = "\xF0\x9F\x98\x80\xF0\x9F\x98\x80\xF0\x9F\x98\x80";
    std::string emoji_cut = short_text(emoji, 2);
    CHECK(valid_utf8(emoji_cut));
    CHECK(emoji_cut == "\xF0\x9F\x98\x80\xE2\x80\xA6");

    std::string bad = std::string("a") + "\xFF" + "b";
    nlohmann::json payload = nlohmann::json::object();
    payload["text"] = bad;
    std::string dumped = dump_safe(payload);
    CHECK(!dumped.empty());
    CHECK(dumped.find("\xEF\xBF\xBD") != std::string::npos);

    CHECK(describe_tool("Edit", "/a/b/panel.py", "note") == "Editing panel.py");
    CHECK(describe_tool("read_file", "/x/y/main.c", "") == "Reading main.c");
    CHECK(describe_tool("write", "", "") == "Writing");
    CHECK(describe_tool("shell_command", "", "") == "Running a command");
    CHECK(describe_tool("shell_command", "", "list files") == "list files");
    CHECK(describe_tool("grep", "", "") == "Searching the code");
    CHECK(describe_tool("glob", "", "") == "Looking for files");
    CHECK(describe_tool("agent", "", "Explore the code") == "Explore the code");
    CHECK(describe_tool("mcp__srv__do_work", "", "") == "Do work");
    CHECK(describe_tool("some_tool", "", "") == "Some tool");

    CHECK(mood_of_tool("AskUserQuestion") == "wait");
    CHECK(mood_of_tool("ExitPlanMode") == "wait");
    CHECK(mood_of_tool("Read") == "read");
    CHECK(mood_of_tool("read_file") == "read");
    CHECK(mood_of_tool("Grep") == "read");
    CHECK(mood_of_tool("shell_command") == "work");
    CHECK(mood_of_tool("Edit") == "work");

    CHECK(model_name("claude-opus-4-5-20251101") == "opus");
    CHECK(model_name("claude-sonnet-4-5") == "sonnet");
    CHECK(model_name("claude-haiku-4-5") == "haiku");
    CHECK(model_name("claude-fable-1") == "fable");
    CHECK(model_name("deepseek/deepseek-v4.1-flash") == "deepseek-v4.1-flash");
    CHECK(model_name("plain-model") == "plain-model");
    CHECK(model_name("") == "");

    return check_failures == 0 ? 0 : 1;
}
