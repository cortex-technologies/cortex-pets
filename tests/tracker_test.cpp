#include "check.hpp"

#include "core/files.hpp"
#include "core/process.hpp"
#include "core/store.hpp"
#include "core/tracker.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include <fcntl.h>
#include <unistd.h>

namespace {

struct FakeProc {
    std::uint64_t start = 42;
    bool alive = true;
    pets::ProcessOps ops() {
        pets::ProcessOps result;
        result.start_time = [this](int pid) -> std::optional<std::uint64_t> {
            if (pid <= 0)
                return std::nullopt;
            return start;
        };
        result.alive = [this](int pid, std::uint64_t value) { return pid > 0 && alive && value == start; };
        return result;
    }
};

nlohmann::json cmd_event(const std::string& name, const std::string& session, int pid) {
    nlohmann::json event = nlohmann::json::object();
    event["source"] = "cmd";
    event["event"] = name;
    event["session"] = session;
    event["pid"] = pid;
    event["cwd"] = "/home/me/Project";
    return event;
}

nlohmann::json claude_event(const std::string& name, const std::string& session, int pid) {
    nlohmann::json event = nlohmann::json::object();
    event["source"] = "claude";
    event["event"] = name;
    event["session"] = session;
    event["pid"] = pid;
    event["cwd"] = "/home/me/ClaudeProject";
    return event;
}

void test_cmd_states_and_helpers() {
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    double t = 100.0;
    CHECK(tracker.handle_event(cmd_event("run_start", "c1", 10), t));
    nlohmann::json model = cmd_event("model", "c1", 10);
    model["model"] = "deepseek/deepseek-v4.1-flash";
    tracker.handle_event(model, t + 0.1);
    nlohmann::json tool = cmd_event("tool", "c1", 10);
    tool["tool"] = "shell_command";
    tracker.handle_event(tool, t + 0.2);
    nlohmann::json read_tool = cmd_event("tool", "c1", 10);
    read_tool["tool"] = "Read";
    read_tool["file"] = "/a/b/c.py";
    tracker.handle_event(read_tool, t + 0.3);
    nlohmann::json end = cmd_event("run_end", "c1", 10);
    end["reason"] = "end_turn";
    end["text"] = "all done";
    tracker.handle_event(end, t + 1.0);
    nlohmann::json snap = tracker.snapshot();
    CHECK(snap["sessions"].size() == 1);
    nlohmann::json s = snap["sessions"][0];
    CHECK(s["state"] == "done");
    CHECK(s["model"] == "deepseek-v4.1-flash");
    CHECK(s["steps"] == 2);
    CHECK(s["said"] == "all done");
    CHECK(s["step"] == "Reading c.py");
    tracker.handle_event(cmd_event("session_end", "c1", 10), t + 1.1);
    CHECK(tracker.snapshot()["sessions"].size() == 1);
    CHECK(tracker.snapshot()["sessions"][0]["state"] == "done");
    CHECK(s["mood"] == "read");
    CHECK(s["project"] == "Project");
    CHECK(s["ended"].get<double>() > 0);

    tracker.handle_event(cmd_event("run_start", "c2", 10), t + 2.0);
    nlohmann::json aborted = cmd_event("run_end", "c2", 10);
    aborted["reason"] = "aborted";
    tracker.handle_event(aborted, t + 2.5);
    tracker.handle_event(cmd_event("run_start", "c3", 10), t + 3.0);
    nlohmann::json failed = cmd_event("run_end", "c3", 10);
    failed["reason"] = "other";
    tracker.handle_event(failed, t + 3.5);
    snap = tracker.snapshot();
    CHECK(snap["sessions"].size() == 3);
    CHECK(snap["sessions"][1]["pet"] == "cmd");
    CHECK(snap["sessions"][1]["state"] == "stopped");
    CHECK(snap["sessions"][2]["state"] == "failed");

    tracker.handle_event(cmd_event("run_start", "c4", 10), t + 4.0);
    nlohmann::json helper = cmd_event("helper_start", "c4", 10);
    helper["helper"] = "h1";
    tracker.handle_event(helper, t + 4.1);
    nlohmann::json helper_tool = cmd_event("helper_tool", "c4", 10);
    helper_tool["helper"] = "h1";
    helper_tool["tool"] = "read_file";
    tracker.handle_event(helper_tool, t + 4.2);
    snap = tracker.snapshot();
    CHECK(snap["sessions"].back()["helpers"].size() == 1);
    CHECK(snap["sessions"].back()["helpers"][0]["id"] == "h1");
    CHECK(snap["sessions"].back()["helpers"][0]["mood"] == "read");
    nlohmann::json end4 = cmd_event("run_end", "c4", 10);
    end4["reason"] = "end_turn";
    tracker.handle_event(end4, t + 5.0);
    snap = tracker.snapshot();
    CHECK(snap["sessions"].back()["state"] == "working");
    CHECK(snap["sessions"].back()["step"] == "Waiting for its helpers");
    CHECK(snap["sessions"].back()["mood"] == "wait");
    CHECK(snap["sessions"].back()["ended"].get<double>() == 0.0);
    nlohmann::json helper_stop = cmd_event("helper_stop", "c4", 10);
    helper_stop["helper"] = "h1";
    tracker.handle_event(helper_stop, t + 5.5);
    snap = tracker.snapshot();
    CHECK(snap["sessions"].back()["state"] == "done");
    CHECK(snap["sessions"].back()["helpers"].size() == 0);
    CHECK(snap["sessions"].back()["ended"].get<double>() > 0);
}

void test_reuse_order_expiry_crash() {
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    double t = 1000.0;
    tracker.handle_event(cmd_event("run_start", "a", 55), t);
    nlohmann::json tool = cmd_event("tool", "a", 55);
    tool["tool"] = "Edit";
    tool["file"] = "/p/x.php";
    tracker.handle_event(tool, t + 1.0);
    nlohmann::json end = cmd_event("run_end", "a", 55);
    end["reason"] = "end_turn";
    end["text"] = "first";
    tracker.handle_event(end, t + 2.0);
    tracker.handle_event(cmd_event("run_start", "b", 55), t + 3.0);
    nlohmann::json snap = tracker.snapshot();
    CHECK(snap["sessions"].size() == 2);
    CHECK(snap["sessions"][0]["id"] == "a");
    CHECK(snap["sessions"][1]["id"] == "b");

    tracker.handle_event(cmd_event("run_start", "a", 55), 2000.0);
    snap = tracker.snapshot();
    CHECK(snap["sessions"].size() == 2);
    CHECK(snap["sessions"][0]["id"] == "a");
    CHECK(snap["sessions"][0]["step"] == "Thinking");
    CHECK(snap["sessions"][0]["steps"] == 0);
    CHECK(snap["sessions"][0]["said"] == "");
    CHECK(snap["sessions"][0]["ended"].get<double>() == 0.0);
    CHECK(snap["sessions"][0]["started"].get<double>() == 2000.0);

    nlohmann::json tool2 = cmd_event("tool", "b", 55);
    tool2["tool"] = "shell_command";
    tracker.handle_event(tool2, 2001.0);
    nlohmann::json endb = cmd_event("run_end", "b", 55);
    endb["reason"] = "end_turn";
    tracker.handle_event(endb, 3000.0);
    tracker.tick(3299.0);
    CHECK(tracker.snapshot()["sessions"].size() == 2);
    tracker.tick(3300.0);
    CHECK(tracker.snapshot()["sessions"].size() == 1);
    CHECK(tracker.snapshot()["sessions"][0]["id"] == "a");

    tracker.handle_event(cmd_event("run_start", "f", 55), 4000.0);
    nlohmann::json fail = cmd_event("run_end", "f", 55);
    fail["reason"] = "error";
    tracker.handle_event(fail, 4001.0);
    tracker.tick(4001.0 + 3599.0);
    CHECK(tracker.snapshot()["sessions"].size() == 2);
    tracker.tick(4001.0 + 3600.0);
    CHECK(tracker.snapshot()["sessions"].size() == 1);

    tracker.handle_event(cmd_event("run_start", "crash", 88), 5000.0);
    tracker.tick(5001.0);
    CHECK(tracker.snapshot()["sessions"].back()["state"] == "working");
    proc.alive = false;
    tracker.tick(5001.7);
    snap = tracker.snapshot();
    CHECK(snap["sessions"].back()["state"] == "failed");
    CHECK(snap["sessions"].back()["ended"].get<double>() > 0);

    proc.alive = true;
    tracker.handle_event(cmd_event("run_start", "reusedpid", 89), 5100.0);
    tracker.tick(5100.7);
    CHECK(tracker.snapshot()["sessions"].back()["state"] == "working");
    proc.start = 43;
    tracker.tick(5101.4);
    CHECK(tracker.snapshot()["sessions"].back()["state"] == "failed");
}

void test_unknown_session() {
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    CHECK(!tracker.needs_tick());
    nlohmann::json event = cmd_event("tool", "unknown", 66);
    event["tool"] = "shell_command";
    CHECK(tracker.handle_event(event, 50.0));
    nlohmann::json snap = tracker.snapshot();
    CHECK(snap["sessions"].size() == 1);
    CHECK(snap["sessions"][0]["id"] == "unknown");
    CHECK(snap["sessions"][0]["state"] == "working");
    CHECK(snap["sessions"][0]["step"] == "Running a command");
    CHECK(snap["pets"]["cmd"]["seen"] == true);
    CHECK(tracker.needs_tick());
    CHECK(tracker.take_snapshot_changed());
    CHECK(!tracker.take_snapshot_changed());
    CHECK(tracker.take_state_changed());
    CHECK(!tracker.take_state_changed());
    CHECK(tracker.handle_event(cmd_event("session_end", "unknown", 66), 53.0));
    CHECK(tracker.snapshot()["sessions"][0]["state"] == "stopped");
    CHECK(tracker.snapshot()["sessions"][0]["ended"].get<double>() == 53.0);
}

void test_hide_show_minimize() {
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    nlohmann::json prompt = claude_event("UserPromptSubmit", "cs", 67);
    tracker.handle_event(prompt, 51.0);
    nlohmann::json snap = tracker.snapshot();
    CHECK(snap["pets"]["claude"]["seen"] == true);
    CHECK(snap["pets"]["claude"]["hidden"] == "no");

    CHECK(tracker.hide("cmd"));
    snap = tracker.snapshot();
    CHECK(snap["pets"]["cmd"]["hidden"] == "always");
    CHECK(snap["pets"]["claude"]["hidden"] == "no");
    CHECK(tracker.take_snapshot_changed());
    CHECK(tracker.take_state_changed());
    CHECK(!tracker.hide("cmd"));
    CHECK(!tracker.take_snapshot_changed());
    CHECK(!tracker.take_state_changed());
    CHECK(tracker.minimize("claude"));
    CHECK(tracker.snapshot()["pets"]["claude"]["hidden"] == "until-prompt");
    CHECK(tracker.take_snapshot_changed());
    CHECK(tracker.take_state_changed());

    tracker.handle_event(prompt, 52.0);
    CHECK(tracker.snapshot()["pets"]["claude"]["hidden"] == "no");
    CHECK(tracker.snapshot()["pets"]["cmd"]["hidden"] == "always");
    tracker.handle_event(prompt, 53.0);
    CHECK(tracker.snapshot()["pets"]["claude"]["hidden"] == "no");
    tracker.hide("claude");
    tracker.handle_event(prompt, 54.0);
    CHECK(tracker.snapshot()["pets"]["claude"]["hidden"] == "always");
    CHECK(tracker.show("claude"));
    CHECK(tracker.snapshot()["pets"]["claude"]["hidden"] == "no");
    tracker.hide("");
    snap = tracker.snapshot();
    CHECK(snap["pets"]["claude"]["hidden"] == "always");
    CHECK(snap["pets"]["cmd"]["hidden"] == "always");
    CHECK(tracker.show(""));
    snap = tracker.snapshot();
    CHECK(snap["pets"]["claude"]["hidden"] == "no");
    CHECK(snap["pets"]["cmd"]["hidden"] == "no");
    CHECK(!tracker.minimize(""));
    CHECK(!tracker.show("nope"));
    CHECK(!tracker.hide("nope"));
}

void test_claude_hook_states() {
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    nlohmann::json prompt = claude_event("UserPromptSubmit", "s", 31);
    tracker.handle_event(prompt, 10.0);
    nlohmann::json notification = claude_event("Notification", "s", 31);
    notification["kind"] = "permission_prompt";
    tracker.handle_event(notification, 11.0);
    CHECK(tracker.snapshot()["sessions"][0]["state"] == "waiting");
    nlohmann::json snap_before = tracker.snapshot();
    nlohmann::json ignored = claude_event("Notification", "s", 31);
    ignored["kind"] = "idle_prompt";
    CHECK(!tracker.handle_event(ignored, 12.0));
    CHECK(pets::parse_json_safe(pets::dump_safe(tracker.snapshot())) == snap_before);
    nlohmann::json permission = claude_event("PermissionRequest", "s", 31);
    tracker.handle_event(permission, 13.0);
    CHECK(tracker.snapshot()["sessions"][0]["state"] == "waiting");
    nlohmann::json session_end = claude_event("SessionEnd", "s", 31);
    tracker.handle_event(session_end, 14.0);
    CHECK(tracker.snapshot()["sessions"][0]["state"] == "stopped");
    tracker.handle_event(prompt, 20.0);
    CHECK(tracker.snapshot()["sessions"][0]["state"] == "working");
    nlohmann::json stop_failure = claude_event("StopFailure", "s", 31);
    tracker.handle_event(stop_failure, 21.0);
    CHECK(tracker.snapshot()["sessions"][0]["state"] == "failed");
    tracker.handle_event(prompt, 30.0);
    nlohmann::json stop = claude_event("Stop", "s", 31);
    tracker.handle_event(stop, 31.0);
    CHECK(tracker.snapshot()["sessions"][0]["state"] == "done");
    tracker.handle_event(session_end, 32.0);
    CHECK(tracker.snapshot()["sessions"].size() == 0);
}

void append_json_line(const std::filesystem::path& path, const nlohmann::json& value) {
    std::ofstream out(path, std::ios::binary | std::ios::app);
    out << pets::dump_safe(value) << "\n";
}

nlohmann::json title_entry(const std::string& type, const std::string& key, const std::string& title) {
    nlohmann::json entry = nlohmann::json::object();
    entry["type"] = type;
    entry[key] = title;
    entry["sessionId"] = "s";
    return entry;
}

std::filesystem::path make_temp_dir() {
    std::string pattern = "/tmp/cortex-pets-tracker-XXXXXX";
    char* created = mkdtemp(pattern.data());
    return created ? std::filesystem::path(created) : std::filesystem::path();
}

void test_titles() {
    std::filesystem::path temp = make_temp_dir();
    nlohmann::json prompt = claude_event("UserPromptSubmit", "t1", 71);
    prompt["transcript"] = (temp / "t1.jsonl").string();
    append_json_line(temp / "t1.jsonl", title_entry("custom-title", "customTitle", "Older title"));
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    tracker.handle_event(prompt, 1000.0);
    tracker.tick(1000.0);
    CHECK(tracker.snapshot()["sessions"][0]["title"] == "Older title");

    append_json_line(temp / "t1.jsonl", title_entry("ai-title", "aiTitle", "Automatic title"));
    tracker.tick(1000.7);
    CHECK(tracker.snapshot()["sessions"][0]["title"] == "Older title");

    tracker.handle_event(prompt, 1100.0);
    tracker.tick(1100.0);
    CHECK(tracker.snapshot()["sessions"][0]["title"] == "Older title");

    nlohmann::json custom = prompt;
    custom["session"] = "t2";
    custom["transcript"] = (temp / "t2.jsonl").string();
    append_json_line(temp / "t2.jsonl", title_entry("ai-title", "aiTitle", "First automatic"));
    append_json_line(temp / "t2.jsonl", title_entry("custom-title", "customTitle", ""));
    tracker.handle_event(custom, 1200.0);
    tracker.tick(1200.0);
    CHECK(tracker.snapshot()["sessions"].back()["title"] == "First automatic");
    append_json_line(temp / "t2.jsonl", title_entry("custom-title", "customTitle", "Chosen title"));
    tracker.tick(1200.7);
    CHECK(tracker.snapshot()["sessions"].back()["title"] == "Chosen title");
    append_json_line(temp / "t2.jsonl", title_entry("custom-title", "customTitle", ""));
    tracker.tick(1201.4);
    CHECK(tracker.snapshot()["sessions"].back()["title"] == "Chosen title");
    std::filesystem::remove_all(temp);
}

void test_expiry_and_tick() {
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    tracker.handle_event(cmd_event("run_start", "x", 10), 100.0);
    CHECK(tracker.needs_tick());
    tracker.handle_event(cmd_event("run_start", "y", 10), 100.0);
    tracker.handle_event(cmd_event("run_start", "z", 10), 100.0);
    nlohmann::json end_y = cmd_event("run_end", "y", 10);
    end_y["reason"] = "end_turn";
    tracker.handle_event(end_y, 200.0);
    tracker.handle_event(cmd_event("session_end", "z", 10), 150.0);
    CHECK(tracker.snapshot()["sessions"].size() == 3);
    CHECK(tracker.snapshot()["sessions"][1]["state"] == "done");
    CHECK(tracker.snapshot()["sessions"][2]["state"] == "stopped");
    double next = tracker.next_tick_at();
    CHECK(next <= 200.0 + 300.0 + 0.001);
    tracker.tick(449.0);
    CHECK(tracker.snapshot()["sessions"].size() == 3);
    tracker.tick(450.0);
    CHECK(tracker.snapshot()["sessions"].size() == 2);
    tracker.tick(499.0);
    CHECK(tracker.snapshot()["sessions"].size() == 2);
    tracker.tick(500.0);
    CHECK(tracker.snapshot()["sessions"].size() == 1);
    CHECK(tracker.snapshot()["sessions"][0]["id"] == "x");
}

void test_persisted_load_and_process() {
    pets::PersistedState saved;
    saved.claude.seen = true;
    saved.claude.hidden = pets::Hidden::Always;
    saved.cmd.seen = true;
    saved.cmd.hidden = pets::Hidden::UntilPrompt;
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    tracker.load(saved);
    nlohmann::json snap = tracker.snapshot();
    CHECK(snap["pets"]["claude"]["seen"] == true);
    CHECK(snap["pets"]["claude"]["hidden"] == "always");
    CHECK(snap["pets"]["cmd"]["hidden"] == "until-prompt");
    pets::PersistedState got = tracker.persisted();
    CHECK(got.claude.seen);
    CHECK(got.claude.hidden == pets::Hidden::Always);
    CHECK(got.cmd.hidden == pets::Hidden::UntilPrompt);
    CHECK(!tracker.take_snapshot_changed());
    CHECK(!tracker.take_state_changed());

    CHECK(pets::pid_exists(::getpid()));
    CHECK(!pets::pid_exists(2147483647));
    auto start = pets::process_start_time(::getpid());
    CHECK(start.has_value());
    if (start) {
        CHECK(pets::process_alive_with_start(::getpid(), *start));
        CHECK(!pets::process_alive_with_start(::getpid(), *start + 1));
    }
    int fd = ::open("/proc/self/comm", O_WRONLY);
    if (fd >= 0) {
        const char* comm = "a b)c";
        ssize_t ignored = ::write(fd, comm, 5);
        (void)ignored;
        ::close(fd);
        auto start2 = pets::process_start_time(::getpid());
        CHECK(start2.has_value());
        if (start && start2)
            CHECK(*start == *start2);
    }
}

void test_size_from_json() {
    CHECK(!pets::size_from_json(pets::parse_json_safe("{}")).has_value());
    CHECK(pets::size_from_json(pets::parse_json_safe(R"({"size":75})")) == 75);
    CHECK(!pets::size_from_json(pets::parse_json_safe(R"({"size":60})")).has_value());
    CHECK(!pets::size_from_json(pets::parse_json_safe(R"({"size":"75"})")).has_value());
    CHECK(!pets::size_from_json(pets::parse_json_safe(R"({"size":75.0})")).has_value());
    CHECK(!pets::size_from_json(pets::parse_json_safe(R"({"size":4294967371})")).has_value());
    CHECK(!pets::size_from_json(pets::parse_json_safe("[75]")).has_value());
    CHECK(pets::size_from_json(pets::parse_json_safe(R"({"size":50})")) == 50);
    CHECK(pets::size_from_json(pets::parse_json_safe(R"({"size":100})")) == 100);
}

void test_size() {
    FakeProc proc;
    {
        pets::Tracker tracker(proc.ops());
        CHECK(tracker.snapshot()["pets"]["claude"]["size"] == 100);
        CHECK(tracker.snapshot()["pets"]["cmd"]["size"] == 100);
        CHECK(tracker.persisted().claude.size == 100);
        CHECK(tracker.persisted().cmd.size == 100);
        CHECK(!tracker.take_snapshot_changed());
        CHECK(!tracker.take_state_changed());

        CHECK(tracker.set_size("claude", 75));
        CHECK(tracker.snapshot()["pets"]["claude"]["size"] == 75);
        CHECK(tracker.snapshot()["pets"]["cmd"]["size"] == 100);
        CHECK(tracker.take_snapshot_changed());
        CHECK(tracker.take_state_changed());

        CHECK(!tracker.set_size("claude", 75));
        CHECK(!tracker.take_snapshot_changed());
        CHECK(!tracker.take_state_changed());

        CHECK(tracker.set_size("", 50));
        CHECK(tracker.snapshot()["pets"]["claude"]["size"] == 50);
        CHECK(tracker.snapshot()["pets"]["cmd"]["size"] == 50);
        CHECK(tracker.take_snapshot_changed());
        CHECK(tracker.take_state_changed());

        CHECK(!tracker.set_size("claude", 60));
        CHECK(!tracker.set_size("nope", 75));
        CHECK(!tracker.set_size("", 40));
        CHECK(!tracker.set_size("", 0));
        CHECK(tracker.snapshot()["pets"]["claude"]["size"] == 50);
        CHECK(tracker.snapshot()["pets"]["cmd"]["size"] == 50);
        CHECK(tracker.persisted().claude.size == 50);
        CHECK(tracker.persisted().cmd.size == 50);
        CHECK(!tracker.take_snapshot_changed());
        CHECK(!tracker.take_state_changed());
    }
    {
        std::filesystem::path temp = make_temp_dir();
        pets::Tracker tracker(proc.ops());
        tracker.handle_event(claude_event("UserPromptSubmit", "s", 31), 10.0);
        tracker.hide("claude");
        CHECK(tracker.set_size("claude", 75));
        CHECK(tracker.set_size("cmd", 50));
        pets::PersistedState state = tracker.persisted();
        CHECK(pets::save_state(temp / "state.json", state));
        std::optional<std::string> text = pets::read_file(temp / "state.json");
        CHECK(text.has_value());
        if (text) {
            std::size_t hidden = text->find("\"hidden\": \"always\"");
            std::size_t size = text->find("\"size\": 75");
            CHECK(hidden != std::string::npos && size != std::string::npos && hidden < size);
        }
        pets::PersistedState loaded = pets::load_state(temp / "state.json");
        CHECK(loaded.claude.seen);
        CHECK(loaded.claude.hidden == pets::Hidden::Always);
        CHECK(loaded.claude.size == 75);
        CHECK(loaded.cmd.size == 50);

        auto write_state = [&](const std::string& name, const std::string& content) {
            std::filesystem::path path = temp / name;
            std::ofstream out(path);
            out << content;
            return path;
        };
        pets::PersistedState missing = pets::load_state(write_state(
            "missing.json",
            R"({"version":1,"pets":{"claude":{"seen":true,"hidden":"always"},"cmd":{"seen":true,"hidden":"until-prompt"}}})"));
        CHECK(missing.claude.size == 100);
        CHECK(missing.cmd.size == 100);
        CHECK(missing.claude.seen);
        CHECK(missing.claude.hidden == pets::Hidden::Always);
        CHECK(missing.cmd.seen);
        CHECK(missing.cmd.hidden == pets::Hidden::UntilPrompt);

        pets::PersistedState invalid = pets::load_state(write_state(
            "invalid.json",
            R"({"version":1,"pets":{"claude":{"seen":true,"hidden":"always","size":60},"cmd":{"seen":true,"hidden":"no","size":"75"}}})"));
        CHECK(invalid.claude.size == 100);
        CHECK(invalid.cmd.size == 100);
        CHECK(invalid.claude.seen);
        CHECK(invalid.claude.hidden == pets::Hidden::Always);
        CHECK(invalid.cmd.seen);
        CHECK(invalid.cmd.hidden == pets::Hidden::No);
        std::filesystem::remove_all(temp);
    }
}

}

int main() {
    test_cmd_states_and_helpers();
    test_reuse_order_expiry_crash();
    test_unknown_session();
    test_hide_show_minimize();
    test_claude_hook_states();
    test_titles();
    test_expiry_and_tick();
    test_persisted_load_and_process();
    test_size_from_json();
    test_size();
    return check_failures == 0 ? 0 : 1;
}
