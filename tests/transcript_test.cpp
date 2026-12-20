#include "check.hpp"

#include "core/tracker.hpp"

#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>

#include <nlohmann/json.hpp>
#include <sys/time.h>
#include <unistd.h>

namespace {

namespace fs = std::filesystem;

struct FakeProc {
    std::uint64_t start = 100;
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

fs::path make_temp() {
    std::string pattern = "/tmp/cortex-pets-transcript-XXXXXX";
    char* created = mkdtemp(pattern.data());
    return created ? fs::path(created) : fs::path();
}

std::string iso(double value) {
    std::time_t seconds = static_cast<std::time_t>(std::floor(value));
    struct tm parts {};
    gmtime_r(&seconds, &parts);
    char buffer[64];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S", &parts);
    int millis = static_cast<int>(std::llround((value - std::floor(value)) * 1000.0));
    char output[96];
    std::snprintf(output, sizeof(output), "%s.%03dZ", buffer, millis);
    return output;
}

void append_raw(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::app);
    out << text;
}

void append_line(const fs::path& path, const nlohmann::json& value) {
    append_raw(path, pets::dump_safe(value) + "\n");
}

nlohmann::json text_block(const std::string& text) {
    nlohmann::json block = nlohmann::json::object();
    block["type"] = "text";
    block["text"] = text;
    return block;
}

nlohmann::json tool_block(const std::string& name, const nlohmann::json& input) {
    nlohmann::json block = nlohmann::json::object();
    block["type"] = "tool_use";
    block["name"] = name;
    block["input"] = input;
    return block;
}

nlohmann::json user_entry(double stamp, const nlohmann::json& content, bool is_meta = false) {
    nlohmann::json message = nlohmann::json::object();
    message["role"] = "user";
    message["content"] = content;
    nlohmann::json entry = nlohmann::json::object();
    entry["type"] = "user";
    entry["timestamp"] = iso(stamp);
    if (is_meta)
        entry["isMeta"] = true;
    entry["message"] = message;
    return entry;
}

nlohmann::json assistant_entry(double stamp, const nlohmann::json& content, const std::string& model = "",
                               const std::string& stop_reason = "", bool is_api_error = false, bool sidechain = false) {
    nlohmann::json message = nlohmann::json::object();
    message["role"] = "assistant";
    message["content"] = content;
    if (!model.empty())
        message["model"] = model;
    if (!stop_reason.empty())
        message["stop_reason"] = stop_reason;
    nlohmann::json entry = nlohmann::json::object();
    entry["type"] = "assistant";
    entry["timestamp"] = iso(stamp);
    if (is_api_error)
        entry["isApiErrorMessage"] = true;
    if (sidechain)
        entry["isSidechain"] = true;
    entry["message"] = message;
    return entry;
}

nlohmann::json prompt_event(const std::string& session, const fs::path& transcript, const std::string& cwd) {
    nlohmann::json event = nlohmann::json::object();
    event["source"] = "claude";
    event["event"] = "UserPromptSubmit";
    event["session"] = session;
    event["pid"] = 77;
    event["cwd"] = cwd;
    event["transcript"] = transcript.string();
    return event;
}

nlohmann::json stop_event(const std::string& session, const fs::path& transcript, const std::string& cwd) {
    nlohmann::json event = nlohmann::json::object();
    event["source"] = "claude";
    event["event"] = "Stop";
    event["session"] = session;
    event["pid"] = 77;
    event["cwd"] = cwd;
    event["transcript"] = transcript.string();
    return event;
}

void set_mtime(const fs::path& path, double seconds) {
    struct timeval times[2];
    times[0].tv_sec = static_cast<time_t>(seconds);
    times[0].tv_usec = 0;
    times[1] = times[0];
    ::utimes(path.c_str(), times);
}

void test_flow_and_expiry() {
    fs::path temp = make_temp();
    fs::path transcript = temp / "session.jsonl";
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    double t = 1000.0;
    tracker.handle_event(prompt_event("s1", transcript, "/work/Mapping"), t);
    nlohmann::json snap = tracker.snapshot();
    CHECK(snap["sessions"].size() == 1);
    CHECK(snap["sessions"][0]["state"] == "working");
    CHECK(snap["sessions"][0]["step"] == "Thinking");
    CHECK(snap["sessions"][0]["project"] == "Mapping");
    CHECK(snap["sessions"][0]["mood"] == "think");
    CHECK(snap["pets"]["claude"]["seen"] == true);

    tracker.tick(t);
    append_line(transcript, user_entry(t + 1.0, nlohmann::json::array({text_block("hi there")})));
    tracker.tick(t + 1.0);
    snap = tracker.snapshot();
    CHECK(snap["sessions"][0]["state"] == "working");
    CHECK(snap["sessions"][0]["step"] == "Thinking");

    nlohmann::json input_edit = nlohmann::json::object();
    input_edit["file_path"] = "/x/panel.py";
    nlohmann::json input_read = nlohmann::json::object();
    input_read["path"] = "/x/README.md";
    nlohmann::json content = nlohmann::json::array(
        {text_block("Let me look at **panel**."), tool_block("Edit", input_edit), tool_block("Read", input_read)});
    append_line(transcript, assistant_entry(t + 1.5, content, "claude-opus-4-5", "tool_use"));
    tracker.tick(t + 2.0);
    snap = tracker.snapshot();
    CHECK(snap["sessions"][0]["said"] == "Let me look at panel.");
    CHECK(snap["sessions"][0]["steps"] == 2);
    CHECK(snap["sessions"][0]["step"] == "Reading README.md");
    CHECK(snap["sessions"][0]["mood"] == "read");
    CHECK(snap["sessions"][0]["model"] == "opus");
    CHECK(snap["sessions"][0]["state"] == "working");

    append_line(transcript, assistant_entry(t + 3.0, nlohmann::json::array({text_block("Done!")}), "", "end_turn"));
    tracker.tick(t + 3.7);
    snap = tracker.snapshot();
    CHECK(snap["sessions"][0]["state"] == "done");
    CHECK(snap["sessions"][0]["said"] == "Done!");
    double ended = snap["sessions"][0]["ended"].get<double>();
    CHECK(ended > 0);
    tracker.tick(ended + 299.0);
    CHECK(tracker.snapshot()["sessions"].size() == 1);
    tracker.tick(ended + 300.0);
    CHECK(tracker.snapshot()["sessions"].size() == 0);
    fs::remove_all(temp);
}

void test_interruption_and_api_error() {
    fs::path temp = make_temp();
    fs::path transcript = temp / "states.jsonl";
    FakeProc proc;
    {
        pets::Tracker tracker(proc.ops());
        double t = 1000.0;
        tracker.handle_event(prompt_event("interrupted", transcript, "/p/A"), t);
        tracker.tick(t);
        append_line(transcript,
                    user_entry(t + 0.5, nlohmann::json::array({text_block("[Request interrupted by user]")})));
        tracker.tick(t + 1.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "stopped");
        CHECK(tracker.snapshot()["sessions"][0]["ended"].get<double>() > 0);
    }
    {
        pets::Tracker tracker(proc.ops());
        double t = 1100.0;
        tracker.handle_event(prompt_event("failed", transcript, "/p/B"), t);
        tracker.tick(t);
        append_line(transcript, assistant_entry(t + 0.5, nlohmann::json::array(), "", "", true));
        tracker.tick(t + 1.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "failed");
        double ended = tracker.snapshot()["sessions"][0]["ended"].get<double>();
        CHECK(ended > 0);
        tracker.tick(ended + 3599.0);
        CHECK(tracker.snapshot()["sessions"].size() == 1);
        tracker.tick(ended + 3600.0);
        CHECK(tracker.snapshot()["sessions"].size() == 0);
    }
    {
        pets::Tracker tracker(proc.ops());
        double base = 2000.0;
        fs::path old_transcript = temp / "old.jsonl";
        tracker.handle_event(prompt_event("old", old_transcript, "/p/C"), base);
        append_line(old_transcript,
                    assistant_entry(base - 10.0, nlohmann::json::array({tool_block("Edit", nlohmann::json::object())}),
                                    "claude-sonnet-4-5", "end_turn"));
        tracker.tick(base + 1.0);
        nlohmann::json snap = tracker.snapshot();
        CHECK(snap["sessions"][0]["state"] == "working");
        CHECK(snap["sessions"][0]["model"] == "sonnet");
        CHECK(snap["sessions"][0]["steps"] == 0);
        CHECK(snap["sessions"][0]["step"] == "Thinking");
        append_line(old_transcript, assistant_entry(base + 1.5, nlohmann::json::array(), "", "end_turn", false, true));
        tracker.tick(base + 2.0);
        snap = tracker.snapshot();
        CHECK(snap["sessions"][0]["state"] == "working");
        CHECK(snap["sessions"][0]["steps"] == 0);
        CHECK(snap["sessions"][0]["step"] == "Thinking");
    }
    fs::remove_all(temp);
}

void test_half_line_truncation_and_huge_line() {
    fs::path temp = make_temp();
    fs::path transcript = temp / "half.jsonl";
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    double t = 1000.0;
    tracker.handle_event(prompt_event("half", transcript, "/p/H"), t);
    std::string full = pets::dump_safe(assistant_entry(t + 1.0, nlohmann::json::array({text_block("half")})));
    std::size_t split = full.size() / 2;
    append_raw(transcript, full.substr(0, split));
    tracker.tick(t + 1.0);
    CHECK(tracker.snapshot()["sessions"][0]["said"] == "");
    CHECK(tracker.snapshot()["sessions"][0]["state"] == "working");
    append_raw(transcript, full.substr(split) + "\n");
    tracker.tick(t + 2.0);
    CHECK(tracker.snapshot()["sessions"][0]["said"] == "half");

    fs::path tail = temp / "tail.txt";
    append_raw(tail, "one\ntwo\n");
    pets::LineReader reader(tail, 0);
    std::vector<std::string> lines = reader.poll();
    CHECK(lines.size() == 2);
    CHECK(lines[0] == "one");
    CHECK(lines[1] == "two");
    {
        std::ofstream out(tail, std::ios::binary | std::ios::trunc);
        out << "three\n";
    }
    lines = reader.poll();
    CHECK(lines.size() == 1);
    CHECK(lines[0] == "three");

    fs::path huge = temp / "huge.txt";
    std::string big(9 * 1024 * 1024, 'x');
    {
        std::ofstream out(huge, std::ios::binary | std::ios::trunc);
        out << big << "\nok\n";
    }
    pets::LineReader huge_reader(huge, 0);
    lines = huge_reader.poll();
    CHECK(lines.size() == 1);
    CHECK(lines[0] == "ok");
    fs::remove_all(temp);
}

void test_subagents() {
    fs::path temp = make_temp();
    fs::path transcript = temp / "session.jsonl";
    fs::path subagents = temp / "session" / "subagents";
    fs::create_directories(subagents / "nested");
    fs::path helper = subagents / "nested" / "agent-a1.jsonl";
    append_line(helper, assistant_entry(5000.5, nlohmann::json::array({tool_block("Read", nlohmann::json::object())}),
                                        "claude-haiku-4-5", "", false, false));
    fs::path meta = helper;
    meta.replace_extension(".meta.json");
    nlohmann::json meta_false = nlohmann::json::object();
    meta_false["model"] = "haiku";
    meta_false["finished"] = false;
    append_raw(meta, pets::dump_safe(meta_false) + "\n");

    fs::path compact = subagents / "agent-compact.jsonl";
    append_line(compact,
                assistant_entry(5000.5, nlohmann::json::array({tool_block("Edit", nlohmann::json::object())})));
    fs::path old = subagents / "agent-old.jsonl";
    append_line(old, assistant_entry(4000.5, nlohmann::json::array({tool_block("Read", nlohmann::json::object())})));
    set_mtime(old, 4000.0);
    fs::path stopped_helper = subagents / "agent-done.jsonl";
    append_line(stopped_helper, assistant_entry(5000.5, nlohmann::json::array(), "", "end_turn"));
    fs::path done_meta = stopped_helper;
    done_meta.replace_extension(".meta.json");
    nlohmann::json meta_true = nlohmann::json::object();
    meta_true["model"] = "haiku";
    meta_true["finished"] = true;
    append_raw(done_meta, pets::dump_safe(meta_true) + "\n");

    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    double t = 5000.0;
    tracker.handle_event(prompt_event("sub", transcript, "/p/S"), t);
    tracker.tick(t);
    nlohmann::json snap = tracker.snapshot();
    CHECK(snap["sessions"][0]["helpers"].size() == 1);
    CHECK(snap["sessions"][0]["helpers"][0]["id"] == "agent-a1");
    CHECK(snap["sessions"][0]["helpers"][0]["model"] == "haiku");
    CHECK(snap["sessions"][0]["helpers"][0]["mood"] == "read");
    CHECK(snap["sessions"][0]["state"] == "working");

    append_line(transcript, assistant_entry(5000.9, nlohmann::json::array(), "", "end_turn"));
    tracker.tick(5000.7);
    snap = tracker.snapshot();
    CHECK(snap["sessions"][0]["state"] == "working");
    CHECK(snap["sessions"][0]["step"] == "Waiting for its helpers");
    CHECK(snap["sessions"][0]["mood"] == "wait");
    CHECK(snap["sessions"][0]["helpers"].size() == 1);
    CHECK(snap["sessions"][0]["ended"].get<double>() == 0.0);

    {
        std::ofstream out(meta, std::ios::binary | std::ios::trunc);
        out << pets::dump_safe(meta_true) << "\n";
    }
    tracker.tick(5001.4);
    snap = tracker.snapshot();
    CHECK(snap["sessions"][0]["state"] == "done");
    CHECK(snap["sessions"][0]["helpers"].size() == 0);
    CHECK(snap["sessions"][0]["ended"].get<double>() > 0);
    fs::remove_all(temp);
}

nlohmann::json title_entry(const std::string& type, const std::string& key, const std::string& title) {
    nlohmann::json entry = nlohmann::json::object();
    entry["type"] = type;
    entry[key] = title;
    entry["sessionId"] = "t";
    return entry;
}

std::string session_title(const fs::path& path, const std::string& session) {
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    tracker.handle_event(prompt_event(session, path, "/p/T"), 1000.0);
    tracker.tick(1000.0);
    return tracker.snapshot()["sessions"][0]["title"].get<std::string>();
}

void append_padding(const fs::path& path, std::size_t bytes) {
    append_raw(path, std::string(bytes, 'p') + "\n");
}

void test_older_titles() {
    fs::path temp = make_temp();
    fs::path old_only = temp / "old.jsonl";
    append_line(old_only, title_entry("custom-title", "customTitle", "Old custom"));
    append_line(old_only, title_entry("ai-title", "aiTitle", "Old automatic"));
    append_padding(old_only, 500 * 1024);
    CHECK(session_title(old_only, "old-only") == "Old custom");

    fs::path new_only = temp / "new.jsonl";
    append_padding(new_only, 500 * 1024);
    append_line(new_only, title_entry("custom-title", "customTitle", "New custom"));
    CHECK(session_title(new_only, "new-only") == "New custom");

    fs::path both_custom = temp / "both-custom.jsonl";
    append_line(both_custom, title_entry("custom-title", "customTitle", "Old custom"));
    append_padding(both_custom, 500 * 1024);
    append_line(both_custom, title_entry("custom-title", "customTitle", "New custom"));
    CHECK(session_title(both_custom, "both-custom") == "New custom");

    fs::path both_ai = temp / "both-ai.jsonl";
    append_line(both_ai, title_entry("ai-title", "aiTitle", "Old automatic"));
    append_padding(both_ai, 500 * 1024);
    append_line(both_ai, title_entry("ai-title", "aiTitle", "New automatic"));
    CHECK(session_title(both_ai, "both-ai") == "New automatic");

    fs::path custom_old_ai_new = temp / "custom-ai.jsonl";
    append_line(custom_old_ai_new, title_entry("custom-title", "customTitle", "Old custom"));
    append_padding(custom_old_ai_new, 500 * 1024);
    append_line(custom_old_ai_new, title_entry("ai-title", "aiTitle", "New automatic"));
    CHECK(session_title(custom_old_ai_new, "custom-ai") == "Old custom");

    fs::path huge = temp / "huge-titles.jsonl";
    append_line(huge, title_entry("custom-title", "customTitle", "Before huge"));
    append_raw(huge, std::string(9 * 1024 * 1024, 'h') + "\n");
    append_line(huge, title_entry("custom-title", "customTitle", "After huge"));
    append_padding(huge, 500 * 1024);
    CHECK(session_title(huge, "huge") == "After huge");
    pets::TranscriptTitles titles = pets::find_titles(huge, fs::file_size(huge));
    CHECK(titles.custom == "After huge");
    CHECK(titles.ai.empty());
    fs::remove_all(temp);
}

void test_waiting_and_timeout() {
    fs::path temp = make_temp();
    {
        fs::path transcript = temp / "waiting.jsonl";
        FakeProc proc;
        pets::Tracker tracker(proc.ops());
        double t = 6000.0;
        tracker.handle_event(prompt_event("wait", transcript, "/p/W"), t);
        tracker.tick(t);

        nlohmann::json notification = nlohmann::json::object();
        notification["source"] = "claude";
        notification["event"] = "Notification";
        notification["session"] = "wait";
        notification["pid"] = 77;
        notification["cwd"] = "/p/W";
        notification["transcript"] = transcript.string();
        notification["kind"] = "permission_prompt";
        tracker.handle_event(notification, 6010.0);
        tracker.tick(6010.0);
        nlohmann::json snap = tracker.snapshot();
        CHECK(snap["sessions"][0]["state"] == "waiting");
        CHECK(snap["sessions"][0]["mood"] == "wait");

        append_line(transcript, assistant_entry(6005.0, nlohmann::json::array({text_block("old")})));
        tracker.tick(6010.7);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "waiting");

        append_line(transcript, assistant_entry(6020.0, nlohmann::json::array({text_block("answer")})));
        tracker.tick(6011.4);
        snap = tracker.snapshot();
        CHECK(snap["sessions"][0]["state"] == "working");
        CHECK(snap["sessions"][0]["step"] == "Thinking");
        CHECK(snap["sessions"][0]["mood"] == "think");
        CHECK(snap["sessions"][0]["said"] == "answer");
    }
    {
        fs::path never = temp / "never.jsonl";
        FakeProc proc;
        pets::Tracker tracker(proc.ops());
        double base = 7000.0;
        tracker.handle_event(prompt_event("never", never, "/p/N"), base);
        tracker.tick(base + 1.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "working");
        tracker.tick(base + 59.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "working");
        tracker.tick(base + 60.0);
        nlohmann::json snap = tracker.snapshot();
        CHECK(snap["sessions"][0]["state"] == "stopped");
        CHECK(snap["sessions"][0]["ended"].get<double>() > 0);
    }
    fs::remove_all(temp);
}

