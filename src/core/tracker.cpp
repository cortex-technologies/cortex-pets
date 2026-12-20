#include "core/tracker.hpp"
#include "cortex_pets_version.hpp"

#include "core/paths.hpp"
#include "core/process.hpp"
#include "core/text.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>

namespace pets {

namespace {

constexpr double kPollInterval = 0.7;
constexpr double kPromptTimeout = 60.0;
constexpr double kDoneExpiry = 300.0;
constexpr double kFailedExpiry = 3600.0;

bool has_trimmed_text(const std::string& value) {
    return value.find_first_not_of(" \t\n\r\f\v") != std::string::npos;
}

std::string project_from_cwd(const std::string& cwd) {
    if (cwd.empty())
        return {};
    std::filesystem::path path(cwd);
    return path.lexically_normal().filename().string();
}

std::string json_string(const nlohmann::json& object, const char* key) {
    if (!object.is_object() || !object.contains(key))
        return {};
    const auto& value = object[key];
    if (value.is_string())
        return value.get<std::string>();
    return {};
}

std::string title_from_entry(const nlohmann::json& value, const std::string& type) {
    std::string title;
    if (type == "custom-title") {
        title = json_string(value, "customTitle");
        if (title.empty())
            title = json_string(value, "custom_title");
    } else {
        title = json_string(value, "aiTitle");
        if (title.empty())
            title = json_string(value, "ai_title");
    }
    if (title.empty())
        title = json_string(value, "title");
    return title;
}

bool json_truthy(const nlohmann::json& object, const char* key) {
    if (!object.is_object() || !object.contains(key))
        return false;
    const auto& value = object[key];
    if (value.is_boolean())
        return value.get<bool>();
    if (value.is_number_integer())
        return value.get<long long>() != 0;
    return false;
}

int json_int(const nlohmann::json& object, const char* key, int fallback) {
    if (!object.is_object() || !object.contains(key))
        return fallback;
    const auto& value = object[key];
    if (value.is_number_integer())
        return value.get<int>();
    if (value.is_number_unsigned())
        return static_cast<int>(value.get<unsigned int>());
    return fallback;
}

bool is_claude_event(const std::string& event) {
    return event == "UserPromptSubmit" || event == "Stop" || event == "StopFailure" || event == "Notification" ||
           event == "PermissionRequest" || event == "SessionEnd";
}

bool is_cmd_event(const std::string& event) {
    return event == "run_start" || event == "model" || event == "tool" || event == "helper_start" ||
           event == "helper_tool" || event == "helper_stop" || event == "run_end" || event == "session_end";
}

}

ProcessOps default_process_ops() {
    ProcessOps ops;
    ops.start_time = [](int pid) { return process_start_time(pid); };
    ops.alive = [](int pid, std::uint64_t start) { return process_alive_with_start(pid, start); };
    return ops;
}

Tracker::Tracker(ProcessOps ops)
    : ops_(std::move(ops)) {
    cached_snapshot_ = build_snapshot();
    cached_persisted_ = build_persisted();
}

int Tracker::pet_index(const std::string& pet) {
    if (pet == "claude")
        return 0;
    if (pet == "cmd")
        return 1;
    return -1;
}

bool Tracker::is_terminal(const std::string& state) {
    return state == "done" || state == "failed" || state == "stopped";
}

void Tracker::load(const PersistedState& state) {
    pets_[0] = state.claude;
    pets_[1] = state.cmd;
    entries_.clear();
    snapshot_changed_ = false;
    state_changed_ = false;
    cached_snapshot_ = build_snapshot();
    cached_persisted_ = build_persisted();
}

PersistedState Tracker::persisted() const {
    PersistedState state;
    state.claude = pets_[0];
    state.cmd = pets_[1];
    return state;
}

PetState Tracker::pet_state(const std::string& pet) const {
    int idx = pet_index(pet);
    if (idx < 0)
        return PetState{};
    return pets_[idx];
}

nlohmann::ordered_json Tracker::build_persisted() const {
    nlohmann::ordered_json root = nlohmann::ordered_json::object();
    auto make_pet = [](const PetState& state) {
        nlohmann::ordered_json out = nlohmann::ordered_json::object();
        out["seen"] = state.seen;
        out["hidden"] = hidden_name(static_cast<int>(state.hidden));
        out["size"] = state.size;
        return out;
    };
    root["pets"] = nlohmann::ordered_json::object();
    root["pets"]["claude"] = make_pet(pets_[0]);
    root["pets"]["cmd"] = make_pet(pets_[1]);
    return root;
}

nlohmann::ordered_json Tracker::build_snapshot() const {
    nlohmann::ordered_json root = nlohmann::ordered_json::object();
    root["type"] = "state";
    root["version"] = CORTEX_PETS_VERSION;
    nlohmann::ordered_json pet_map = nlohmann::ordered_json::object();
    auto make_pet = [](const PetState& state) {
        nlohmann::ordered_json out = nlohmann::ordered_json::object();
        out["seen"] = state.seen;
        out["hidden"] = hidden_name(static_cast<int>(state.hidden));
        out["size"] = state.size;
        return out;
    };
    pet_map["claude"] = make_pet(pets_[0]);
    pet_map["cmd"] = make_pet(pets_[1]);
    root["pets"] = pet_map;
    nlohmann::ordered_json sessions = nlohmann::ordered_json::array();
    for (const Entry& entry : entries_) {
        const Session& session = entry.session;
        nlohmann::ordered_json item = nlohmann::ordered_json::object();
        item["id"] = session.id;
        item["pet"] = session.pet;
        item["project"] = session.project;
        item["title"] = session.title;
        item["model"] = session.model;
        item["state"] = session.state;
        item["mood"] = session.mood;
        item["step"] = session.step;
        item["said"] = session.said;
        item["steps"] = session.steps;
        item["started"] = session.started;
        item["ended"] = session.ended;
        nlohmann::ordered_json helpers = nlohmann::ordered_json::array();
        for (const Helper& helper : session.helpers) {
            nlohmann::ordered_json h = nlohmann::ordered_json::object();
            h["id"] = helper.id;
            h["model"] = helper.model;
            h["mood"] = helper.mood;
            helpers.push_back(h);
        }
        item["helpers"] = helpers;
        sessions.push_back(item);
    }
    root["sessions"] = sessions;
    return root;
}

bool Tracker::refresh() {
    bool changed_now = false;
    nlohmann::ordered_json snap = build_snapshot();
    if (snap != cached_snapshot_) {
        cached_snapshot_ = std::move(snap);
        snapshot_changed_ = true;
        changed_now = true;
    }
    nlohmann::ordered_json pers = build_persisted();
    if (pers != cached_persisted_) {
        cached_persisted_ = std::move(pers);
        state_changed_ = true;
    }
    return changed_now;
}

bool Tracker::take_snapshot_changed() {
    bool value = snapshot_changed_;
    snapshot_changed_ = false;
    return value;
}

bool Tracker::take_state_changed() {
    bool value = state_changed_;
    state_changed_ = false;
    return value;
}

bool Tracker::snapshot_changed() const {
    return snapshot_changed_;
}

bool Tracker::state_changed() const {
    return state_changed_;
}

std::vector<Session> Tracker::sessions() const {
    std::vector<Session> result;
    result.reserve(entries_.size());
    for (const Entry& entry : entries_)
        result.push_back(entry.session);
    return result;
}

nlohmann::ordered_json Tracker::snapshot() const {
    return cached_snapshot_;
}

Tracker::Entry* Tracker::find_entry(const std::string& pet, const std::string& id) {
    for (Entry& entry : entries_) {
        if (entry.session.pet == pet && entry.session.id == id)
            return &entry;
    }
    return nullptr;
}

void Tracker::remove_entry(Entry& entry) {
    auto it =
        std::find_if(entries_.begin(), entries_.end(), [&](const Entry& candidate) { return &candidate == &entry; });
    if (it != entries_.end())
        entries_.erase(it);
}

void Tracker::reset_prompt(Entry& entry, double now) {
    entry.session.started = now;
    entry.session.steps = 0;
    entry.session.said.clear();
    entry.session.ended = 0;
    entry.session.helpers.clear();
    entry.session.state = "working";
    entry.session.step = "Thinking";
    entry.session.mood = "think";
    entry.pending_outcome.clear();
    entry.waiting_since = 0;
    entry.heard = false;
    entry.prompt_timeout_off = false;
    entry.timeout_stopped = false;
    entry.has_next_poll = false;
}

void Tracker::apply_cwd(Entry& entry, const std::string& cwd, bool force) {
    if (cwd.empty())
        return;
    if (force || entry.session.project.empty())
        entry.session.project = project_from_cwd(cwd);
}

void Tracker::update_pid(Entry& entry, const nlohmann::json& event) {
    int pid = json_int(event, "pid", 0);
    if (pid <= 0)
        return;
    entry.pid = pid;
    std::uint64_t start = 0;
    if (ops_.start_time) {
        std::optional<std::uint64_t> value = ops_.start_time(pid);
        if (value)
            start = *value;
    }
    entry.pid_start = start;
}

void Tracker::schedule_after_event(Entry& entry, double now) {
    entry.timeout_stopped = false;
    bool active = false;
    if (entry.session.pet == "claude") {
        active = entry.session.state == "working" || entry.session.state == "waiting";
    } else {
        active = entry.session.state == "working";
    }
    if (active) {
        entry.has_next_poll = true;
        entry.next_poll = now;
    } else {
        entry.has_next_poll = false;
    }
}

void Tracker::finish_main(Entry& entry, const std::string& outcome, double now) {
    entry.timeout_stopped = false;
    if (outcome == "done" && !entry.session.helpers.empty()) {
        entry.pending_outcome = "done";
        entry.session.state = "working";
        entry.session.step = "Waiting for its helpers";
        entry.session.mood = "wait";
        entry.session.ended = 0;
        return;
    }
    entry.session.state = outcome;
    entry.session.ended = now;
    entry.pending_outcome.clear();
    entry.waiting_since = 0;
    if (outcome != "done") {
        entry.session.helpers.clear();
    }
}

void Tracker::apply_helpers(Entry& entry, const std::vector<Helper>& helpers, double now) {
    if (entry.session.state == "stopped" && entry.timeout_stopped)
        return;
    if (helpers == entry.session.helpers)
        return;
    entry.session.helpers = helpers;
    if (!helpers.empty()) {
        if (entry.session.state == "done" && entry.pending_outcome.empty()) {
            entry.pending_outcome = "done";
            entry.session.state = "working";
            entry.session.step = "Waiting for its helpers";
            entry.session.mood = "wait";
            entry.session.ended = 0;
        } else if (entry.session.state == "working" && entry.pending_outcome == "done") {
            entry.session.step = "Waiting for its helpers";
            entry.session.mood = "wait";
        }
    } else if (!entry.pending_outcome.empty()) {
        entry.session.state = entry.pending_outcome;
        entry.session.ended = now;
        entry.pending_outcome.clear();
    }
}

void Tracker::sync_helpers(Entry& entry, double now) {
    if (!entry.transcript.has_transcript())
        return;
    std::vector<Helper> helpers = entry.transcript.poll_helpers(entry.session.started);
    apply_helpers(entry, helpers, now);
}

void Tracker::apply_claude_entry(Entry& entry, const nlohmann::json& value, double now) {
    if (!value.is_object())
        return;
    if (json_truthy(value, "isSidechain"))
        return;
    std::string type = json_string(value, "type");
    if (type != "assistant" && type != "user" && type != "custom-title" && type != "ai-title")
        return;
    if (entry.session.state != "working" && entry.session.state != "waiting" &&
        !(entry.session.state == "stopped" && entry.timeout_stopped))
        return;
    if (type == "custom-title" || type == "ai-title") {
        std::string title = title_from_entry(value, type);
        if (!title.empty()) {
            if (type == "custom-title")
                entry.custom_title = title;
            else
                entry.ai_title = title;
            entry.session.title = entry.custom_title.empty() ? entry.ai_title : entry.custom_title;
        }
        return;
    }
    const nlohmann::json* message = nullptr;
    if (value.contains("message") && value["message"].is_object())
        message = &value["message"];
    if (type == "assistant" && message) {
        std::string model = json_string(*message, "model");
        if (!model.empty()) {
            std::string name = model_name(model);
            if (!name.empty())
                entry.session.model = name;
        }
    }
    double stamp = 0;
    if (value.contains("timestamp")) {
        if (value["timestamp"].is_string())
            stamp = parse_timestamp(value["timestamp"].get<std::string>());
        else if (value["timestamp"].is_number())
            stamp = value["timestamp"].get<double>();
    }
    if (stamp < entry.session.started - 2.0)
        return;
    bool interrupted = false;
    if (type == "user" && message && message->contains("content") && (*message)["content"].is_array()) {
        for (const auto& block : (*message)["content"]) {
            if (block.is_object() && block.contains("text") && block["text"].is_string()) {
                const std::string& text = block["text"].get<std::string>();
                if (text.rfind("[Request interrupted", 0) == 0) {
                    interrupted = true;
                    break;
                }
            }
        }
    }
    if (type == "assistant" || type == "user") {
        entry.heard = true;
        if (interrupted) {
            entry.session.state = "stopped";
            entry.session.ended = now;
            entry.session.helpers.clear();
            entry.pending_outcome.clear();
            entry.waiting_since = 0;
            entry.timeout_stopped = false;
            entry.prompt_timeout_off = false;
            entry.has_next_poll = false;
            return;
        }
        if (entry.session.state == "waiting" && stamp > entry.waiting_since) {
            entry.session.state = "working";
            entry.session.step = "Thinking";
            entry.session.mood = "think";
            entry.session.ended = 0;
            entry.waiting_since = 0;
        } else if (entry.session.state == "stopped" && entry.timeout_stopped) {
            entry.timeout_stopped = false;
            entry.session.state = "working";
            entry.session.ended = 0;
            entry.waiting_since = 0;
            entry.pending_outcome.clear();
        }
    }
    if (type == "user") {
        if (!json_truthy(value, "isMeta")) {
            entry.session.state = "working";
            entry.session.step = "Thinking";
            entry.session.mood = "think";
            entry.session.ended = 0;
            entry.waiting_since = 0;
            entry.pending_outcome.clear();
        }
        return;
    }
    if (type == "assistant") {
        if (!message)
            return;
        if (message->contains("content") && (*message)["content"].is_array()) {
            for (const auto& block : (*message)["content"]) {
                if (!block.is_object())
                    continue;
                std::string block_type = json_string(block, "type");
                if (block_type == "text") {
                    std::string text = json_string(block, "text");
                    if (has_trimmed_text(text))
                        entry.session.said = short_text(text);
                } else if (block_type == "tool_use") {
                    std::string name = json_string(block, "name");
                    if (name.empty())
                        name = "tool";
                    std::string file;
                    std::string note;
                    if (block.contains("input") && block["input"].is_object()) {
                        const auto& input = block["input"];
                        file = json_string(input, "file_path");
                        if (file.empty())
                            file = json_string(input, "path");
                        note = json_string(input, "description");
                    }
                    entry.session.steps += 1;
                    entry.session.step = describe_tool(name, file, note);
                    entry.session.mood = mood_of_tool(name);
                }
            }
        }
        if (json_truthy(value, "isApiErrorMessage")) {
            entry.session.state = "failed";
            entry.session.ended = now;
            entry.session.helpers.clear();
            entry.pending_outcome.clear();
            entry.waiting_since = 0;
            entry.timeout_stopped = false;
            entry.prompt_timeout_off = false;
            entry.has_next_poll = false;
            return;
        }
        if (message->contains("stop_reason") && !(*message)["stop_reason"].is_null()) {
            const auto& stop = (*message)["stop_reason"];
            bool is_tool_use = stop.is_string() && stop.get<std::string>() == "tool_use";
            if (!is_tool_use) {
                finish_main(entry, "done", now);
            }
        }
    }
}

void Tracker::poll_claude(Entry& entry, double now) {
    if (entry.transcript.has_transcript()) {
        std::vector<nlohmann::json> entries = entry.transcript.poll_entries();
        for (const auto& value : entries) {
            apply_claude_entry(entry, value, now);
        }
        std::vector<Helper> helpers = entry.transcript.poll_helpers(entry.session.started);
        apply_helpers(entry, helpers, now);
    }
}

void Tracker::check_process(Entry& entry, double now) {
    if (entry.pid <= 0)
        return;
    bool alive = true;
    if (ops_.alive) {
        alive = ops_.alive(entry.pid, entry.pid_start);
    } else {
        alive = process_alive_with_start(entry.pid, entry.pid_start);
    }
    if (!alive && (entry.session.state == "working" || entry.session.state == "waiting" ||
                   (entry.session.state == "stopped" && entry.timeout_stopped))) {
        entry.session.state = "failed";
        entry.session.ended = now;
        entry.session.helpers.clear();
        entry.pending_outcome.clear();
        entry.waiting_since = 0;
        entry.timeout_stopped = false;
        entry.prompt_timeout_off = false;
        entry.has_next_poll = false;
    }
}

bool Tracker::handle_event(const nlohmann::json& event, double now) {
    if (!event.is_object())
        return false;
    std::string source = json_string(event, "source");
    if (source != "claude" && source != "cmd")
        return false;
    std::string kind_name = json_string(event, "event");
    if (source == "claude" && !is_claude_event(kind_name))
        return false;
    if (source == "cmd" && !is_cmd_event(kind_name))
        return false;
    if (source == "claude" && kind_name == "Notification") {
        std::string notification = json_string(event, "kind");
        if (notification != "permission_prompt" && notification != "elicitation_dialog")
            return false;
    }
    std::string id = json_string(event, "session");
    if (id.empty())
        return false;
    int idx = pet_index(source);
    if (idx < 0)
        return false;
    pets_[idx].seen = true;
    bool prompt_event =
        (source == "claude" && kind_name == "UserPromptSubmit") || (source == "cmd" && kind_name == "run_start");
    if (prompt_event && pets_[idx].hidden == Hidden::UntilPrompt) {
        pets_[idx].hidden = Hidden::No;
    }
    Entry* entry = find_entry(source, id);
    bool created = false;
    if (!entry) {
        if ((source == "claude" && kind_name == "SessionEnd") || (source == "cmd" && kind_name == "session_end")) {
            return refresh();
        }
        Entry fresh;
        fresh.session.id = id;
        fresh.session.pet = source;
        fresh.session.started = now;
        fresh.session.state = "working";
        fresh.session.step = "Thinking";
        fresh.session.mood = "think";
        fresh.session.project = project_from_cwd(json_string(event, "cwd"));
        entries_.push_back(std::move(fresh));
        entry = &entries_.back();
        created = true;
    }
    std::string cwd = json_string(event, "cwd");
    apply_cwd(*entry, cwd, prompt_event || created);
    update_pid(*entry, event);
    std::string transcript_path = json_string(event, "transcript");
    if (source == "claude") {
        if (prompt_event) {
            bool mid_turn = !created && (entry->session.state == "working" || entry->session.state == "waiting") &&
                            (entry->heard || entry->prompt_timeout_off);
            reset_prompt(*entry, now);
            entry->prompt_timeout_off = mid_turn;
            if (!transcript_path.empty()) {
                entry->transcript_path = transcript_path;
                entry->transcript.reset_prompt(std::filesystem::path(transcript_path), now);
            }
        } else if (!transcript_path.empty()) {
            if (entry->transcript_path != transcript_path) {
                entry->transcript_path = transcript_path;
                entry->transcript.ensure(std::filesystem::path(transcript_path), entry->session.started);
            } else {
                entry->transcript.ensure(std::filesystem::path(transcript_path), entry->session.started);
            }
        }
    }
    if (source == "claude") {
        if (kind_name == "UserPromptSubmit") {
            entry->session.state = "working";
            entry->session.step = "Thinking";
            entry->session.mood = "think";
            entry->session.ended = 0;
        } else if (kind_name == "Stop") {
            sync_helpers(*entry, now);
            finish_main(*entry, "done", now);
        } else if (kind_name == "StopFailure") {
            entry->session.state = "failed";
            entry->session.ended = now;
            entry->session.helpers.clear();
            entry->pending_outcome.clear();
            entry->waiting_since = 0;
            entry->has_next_poll = false;
        } else if (kind_name == "Notification") {
            std::string notification = json_string(event, "kind");
            entry->session.state = "waiting";
            entry->session.step =
                notification == "permission_prompt" ? "Waiting for your permission" : "Waiting for your answer";
            entry->session.mood = "wait";
            entry->session.ended = 0;
            entry->waiting_since = now;
        } else if (kind_name == "PermissionRequest") {
            entry->session.state = "waiting";
            entry->session.step = "Waiting for your permission";
            entry->session.mood = "wait";
            entry->session.ended = 0;
            entry->waiting_since = now;
        } else if (kind_name == "SessionEnd") {
            if (is_terminal(entry->session.state)) {
                remove_entry(*entry);
            } else {
                entry->session.state = "stopped";
                entry->session.ended = now;
                entry->session.helpers.clear();
                entry->pending_outcome.clear();
                entry->waiting_since = 0;
            }
        }
    } else {
        if (kind_name == "run_start") {
            reset_prompt(*entry, now);
            std::string model = json_string(event, "model");
            if (!model.empty())
                entry->session.model = model_name(model);
        } else if (kind_name == "model") {
            std::string model = json_string(event, "model");
            if (!model.empty())
                entry->session.model = model_name(model);
        } else if (kind_name == "tool") {
            std::string tool = json_string(event, "tool");
            std::string file = json_string(event, "file");
            std::string note = json_string(event, "note");
            entry->session.steps += 1;
            entry->session.step = describe_tool(tool, file, note);
            entry->session.mood = mood_of_tool(tool);
            entry->session.state = "working";
            entry->session.ended = 0;
            entry->session.mood = mood_of_tool(tool);
            entry->pending_outcome.clear();
            entry->waiting_since = 0;
        } else if (kind_name == "helper_start" || kind_name == "helper_tool") {
            std::string helper_id = json_string(event, "helper");
            if (!helper_id.empty()) {
                Helper* helper = nullptr;
                for (Helper& candidate : entry->session.helpers) {
                    if (candidate.id == helper_id) {
                        helper = &candidate;
                        break;
                    }
                }
                if (!helper) {
                    Helper fresh;
                    fresh.id = helper_id;
                    entry->session.helpers.push_back(fresh);
                    helper = &entry->session.helpers.back();
                }
                std::string model = json_string(event, "model");
                if (!model.empty())
                    helper->model = model_name(model);
                if (kind_name == "helper_tool") {
                    std::string tool = json_string(event, "tool");
                    if (!tool.empty())
                        helper->mood = mood_of_tool(tool);
                }
                if (!entry->session.helpers.empty() && !entry->pending_outcome.empty() &&
                    entry->session.state == "working") {
                    entry->session.step = "Waiting for its helpers";
                    entry->session.mood = "wait";
                }
            }
        } else if (kind_name == "helper_stop") {
            std::string helper_id = json_string(event, "helper");
            if (!helper_id.empty()) {
                auto it = std::remove_if(entry->session.helpers.begin(), entry->session.helpers.end(),
                                         [&](const Helper& helper) { return helper.id == helper_id; });
                entry->session.helpers.erase(it, entry->session.helpers.end());
                if (entry->session.helpers.empty() && !entry->pending_outcome.empty()) {
                    entry->session.state = entry->pending_outcome;
                    entry->session.ended = now;
                    entry->pending_outcome.clear();
                }
            }
        } else if (kind_name == "run_end") {
            std::string reason = json_string(event, "reason");
            std::string outcome;
            if (reason == "end_turn")
                outcome = "done";
            else if (reason == "aborted" || reason == "interrupted" || reason == "cancelled")
                outcome = "stopped";
            else
                outcome = "failed";
            if (event.contains("text") && event["text"].is_string()) {
                entry->session.said = short_text(event["text"].get<std::string>());
            }
            finish_main(*entry, outcome, now);
        } else if (kind_name == "session_end") {
            if (!is_terminal(entry->session.state)) {
                entry->session.state = "stopped";
                entry->session.ended = now;
                entry->session.helpers.clear();
                entry->pending_outcome.clear();
                entry->waiting_since = 0;
            }
        }
    }
    if (Entry* current = find_entry(source, id)) {
        schedule_after_event(*current, now);
    }
    return refresh();
}

bool Tracker::tick(double now) {
    for (std::size_t i = 0; i < entries_.size();) {
        Entry& entry = entries_[i];
        bool polled = false;
        if (entry.has_next_poll && entry.next_poll <= now) {
            entry.has_next_poll = false;
            polled = true;
            if (entry.session.pet == "claude")
                poll_claude(entry, now);
        }
        if (entry.session.pet == "claude" && entry.session.state == "working" && entry.pending_outcome.empty() &&
            !entry.heard && !entry.prompt_timeout_off && now - entry.session.started >= kPromptTimeout) {
            entry.session.state = "stopped";
            entry.session.ended = now;
            entry.session.helpers.clear();
            entry.pending_outcome.clear();
            entry.waiting_since = 0;
            entry.timeout_stopped = true;
        }
        if (entry.session.state == "working" || entry.session.state == "waiting" ||
            (entry.session.state == "stopped" && entry.timeout_stopped)) {
            check_process(entry, now);
        }
        bool active = false;
        if (entry.session.pet == "claude") {
            active = entry.session.state == "working" || entry.session.state == "waiting" ||
                     (entry.session.state == "stopped" && entry.timeout_stopped && !entry.heard);
        } else {
            active = entry.session.state == "working";
        }
        if (active) {
            if (polled || !entry.has_next_poll) {
                entry.has_next_poll = true;
                entry.next_poll = now + kPollInterval;
            }
        } else {
            entry.has_next_poll = false;
        }
        if (is_terminal(entry.session.state) && entry.session.ended > 0) {
            double ttl = entry.session.state == "failed" ? kFailedExpiry : kDoneExpiry;
            if (now - entry.session.ended >= ttl) {
                entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
        }
        ++i;
    }
    return refresh();
}

bool Tracker::needs_tick() const {
    return std::isfinite(next_tick_at());
}

double Tracker::next_tick_at() const {
    bool has = false;
    double best = 0;
    auto consider = [&](double value) {
        if (!has || value < best) {
            best = value;
            has = true;
        }
    };
    for (const Entry& entry : entries_) {
        if (entry.has_next_poll)
            consider(entry.next_poll);
        if (entry.session.pet == "claude" && entry.session.state == "working" && entry.pending_outcome.empty() &&
            !entry.heard && !entry.prompt_timeout_off) {
            consider(entry.session.started + kPromptTimeout);
        }
        if (is_terminal(entry.session.state) && entry.session.ended > 0) {
            double ttl = entry.session.state == "failed" ? kFailedExpiry : kDoneExpiry;
            consider(entry.session.ended + ttl);
        }
    }
    if (!has)
        return std::numeric_limits<double>::infinity();
    return best;
}

bool Tracker::show(const std::string& pet) {
    if (pet.empty()) {
        pets_[0].hidden = Hidden::No;
        pets_[1].hidden = Hidden::No;
    } else {
        int idx = pet_index(pet);
        if (idx < 0)
            return false;
        pets_[idx].hidden = Hidden::No;
    }
    return refresh();
}

bool Tracker::hide(const std::string& pet) {
    if (pet.empty()) {
        pets_[0].hidden = Hidden::Always;
        pets_[1].hidden = Hidden::Always;
    } else {
        int idx = pet_index(pet);
        if (idx < 0)
            return false;
        pets_[idx].hidden = Hidden::Always;
    }
    return refresh();
}

bool Tracker::minimize(const std::string& pet) {
    int idx = pet_index(pet);
    if (idx < 0)
        return false;
    pets_[idx].hidden = Hidden::UntilPrompt;
    return refresh();
}

bool Tracker::set_size(const std::string& pet, int size) {
    if (!valid_size(size))
        return false;
    if (pet.empty()) {
        pets_[0].size = size;
        pets_[1].size = size;
    } else {
        int idx = pet_index(pet);
        if (idx < 0)
            return false;
        pets_[idx].size = size;
    }
    return refresh();
}

}
