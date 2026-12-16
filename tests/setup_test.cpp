#include "check.hpp"

#include "core/mod_source.hpp"
#include "core/setup.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include <nlohmann/json.hpp>
#include <sys/stat.h>
#include <unistd.h>

namespace {

namespace fs = std::filesystem;

fs::path make_temp() {
    std::string pattern = "/tmp/cortex-pets-setup-XXXXXX";
    char* created = mkdtemp(pattern.data());
    return created ? fs::path(created) : fs::path();
}

void write_text(const fs::path& path, const std::string& content, mode_t mode = 0644) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
    out.close();
    ::chmod(path.c_str(), mode);
}

std::string read_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return content;
}

int count_backups(const fs::path& directory) {
    int count = 0;
    if (!fs::is_directory(directory))
        return 0;
    for (const auto& entry : fs::directory_iterator(directory)) {
        std::string name = entry.path().filename().string();
        if (name.rfind("settings.json.cortex-pets-", 0) == 0)
            ++count;
    }
    return count;
}

const char* kOriginal = "{\n"
                        "  \"theme\": \"dark\",\n"
                        "  \"hooks\": {\n"
                        "    \"PreToolUse\": [\n"
                        "      {\n"
                        "        \"matcher\": \"Bash\",\n"
                        "        \"hooks\": [\n"
                        "          {\n"
                        "            \"type\": \"command\",\n"
                        "            \"command\": \"other-tool\",\n"
                        "            \"timeout\": 3\n"
                        "          }\n"
                        "        ]\n"
                        "      }\n"
                        "    ],\n"
                        "    \"Stop\": [\n"
                        "      {\n"
                        "        \"hooks\": [\n"
                        "          {\n"
                        "            \"type\": \"command\",\n"
                        "            \"command\": \"echo hi\",\n"
                        "            \"timeout\": 1\n"
                        "          }\n"
                        "        ]\n"
                        "      }\n"
                        "    ]\n"
                        "  },\n"
                        "  \"zeta\": [\n"
                        "    1,\n"
                        "    2\n"
                        "  ]\n"
                        "}\n";

void test_claude_add_remove() {
    fs::path temp = make_temp();
    setenv("HOME", temp.c_str(), 1);
    fs::path config = temp / "claude";
    setenv("CLAUDE_CONFIG_DIR", config.c_str(), 1);
    fs::path settings = config / "settings.json";
    write_text(settings, kOriginal, 0640);

    pets::SetupResult add1 = pets::setup_claude_add();
    CHECK(add1.ok);
    CHECK(add1.outcome == pets::SetupOutcome::Changed);
    CHECK(add1.path == settings.string());
    std::string added = read_text(settings);
    CHECK(added.back() == '\n');
    CHECK(added.find("\n  \"theme\": \"dark\"") != std::string::npos);
    CHECK(added.find("\"theme\"") < added.find("\"hooks\""));
    CHECK(added.find("\"hooks\"") < added.find("\"zeta\""));
    nlohmann::ordered_json parsed = nlohmann::ordered_json::parse(added);
    CHECK(parsed["hooks"]["Stop"].size() == 2);
    CHECK(parsed["hooks"]["PreToolUse"].size() == 1);
    const char* events[] = {"UserPromptSubmit",  "Stop",      "StopFailure", "Notification",
                            "PermissionRequest", "SessionEnd"};
    for (const char* event : events) {
        CHECK(parsed["hooks"].contains(event));
        CHECK(parsed["hooks"][event].is_array());
        bool found = false;
        for (const auto& entry : parsed["hooks"][event]) {
            if (!entry.is_object() || !entry.contains("hooks"))
                continue;
            for (const auto& hook : entry["hooks"]) {
                if (hook.value("type", "") == "command" &&
                    hook.value("command", "") == "cortex-pets notify claude 2>/dev/null || true" &&
                    hook.value("timeout", 0) == 5) {
                    found = true;
                }
            }
        }
        CHECK(found);
    }
    CHECK(count_backups(config) == 1);
    for (const auto& entry : fs::directory_iterator(config)) {
        std::string name = entry.path().filename().string();
        if (name.rfind("settings.json.cortex-pets-", 0) == 0) {
            CHECK(read_text(entry.path()) == kOriginal);
        }
    }
    struct stat info {};
    ::stat(settings.c_str(), &info);
    CHECK((info.st_mode & 07777) == 0640);

    pets::SetupResult add2 = pets::setup_claude_add();
    CHECK(add2.ok);
    CHECK(add2.outcome == pets::SetupOutcome::Unchanged);
    CHECK(read_text(settings) == added);
    CHECK(count_backups(config) == 1);

    pets::SetupResult remove1 = pets::setup_claude_remove();
    CHECK(remove1.ok);
    CHECK(remove1.outcome == pets::SetupOutcome::Changed);
    CHECK(read_text(settings) == kOriginal);

    int backups_before = count_backups(config);
    pets::SetupResult remove2 = pets::setup_claude_remove();
    CHECK(remove2.ok);
    CHECK(remove2.outcome == pets::SetupOutcome::Unchanged);
    CHECK(count_backups(config) == backups_before);
    fs::remove_all(temp);
}