void test_mid_turn_prompt() {
    fs::path temp = make_temp();
    {
        fs::path transcript = temp / "mid.jsonl";
        FakeProc proc;
        pets::Tracker tracker(proc.ops());
        double t = 8000.0;
        tracker.handle_event(prompt_event("mid", transcript, "/p/M"), t);
        tracker.tick(t);
        append_line(transcript, user_entry(t + 1.0, nlohmann::json::array({text_block("hi")})));
        tracker.tick(t + 1.0);
        tracker.handle_event(prompt_event("mid", transcript, "/p/M"), t + 2.0);
        tracker.tick(t + 2.0);
        tracker.tick(t + 62.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "working");
        tracker.tick(t + 122.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "working");
        tracker.tick(t + 602.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "working");
        tracker.handle_event(stop_event("mid", transcript, "/p/M"), t + 603.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "done");
    }
    {
        fs::path transcript = temp / "twice.jsonl";
        FakeProc proc;
        pets::Tracker tracker(proc.ops());
        double t = 8500.0;
        tracker.handle_event(prompt_event("twice", transcript, "/p/T"), t);
        tracker.tick(t);
        append_line(transcript, user_entry(t + 1.0, nlohmann::json::array({text_block("hi")})));
        tracker.tick(t + 1.0);
        tracker.handle_event(prompt_event("twice", transcript, "/p/T"), t + 2.0);
        tracker.tick(t + 62.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "working");
        tracker.handle_event(prompt_event("twice", transcript, "/p/T"), t + 63.0);
        tracker.tick(t + 63.0);
        tracker.tick(t + 123.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "working");
        tracker.tick(t + 663.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "working");
    }
    fs::remove_all(temp);
}

