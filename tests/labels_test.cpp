#include "check.hpp"
#include "view/labels.hpp"

#include <string>
#include <vector>

namespace {

pets::Session make_session(const std::string& id, const std::string& state, const std::string& project,
                           const std::string& title, double started, double ended, int steps, std::size_t helpers) {
    pets::Session session;
    session.id = id;
    session.pet = "claude";
    session.project = project;
    session.title = title;
    session.state = state;
    session.started = started;
    session.ended = ended;
    session.steps = steps;
    for (std::size_t i = 0; i < helpers; ++i) {
        session.helpers.push_back(pets::Helper{"h" + std::to_string(i), "haiku", "read"});
    }
    return session;
}

}

int main() {
    using namespace pets::view;
    using pets::Session;

    {
        Session working = make_session("a", "working", "Map", "", 0, 0, 3, 0);
        working.step = "Editing panel.py";
        working.said = "Working on it";
        Label label = page_label(working, {working}, 10);
        CHECK(label.headline == "Editing panel.py");
        CHECK(label.said == "Working on it");
        CHECK(label.foot == "Map \xC2\xB7 "
                            "0:10"
                            " \xC2\xB7 3 steps");
        CHECK(label.name == "Map");
        CHECK(label.time == "0:10");

        working.step = "";
        label = page_label(working, {working}, 10);
        CHECK(label.headline == "Thinking");

        Session waiting = make_session("b", "waiting", "Map", "", 0, 0, 0, 0);
        label = page_label(waiting, {waiting}, 10);
        CHECK(label.headline == "Waiting for you");
        CHECK(label.said == "Nothing to report yet.");

        Session done = make_session("c", "done", "Map", "", 0, 0, 0, 0);
        label = page_label(done, {done}, 10);
        CHECK(label.headline == "All done!");

        Session failed = make_session("d", "failed", "Map", "", 0, 0, 0, 0);
        label = page_label(failed, {failed}, 10);
        CHECK(label.headline == "Stopped before finishing");

        Session stopped = make_session("e", "stopped", "Map", "", 0, 0, 0, 0);
        label = page_label(stopped, {stopped}, 10);
        CHECK(label.headline == "Stopped");
    }

    {
        Session one = make_session("a", "working", "Mapping", "", 100, 0, 1, 1);
        Label label = page_label(one, {one}, 150);
        CHECK(label.foot == "Mapping \xC2\xB7 0:50 \xC2\xB7 1 step \xC2\xB7 1 helper");

        Session zero = make_session("b", "working", "Mapping", "", 100, 0, 0, 0);
        label = page_label(zero, {zero}, 150);
        CHECK(label.foot == "Mapping \xC2\xB7 0:50 \xC2\xB7 0 steps");

        Session many = make_session("c", "working", "Mapping", "", 100, 287, 12, 2);
        label = page_label(many, {many}, 500);
        CHECK(label.foot == "Mapping \xC2\xB7 3:07 \xC2\xB7 12 steps \xC2\xB7 2 helpers");

        Session helpers = make_session("d", "working", "Mapping", "", 100, 0, 2, 3);
        label = page_label(helpers, {helpers}, 150);
        CHECK(label.foot == "Mapping \xC2\xB7 0:50 \xC2\xB7 2 steps \xC2\xB7 3 helpers");
    }

    {
        Session hour = make_session("a", "working", "P", "", 0, 0, 1, 0);
        Label label = page_label(hour, {hour}, 3600);
        CHECK(label.foot == "P \xC2\xB7 1:00:00 \xC2\xB7 1 step");
        CHECK(label.name == "P");
        CHECK(label.time == "1:00:00");
        label = page_label(hour, {hour}, 3671);
        CHECK(label.foot == "P \xC2\xB7 1:01:11 \xC2\xB7 1 step");
        label = page_label(hour, {hour}, 3599);
        CHECK(label.foot == "P \xC2\xB7 59:59 \xC2\xB7 1 step");
        label = page_label(hour, {hour}, 65);
        CHECK(label.foot == "P \xC2\xB7 1:05 \xC2\xB7 1 step");
        label = page_label(hour, {hour}, 3.9);
        CHECK(label.foot == "P \xC2\xB7 0:03 \xC2\xB7 1 step");
    }

    {
        Session backwards = make_session("a", "working", "P", "", 100, 0, 1, 0);
        Label label = page_label(backwards, {backwards}, 50);
        CHECK(label.foot == "P \xC2\xB7 0:00 \xC2\xB7 1 step");
        Session ended_back = make_session("b", "done", "P", "", 100, 90, 1, 0);
        label = page_label(ended_back, {ended_back}, 200);
        CHECK(label.foot == "P \xC2\xB7 0:00 \xC2\xB7 1 step");
    }

    {
        Session first = make_session("a", "working", "Mapping", "", 100, 0, 1, 0);
        Session second = make_session("b", "working", "Mapping", "", 100, 0, 1, 0);
        Label label = page_label(second, {first, second}, 120);
        CHECK(label.foot == "Mapping 2 \xC2\xB7 0:20 \xC2\xB7 1 step");
        label = page_label(first, {first, second}, 120);
        CHECK(label.foot == "Mapping 1 \xC2\xB7 0:20 \xC2\xB7 1 step");

        Session titled = make_session("c", "working", "Mapping", "Panel", 100, 0, 1, 0);
        label = page_label(titled, {first, second, titled}, 120);
        CHECK(label.foot == "Mapping: Panel \xC2\xB7 0:20 \xC2\xB7 1 step");
        CHECK(label.name == "Mapping: Panel");
        CHECK(label.time == "0:20");

        Session alone = make_session("d", "working", "Mapping", "", 100, 0, 1, 0);
        label = page_label(alone, {alone}, 120);
        CHECK(label.foot == "Mapping \xC2\xB7 0:20 \xC2\xB7 1 step");
        CHECK(label.name == "Mapping");
        CHECK(label.time == "0:20");
    }

    {
        Session empty = make_session("a", "working", "", "", 0, 0, 1, 0);
        Label label = page_label(empty, {empty}, 5);
        CHECK(label.foot == "Session \xC2\xB7 0:05 \xC2\xB7 1 step");
        Session second = make_session("b", "working", "", "", 0, 0, 1, 0);
        label = page_label(second, {empty, second}, 5);
        CHECK(label.foot == "Session 2 \xC2\xB7 0:05 \xC2\xB7 1 step");
        Session titled = make_session("c", "working", "", "Title", 0, 0, 1, 0);
        label = page_label(titled, {empty, second, titled}, 5);
        CHECK(label.foot == "Session: Title \xC2\xB7 0:05 \xC2\xB7 1 step");
    }

    {
        Label sleeping = sleeping_label();
        CHECK(sleeping.headline == "Sleeping");
        CHECK(sleeping.said == "Waiting for the next prompt");
        CHECK(sleeping.foot.empty());
        CHECK(sleeping.name.empty());
        CHECK(sleeping.time.empty());
    }

    return check_failures ? 1 : 0;
}
