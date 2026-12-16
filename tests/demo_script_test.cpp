#include "check.hpp"
#include "view/demo_script.hpp"

#include <string>
#include <vector>

namespace {

const pets::Session* find_project(const std::vector<pets::Session>& sessions, const std::string& project) {
    for (const auto& session : sessions) {
        if (session.project == project) {
            return &session;
        }
    }
    return nullptr;
}

std::string expected_mood(int second) {
    static const char* const moods[] = {"work", "think", "read"};
    return moods[(second / 8) % 3];
}

std::string expected_step(const std::string& mood) {
    if (mood == "work") {
        return "Building a sandcastle";
    }
    if (mood == "think") {
        return "Thinking";
    }
    return "Reading a map";
}

std::string expected_helper_mood(int second, int index) {
    static const char* const moods[] = {"work", "read", "think"};
    return moods[(second / 6 + index) % 3];
}

void check_helpers(const pets::Session& session, int second, const std::vector<std::string>& models) {
    std::vector<int> expected;
    for (int i = 0; i < 3; ++i) {
        if (4 + 3 * i < second && second < 34 + 4 * i) {
            expected.push_back(i);
        }
    }
    CHECK(session.helpers.size() == expected.size());
    for (std::size_t j = 0; j < session.helpers.size() && j < expected.size(); ++j) {
        int i = expected[j];
        CHECK(session.helpers[j].id == std::to_string(i));
        CHECK(session.helpers[j].model == models[static_cast<std::size_t>(i)]);
        CHECK(session.helpers[j].mood == expected_helper_mood(second, i));
    }
}

void check_session(const pets::Session& session, const std::string& project, const std::string& model,
                   const std::string& state, double started, double ended, int second, const std::string& pet) {
    CHECK(session.id == project || session.project == project);
    CHECK(session.pet == pet);
    CHECK(session.project == project);
    CHECK(session.model == model);
    CHECK(session.state == state);
    CHECK(session.started == started);
    CHECK(session.ended == ended);
    CHECK(session.said == "This is only a demo. No real work is going on.");
    std::string mood = expected_mood(second);
    CHECK(session.mood == mood);
    CHECK(session.step == expected_step(mood));
    CHECK(session.steps == second / 4);
}

}

int main() {
    using namespace pets::view;

    for (int second = 0; second <= 50; ++second) {
        DemoFrame frame = demo_frame(second);
        CHECK(frame.finished == (second >= 50));

        CHECK(frame.cmd.size() == 1);
        if (frame.cmd.size() == 1) {
            const pets::Session& cmd = frame.cmd[0];
            std::string state = second < 42 ? "working" : "done";
            double ended = second >= 42 ? 42 : 0;
            check_session(cmd, "demo", "deepseek-v4.1-flash", state, 0, ended, second, "cmd");
            check_helpers(cmd, second, {"", "", ""});
        }

        std::size_t expected_claude = 1 + (second >= 8 ? 1 : 0) + (second >= 14 ? 1 : 0);
        CHECK(frame.claude.size() == expected_claude);

        const pets::Session* website = find_project(frame.claude, "website");
        CHECK(website != nullptr);
        if (website) {
            std::string state = second < 44 ? "working" : "done";
            double ended = second >= 44 ? 44 : 0;
            check_session(*website, "website", "opus", state, 0, ended, second, "claude");
            check_helpers(*website, second, {"sonnet", "haiku", "opus"});
        }

        const pets::Session* api = find_project(frame.claude, "api");
        if (second < 8) {
            CHECK(api == nullptr);
        } else {
            CHECK(api != nullptr);
            if (api) {
                std::string state;
                if (second < 18) {
                    state = "working";
                } else if (second < 30) {
                    state = "waiting";
                } else if (second < 40) {
                    state = "working";
                } else {
                    state = "done";
                }
                double ended = second >= 40 ? 40 : 0;
                check_session(*api, "api", "sonnet", state, 8, ended, second, "claude");
                CHECK(api->helpers.empty());
            }
        }

        const pets::Session* docs = find_project(frame.claude, "docs");
        if (second < 14) {
            CHECK(docs == nullptr);
        } else {
            CHECK(docs != nullptr);
            if (docs) {
                std::string state = second < 24 ? "working" : "done";
                double ended = second >= 24 ? 24 : 0;
                check_session(*docs, "docs", "haiku", state, 14, ended, second, "claude");
                CHECK(docs->helpers.empty());
            }
        }
    }

    CHECK(!demo_frame(49.9).finished);
    CHECK(demo_frame(50).finished);
    DemoFrame end = demo_frame(50);
    CHECK(end.cmd.size() == 1);
    CHECK(end.cmd[0].state == "done");
    CHECK(end.cmd[0].helpers.empty());
    CHECK(end.claude.size() == 3);
    for (const auto& session : end.claude) {
        CHECK(session.state == "done");
        CHECK(session.helpers.empty());
    }

    return check_failures ? 1 : 0;
}
