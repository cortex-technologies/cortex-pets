#include "view/demo_script.hpp"

#include <string>
#include <vector>

namespace pets::view {
namespace {

const char* const kSaid = "This is only a demo. No real work is going on.";

std::string main_mood(double seconds) {
    static const char* const moods[] = {"work", "think", "read"};
    int index = static_cast<int>(seconds / 8) % 3;
    if (index < 0) {
        index += 3;
    }
    return moods[index];
}

std::string step_text(const std::string& mood) {
    if (mood == "work") {
        return "Building a sandcastle";
    }
    if (mood == "think") {
        return "Thinking";
    }
    return "Reading a map";
}

std::string helper_mood(double seconds, int index) {
    static const char* const moods[] = {"work", "read", "think"};
    int slot = (static_cast<int>(seconds / 6) + index) % 3;
    if (slot < 0) {
        slot += 3;
    }
    return moods[slot];
}

Session make_session(const std::string& id, const std::string& pet, const std::string& project,
                     const std::string& model, const std::string& state, double started, double ended, double seconds) {
    Session session;
    session.id = id;
    session.pet = pet;
    session.project = project;
    session.model = model;
    session.state = state;
    session.mood = main_mood(seconds);
    session.step = step_text(session.mood);
    session.said = kSaid;
    session.steps = static_cast<int>(seconds / 4);
    session.started = started;
    session.ended = ended;
    return session;
}

void add_babies(Session& session, double seconds, const std::vector<std::string>& models) {
    for (int i = 0; i < 3 && static_cast<std::size_t>(i) < models.size(); ++i) {
        if (4 + 3 * i < seconds && seconds < 34 + 4 * i) {
            Helper helper;
            helper.id = std::to_string(i);
            helper.model = models[static_cast<std::size_t>(i)];
            helper.mood = helper_mood(seconds, i);
            session.helpers.push_back(helper);
        }
    }
}

}

DemoFrame demo_frame(double seconds) {
    DemoFrame frame;
    frame.finished = seconds >= 50;

    Session cmd = make_session("cmd", "cmd", "demo", "deepseek-v4.1-flash", seconds < 42 ? "working" : "done", 0,
                               seconds >= 42 ? 42 : 0, seconds);
    add_babies(cmd, seconds, {"", "", ""});
    frame.cmd.push_back(cmd);

    Session website = make_session("website", "claude", "website", "opus", seconds < 44 ? "working" : "done", 0,
                                   seconds >= 44 ? 44 : 0, seconds);
    add_babies(website, seconds, {"sonnet", "haiku", "opus"});
    frame.claude.push_back(website);

    if (seconds >= 8) {
        std::string state;
        if (seconds < 18) {
            state = "working";
        } else if (seconds < 30) {
            state = "waiting";
        } else if (seconds < 40) {
            state = "working";
        } else {
            state = "done";
        }
        frame.claude.push_back(
            make_session("api", "claude", "api", "sonnet", state, 8, seconds >= 40 ? 40 : 0, seconds));
    }
    if (seconds >= 14) {
        std::string state = seconds < 24 ? "working" : "done";
        frame.claude.push_back(
            make_session("docs", "claude", "docs", "haiku", state, 14, seconds >= 24 ? 24 : 0, seconds));
    }
    return frame;
}

}