void test_timeout_revival() {
    fs::path temp = make_temp();
    {
        fs::path transcript = temp / "revive.jsonl";
        FakeProc proc;
        pets::Tracker tracker(proc.ops());
        double base = 9000.0;
        tracker.handle_event(prompt_event("revive", transcript, "/p/R"), base);
        tracker.tick(base);
        tracker.tick(base + 59.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "working");
        tracker.tick(base + 60.0);
        nlohmann::json snap = tracker.snapshot();
        CHECK(snap["sessions"][0]["state"] == "stopped");
        CHECK(snap["sessions"][0]["ended"].get<double>() > 0);
        nlohmann::json input = nlohmann::json::object();
        input["file_path"] = "/x/panel.py";
        append_line(transcript, assistant_entry(base + 61.0, nlohmann::json::array({tool_block("Edit", input)}),
                                                "claude-sonnet-4-5", "tool_use"));
        tracker.tick(base + 61.0);
        snap = tracker.snapshot();
        CHECK(snap["sessions"][0]["state"] == "working");
        CHECK(snap["sessions"][0]["ended"].get<double>() == 0.0);
        CHECK(snap["sessions"][0]["step"] == "Editing panel.py");
        CHECK(snap["sessions"][0]["mood"] == "work");
        CHECK(snap["sessions"][0]["steps"] == 1);
        CHECK(snap["sessions"][0]["model"] == "sonnet");
    }
    {
        fs::path transcript = temp / "revive-done.jsonl";
        FakeProc proc;
        pets::Tracker tracker(proc.ops());
        double base = 9500.0;
        tracker.handle_event(prompt_event("revive-done", transcript, "/p/R"), base);
        tracker.tick(base);
        tracker.tick(base + 60.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "stopped");
        append_line(transcript,
                    assistant_entry(base + 61.0, nlohmann::json::array({text_block("Finished")}), "", "end_turn"));
        tracker.tick(base + 61.0);
        nlohmann::json snap = tracker.snapshot();
        CHECK(snap["sessions"][0]["state"] == "done");
        CHECK(snap["sessions"][0]["ended"].get<double>() > 0);
        CHECK(snap["sessions"][0]["said"] == "Finished");
    }
    fs::remove_all(temp);
}

