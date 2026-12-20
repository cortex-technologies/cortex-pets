#pragma once
#include "core/claude_transcript.hpp"
#include "core/session.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace pets {

struct ProcessOps {
    std::function<std::optional<std::uint64_t>(int)> start_time;
    std::function<bool(int, std::uint64_t)> alive;
};

ProcessOps default_process_ops();

enum class Hidden : std::uint8_t { No = 0, UntilPrompt = 1, Always = 2 };

struct PetState {
    bool seen = false;
    Hidden hidden = Hidden::No;
    int size = 100;
};

struct PersistedState {
    PetState claude;
    PetState cmd;
};

class Tracker {
public:
    explicit Tracker(ProcessOps ops = default_process_ops());
    void load(const PersistedState& state);
    PersistedState persisted() const;

    bool handle_event(const nlohmann::json& event, double now);
    bool tick(double now);

    bool show(const std::string& pet);
    bool hide(const std::string& pet);
    bool minimize(const std::string& pet);
    bool set_size(const std::string& pet, int size);

    bool needs_tick() const;
    double next_tick_at() const;
    nlohmann::ordered_json snapshot() const;

    bool take_snapshot_changed();
    bool take_state_changed();
    bool snapshot_changed() const;
    bool state_changed() const;

    std::vector<Session> sessions() const;
    PetState pet_state(const std::string& pet) const;

private:
    struct Entry {
        Session session;
        int pid = 0;
        std::uint64_t pid_start = 0;
        std::string transcript_path;
        ClaudeTranscript transcript;
        std::string custom_title;
        std::string ai_title;
        std::string pending_outcome;
        double waiting_since = 0;
        bool heard = false;
        bool prompt_timeout_off = false;
        bool timeout_stopped = false;
        bool has_next_poll = false;
        double next_poll = 0;
    };

    ProcessOps ops_;
    PetState pets_[2];
    std::vector<Entry> entries_;
    nlohmann::ordered_json cached_snapshot_;
    nlohmann::ordered_json cached_persisted_;
    bool snapshot_changed_ = false;
    bool state_changed_ = false;

    nlohmann::ordered_json build_snapshot() const;
    nlohmann::ordered_json build_persisted() const;
    bool refresh();

    static int pet_index(const std::string& pet);
    Entry* find_entry(const std::string& pet, const std::string& id);
    void remove_entry(Entry& entry);

    void reset_prompt(Entry& entry, double now);
    void apply_cwd(Entry& entry, const std::string& cwd, bool force);
    void update_pid(Entry& entry, const nlohmann::json& event);
    void schedule_after_event(Entry& entry, double now);
    void finish_main(Entry& entry, const std::string& outcome, double now);
    void sync_helpers(Entry& entry, double now);
    void apply_helpers(Entry& entry, const std::vector<Helper>& helpers, double now);
    void poll_claude(Entry& entry, double now);
    void apply_claude_entry(Entry& entry, const nlohmann::json& value, double now);
    void check_process(Entry& entry, double now);
    static bool is_terminal(const std::string& state);
};

}
