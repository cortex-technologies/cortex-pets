#include "core/text.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <vector>

namespace pets {

namespace {

std::string ascii_lower(std::string value) {
    for (char& c : value)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

std::string ascii_upper_first(std::string value) {
    if (!value.empty())
        value[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(value[0])));
    return value;
}

std::string trim_ascii(const std::string& value) {
    const char* ws = " \t\n\r\f\v";
    std::size_t begin = value.find_first_not_of(ws);
    if (begin == std::string::npos)
        return {};
    std::size_t end = value.find_last_not_of(ws);
    return value.substr(begin, end - begin + 1);
}

std::size_t utf8_char_length(unsigned char c) {
    if (c < 0x80)
        return 1;
    if ((c & 0xE0) == 0xC0)
        return 2;
    if ((c & 0xF0) == 0xE0)
        return 3;
    if ((c & 0xF8) == 0xF0)
        return 4;
    return 1;
}

bool valid_continuation(unsigned char c) {
    return (c & 0xC0) == 0x80;
}

std::size_t decode_char(const std::string& text, std::size_t pos, std::vector<std::size_t>& starts) {
    unsigned char first = static_cast<unsigned char>(text[pos]);
    std::size_t len = utf8_char_length(first);
    if (len > 1) {
        if (pos + len > text.size()) {
            len = 1;
        } else {
            bool ok = true;
            for (std::size_t i = 1; i < len; ++i) {
                if (!valid_continuation(static_cast<unsigned char>(text[pos + i]))) {
                    ok = false;
                    break;
                }
            }
            if (!ok)
                len = 1;
        }
    }
    starts.push_back(pos);
    return len;
}

std::string utf8_prefix(const std::string& text, std::size_t count) {
    std::vector<std::size_t> starts;
    std::size_t pos = 0;
    while (pos < text.size() && starts.size() < count + 1) {
        pos += decode_char(text, pos, starts);
    }
    if (starts.size() <= count)
        return text;
    return text.substr(0, starts[count]);
}

std::string clean_text(const std::string& input) {
    std::string out;
    bool pending_space = false;
    std::size_t pos = 0;
    while (pos < input.size()) {
        unsigned char c = static_cast<unsigned char>(input[pos]);
        std::size_t len = utf8_char_length(c);
        if (len > 1) {
            if (pos + len > input.size()) {
                len = 1;
            } else {
                bool ok = true;
                for (std::size_t i = 1; i < len; ++i) {
                    if (!valid_continuation(static_cast<unsigned char>(input[pos + i]))) {
                        ok = false;
                        break;
                    }
                }
                if (!ok)
                    len = 1;
            }
        }
        if (len == 1) {
            char ch = input[pos];
            if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\f' || ch == '\v') {
                if (!out.empty())
                    pending_space = true;
                ++pos;
                continue;
            }
            if (ch == '*' || ch == '_' || ch == '`' || ch == '#' || ch == '>' || ch == '|') {
                ++pos;
                continue;
            }
            if (pending_space) {
                out.push_back(' ');
                pending_space = false;
            }
            out.push_back(ch);
            ++pos;
        } else {
            if (pending_space) {
                out.push_back(' ');
                pending_space = false;
            }
            out.append(input, pos, len);
            pos += len;
        }
    }
    return out;
}

} // namespace

std::string short_text(const std::string& text, std::size_t limit) {
    std::string cleaned = clean_text(text);
    if (limit == 0)
        return {};
    std::vector<std::size_t> starts;
    std::size_t pos = 0;
    while (pos < cleaned.size())
        pos += decode_char(cleaned, pos, starts);
    if (starts.size() <= limit)
        return cleaned;
    std::string prefix = utf8_prefix(cleaned, limit - 1);
    std::size_t space = prefix.rfind(' ');
    if (space != std::string::npos)
        prefix = prefix.substr(0, space);
    return prefix + "\xE2\x80\xA6";
}

std::string describe_tool(const std::string& tool, const std::string& file, const std::string& note) {
    std::string key = ascii_lower(tool);
    const std::string verbs[][2] = {
        {"read_file", "Reading"}, {"read", "Reading"},       {"edit_file", "Editing"},
        {"edit", "Editing"},      {"write_file", "Writing"}, {"write", "Writing"},
    };
    for (const auto& entry : verbs) {
        if (key == entry[0]) {
            std::string name;
            if (!file.empty())
                name = std::filesystem::path(file).filename().string();
            if (name.empty())
                return entry[1];
            return trim_ascii(std::string(entry[1]) + " " + name);
        }
    }
    if (!trim_ascii(note).empty())
        return short_text(note, 80);
    if (key == "shell_command" || key == "bash")
        return "Running a command";
    if (key == "grep")
        return "Searching the code";
    if (key == "glob")
        return "Looking for files";
    if (key == "agent")
        return "Calling a helper";
    if (key == "websearch")
        return "Searching the web";
    if (key == "webfetch")
        return "Reading a web page";
    if (key == "askuserquestion")
        return "Waiting for your answer";
    if (key == "exitplanmode")
        return "Waiting for your approval";
    if (key == "skill")
        return "Opening a skill";
    if (key == "toolsearch")
        return "Looking for a tool";
    std::string name = tool;
    std::size_t sep = name.rfind("__");
    if (sep != std::string::npos)
        name = name.substr(sep + 2);
    for (char& c : name) {
        if (c == '_')
            c = ' ';
    }
    name = ascii_lower(name);
    name = ascii_upper_first(name);
    return short_text(name, 60);
}

std::string mood_of_tool(const std::string& tool) {
    std::string key = ascii_lower(tool);
    if (key == "askuserquestion" || key == "exitplanmode")
        return "wait";
    if (key == "read_file" || key == "read" || key == "grep" || key == "glob" || key == "webfetch" ||
        key == "websearch" || key == "toolsearch" || key == "read_directory") {
        return "read";
    }
    return "work";
}

std::string model_name(const std::string& id) {
    std::string lower = ascii_lower(id);
    const char* families[] = {"opus", "sonnet", "haiku", "fable"};
    for (const char* family : families) {
        if (lower.find(family) != std::string::npos)
            return family;
    }
    std::size_t slash = id.find('/');
    if (slash != std::string::npos)
        return id.substr(slash + 1);
    return id;
}

} // namespace pets