void test_timeout_restrictions() {
    fs::path temp = make_temp();
    {
        fs::path transcript = temp / "after-timeout-interrupt.jsonl";
        FakeProc proc;
        pets::Tracker tracker(proc.ops());
        double base = 10000.0;
        tracker.handle_event(prompt_event("after-interrupt", transcript, "/p/I"), base);
        tracker.tick(base);
        tracker.tick(base + 60.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "stopped");
        append_line(transcript,
                    user_entry(base + 61.0, nlohmann::json::array({text_block("[Request interrupted by user]")})));
        tracker.tick(base + 61.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "stopped");
        nlohmann::json input = nlohmann::json::object();
        input["file_path"] = "/x/panel.py";
        append_line(transcript, assistant_entry(base + 62.0, nlohmann::json::array({tool_block("Edit", input)}),
                                                "claude-opus-4-5", "tool_use"));
        tracker.tick(base + 70.0);
        nlohmann::json snap = tracker.snapshot();
        CHECK(snap["sessions"][0]["state"] == "stopped");
        CHECK(snap["sessions"][0]["steps"] == 0);
        CHECK(tracker.next_tick_at() > base + 300.0);
    }
    {
        fs::path transcript = temp / "interrupted.jsonl";
        FakeProc proc;
        pets::Tracker tracker(proc.ops());
        double base = 11000.0;
        tracker.handle_event(prompt_event("interrupted", transcript, "/p/J"), base);
        tracker.tick(base);
        append_line(transcript,
                    user_entry(base + 1.0, nlohmann::json::array({text_block("[Request interrupted by user]")})));
        tracker.tick(base + 1.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "stopped");
        append_line(transcript, assistant_entry(base + 2.0, nlohmann::json::array(), "", "end_turn"));
        tracker.tick(base + 2.0);
        CHECK(tracker.snapshot()["sessions"][0]["state"] == "stopped");
    }
    fs::remove_all(temp);
}