void test_claude_fresh_and_invalid() {
    fs::path temp = make_temp();
    setenv("HOME", temp.c_str(), 1);
    fs::path config = temp / "fresh";
    setenv("CLAUDE_CONFIG_DIR", config.c_str(), 1);
    fs::path settings = config / "settings.json";
    pets::SetupResult add = pets::setup_claude_add();
    CHECK(add.ok);
    CHECK(add.outcome == pets::SetupOutcome::Changed);
    CHECK(fs::exists(settings));
    CHECK(count_backups(config) == 0);
    pets::SetupResult remove = pets::setup_claude_remove();
    CHECK(remove.ok);
    CHECK(remove.outcome == pets::SetupOutcome::Changed);
    CHECK(read_text(settings) == "{}\n");
    pets::SetupResult remove_again = pets::setup_claude_remove();
    CHECK(remove_again.outcome == pets::SetupOutcome::Unchanged);

    fs::path bad_config = temp / "bad";
    setenv("CLAUDE_CONFIG_DIR", bad_config.c_str(), 1);
    fs::path bad = bad_config / "settings.json";
    write_text(bad, "{not json");
    pets::SetupResult bad_add = pets::setup_claude_add();
    CHECK(!bad_add.ok);
    CHECK(read_text(bad) == "{not json");
    CHECK(count_backups(bad_config) == 0);
    pets::SetupResult bad_remove = pets::setup_claude_remove();
    CHECK(!bad_remove.ok);
    CHECK(read_text(bad) == "{not json");

    fs::path type_config = temp / "type";
    setenv("CLAUDE_CONFIG_DIR", type_config.c_str(), 1);
    fs::path type_file = type_config / "settings.json";
    write_text(type_file, "{\"hooks\": []}\n");
    pets::SetupResult type_add = pets::setup_claude_add();
    CHECK(!type_add.ok);
    CHECK(read_text(type_file) == "{\"hooks\": []}\n");
    write_text(type_file, "{\n  \"hooks\": {\n    \"Stop\": \"bad\"\n  }\n}\n");
    pets::SetupResult type_add2 = pets::setup_claude_add();
    CHECK(!type_add2.ok);
    CHECK(read_text(type_file) == "{\n  \"hooks\": {\n    \"Stop\": \"bad\"\n  }\n}\n");
    pets::SetupResult type_remove = pets::setup_claude_remove();
    CHECK(!type_remove.ok);
    fs::remove_all(temp);
}

void test_claude_symlink() {
    fs::path temp = make_temp();
    setenv("HOME", temp.c_str(), 1);
    fs::path config = temp / "claude";
    setenv("CLAUDE_CONFIG_DIR", config.c_str(), 1);
    fs::path real_dir = temp / "dotfiles";
    fs::path real_file = real_dir / "settings.json";
    write_text(real_file, kOriginal);
    fs::create_directories(config);
    fs::path link = config / "settings.json";
    fs::create_symlink(fs::path("..") / "dotfiles" / "settings.json", link);
    CHECK(fs::is_symlink(fs::symlink_status(link)));
    pets::SetupResult add = pets::setup_claude_add();
    CHECK(add.ok);
    CHECK(add.outcome == pets::SetupOutcome::Changed);
    CHECK(add.path == real_file.string());
    CHECK(fs::is_symlink(fs::symlink_status(link)));
    CHECK(read_text(real_file) != kOriginal);
    CHECK(count_backups(real_dir) == 1);
    pets::SetupResult remove = pets::setup_claude_remove();
    CHECK(remove.ok);
    CHECK(remove.outcome == pets::SetupOutcome::Changed);
    CHECK(fs::is_symlink(fs::symlink_status(link)));
    CHECK(read_text(real_file) == kOriginal);
    fs::remove_all(temp);
}