void test_timeout_expiry() {
    fs::path temp = make_temp();
    fs::path transcript = temp / "timeout-expire.jsonl";
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    double base = 12000.0;
    tracker.handle_event(prompt_event("expire", transcript, "/p/E"), base);
    tracker.tick(base);
    tracker.tick(base + 60.0);
    CHECK(tracker.snapshot()["sessions"][0]["state"] == "stopped");
    double now = base + 60.0;
    CHECK(tracker.next_tick_at() > now);
    int steps = 0;
    while (!tracker.snapshot()["sessions"].empty() && steps < 500) {
        double next = tracker.next_tick_at();
        CHECK(next > now);
        now = next;
        tracker.tick(now);
        ++steps;
    }
    CHECK(tracker.snapshot()["sessions"].empty());
    fs::remove_all(temp);
}

void test_prompt_after_done() {
    fs::path temp = make_temp();
    fs::path transcript = temp / "done-prompt.jsonl";
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    double base = 13000.0;
    tracker.handle_event(prompt_event("done", transcript, "/p/D"), base);
    tracker.tick(base);
    append_line(transcript, user_entry(base + 1.0, nlohmann::json::array({text_block("first")})));
    tracker.tick(base + 1.0);
    append_line(transcript, assistant_entry(base + 2.0, nlohmann::json::array({text_block("Done!")}), "", "end_turn"));
    tracker.tick(base + 2.0);
    CHECK(tracker.snapshot()["sessions"][0]["state"] == "done");
    tracker.handle_event(prompt_event("done", transcript, "/p/D"), base + 10.0);
    tracker.tick(base + 10.0);
    tracker.tick(base + 69.0);
    CHECK(tracker.snapshot()["sessions"][0]["state"] == "working");
    tracker.tick(base + 70.0);
    nlohmann::json snap = tracker.snapshot();
    CHECK(snap["sessions"][0]["state"] == "stopped");
    CHECK(snap["sessions"][0]["ended"].get<double>() > 0);
    fs::remove_all(temp);
}