void test_cmd() {
    fs::path temp = make_temp();
    setenv("HOME", temp.c_str(), 1);
    fs::path target = temp / ".commandcode" / "mods" / "cortex-pets.ts";
    pets::SetupResult add = pets::setup_cmd_add();
    CHECK(add.ok);
    CHECK(add.outcome == pets::SetupOutcome::Changed);
    CHECK(fs::exists(target));
    std::string content = read_text(target);
    CHECK(content == std::string(cortex_pets_mod_source()));
    CHECK(content.rfind("const CORTEX_PETS_MOD = '0.1.0';", 0) == 0);
    pets::SetupResult add2 = pets::setup_cmd_add();
    CHECK(add2.ok);
    CHECK(add2.outcome == pets::SetupOutcome::Unchanged);
    pets::SetupResult remove = pets::setup_cmd_remove();
    CHECK(remove.ok);
    CHECK(remove.outcome == pets::SetupOutcome::Changed);
    CHECK(!fs::exists(target));
    pets::SetupResult remove2 = pets::setup_cmd_remove();
    CHECK(remove2.ok);
    CHECK(remove2.outcome == pets::SetupOutcome::Unchanged);
    write_text(target, "not ours\n");
    pets::SetupResult foreign_add = pets::setup_cmd_add();
    CHECK(!foreign_add.ok);
    CHECK(foreign_add.message == target.string() + " was not created by cortex-pets");
    CHECK(read_text(target) == "not ours\n");
    pets::SetupResult foreign = pets::setup_cmd_remove();
    CHECK(!foreign.ok);
    CHECK(foreign.message == target.string() + " was not created by cortex-pets");
    CHECK(read_text(target) == "not ours\n");
    fs::remove_all(temp);
}

void test_cmd_symlink() {
    fs::path temp = make_temp();
    setenv("HOME", temp.c_str(), 1);
    fs::path mods = temp / ".commandcode" / "mods";
    fs::create_directories(mods);
    fs::path real_dir = temp / "dotfiles";
    fs::path real_file = real_dir / "cortex-pets.ts";
    write_text(real_file, "const CORTEX_PETS_MOD = 'old';\n", 0640);
    fs::path link = mods / "cortex-pets.ts";
    fs::create_symlink(fs::path("..") / ".." / "dotfiles" / "cortex-pets.ts", link);
    CHECK(fs::is_symlink(fs::symlink_status(link)));
    pets::SetupResult add = pets::setup_cmd_add();
    CHECK(add.ok);
    CHECK(add.outcome == pets::SetupOutcome::Changed);
    CHECK(add.path == real_file.string());
    CHECK(fs::is_symlink(fs::symlink_status(link)));
    CHECK(read_text(real_file) == std::string(cortex_pets_mod_source()));
    struct stat info {};
    ::stat(real_file.c_str(), &info);
    CHECK((info.st_mode & 07777) == 0640);
    pets::SetupResult remove = pets::setup_cmd_remove();
    CHECK(remove.ok);
    CHECK(remove.outcome == pets::SetupOutcome::Changed);
    CHECK(remove.path == real_file.string());
    CHECK(fs::is_symlink(fs::symlink_status(link)));
    CHECK(!fs::exists(real_file));
    CHECK(!fs::exists(link));
    fs::remove_all(temp);
}

}

int main() {
    test_claude_add_remove();
    test_claude_fresh_and_invalid();
    test_claude_symlink();
    test_cmd();
    test_cmd_symlink();
    return check_failures == 0 ? 0 : 1;
}