void test_title_after_turn_end() {
    fs::path temp = make_temp();
    fs::path transcript = temp / "done-title.jsonl";
    FakeProc proc;
    pets::Tracker tracker(proc.ops());
    double base = 14000.0;
    tracker.handle_event(prompt_event("done-title", transcript, "/p/T"), base);
    tracker.tick(base);
    append_raw(transcript, pets::dump_safe(assistant_entry(base + 1.0, nlohmann::json::array(), "", "end_turn")) +
                               "\n" + pets::dump_safe(title_entry("ai-title", "aiTitle", "After turn")) + "\n");
    tracker.tick(base + 1.0);
    nlohmann::json snap = tracker.snapshot();
    CHECK(snap["sessions"][0]["state"] == "done");
    CHECK(snap["sessions"][0]["title"] == "After turn");
    fs::remove_all(temp);
}

}

int main() {
    test_flow_and_expiry();
    test_interruption_and_api_error();
    test_half_line_truncation_and_huge_line();
    test_subagents();
    test_waiting_and_timeout();
    test_mid_turn_prompt();
    test_timeout_revival();
    test_timeout_restrictions();
    test_timeout_expiry();
    test_prompt_after_done();
    test_title_after_turn_end();
    test_older_titles();
    return check_failures == 0 ? 0 : 1;
}
