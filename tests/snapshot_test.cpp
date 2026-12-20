#include "check.hpp"
#include "view/snapshot.hpp"

#include <optional>
#include <string>

int main() {
    using namespace pets;
    using namespace pets::view;

    const std::string design_sample =
        R"({"type":"state","version":"0.1.0","pets":{"claude":{"seen":true,"hidden":"no"},"cmd":{"seen":false,"hidden":"no"}},"sessions":[{"id":"s1","pet":"claude","project":"Mapping","title":"","model":"opus","state":"working","mood":"work","step":"Editing panel.py","said":"hello","steps":12,"started":1797451425.0,"ended":0,"helpers":[{"id":"h1","model":"haiku","mood":"read"}]}]})";
    std::optional<Snapshot> parsed = parse_snapshot(design_sample);
    CHECK(parsed.has_value());
    CHECK(parsed->claude.seen);
    CHECK(parsed->claude.visible);
    CHECK(parsed->claude.size == 100);
    CHECK(!parsed->cmd.seen);
    CHECK(!parsed->cmd.visible);
    CHECK(parsed->cmd.size == 100);
    CHECK(parsed->sessions.size() == 1);
    CHECK(parsed->sessions[0].id == "s1");
    CHECK(parsed->sessions[0].pet == "claude");
    CHECK(parsed->sessions[0].project == "Mapping");
    CHECK(parsed->sessions[0].model == "opus");
    CHECK(parsed->sessions[0].state == "working");
    CHECK(parsed->sessions[0].mood == "work");
    CHECK(parsed->sessions[0].step == "Editing panel.py");
    CHECK(parsed->sessions[0].said == "hello");
    CHECK(parsed->sessions[0].steps == 12);
    CHECK(parsed->sessions[0].started == 1797451425.0);
    CHECK(parsed->sessions[0].ended == 0);
    CHECK(parsed->sessions[0].helpers.size() == 1);
    CHECK(parsed->sessions[0].helpers[0] == (Helper{"h1", "haiku", "read"}));

    parsed = parse_snapshot(
        R"({"type":"state","pets":{"claude":{"seen":true,"hidden":"no","size":75},"cmd":{"seen":false,"hidden":"no","size":50}},"sessions":[]})");
    CHECK(parsed.has_value());
    CHECK(parsed->claude.size == 75);
    CHECK(parsed->cmd.size == 50);

    parsed = parse_snapshot(
        R"({"type":"state","pets":{"claude":{"seen":true,"hidden":"no","size":60},"cmd":{"seen":false,"hidden":"no","size":"75"}},"sessions":[{"id":"s2","pet":"claude"}]})");
    CHECK(parsed.has_value());
    CHECK(parsed->claude.size == 100);
    CHECK(parsed->cmd.size == 100);
    CHECK(parsed->claude.seen);
    CHECK(parsed->claude.visible);
    CHECK(!parsed->cmd.seen);
    CHECK(!parsed->cmd.visible);
    CHECK(parsed->sessions.size() == 1);
    CHECK(parsed->sessions[0].project.empty());
    CHECK(parsed->sessions[0].title.empty());
    CHECK(parsed->sessions[0].model.empty());
    CHECK(parsed->sessions[0].state == "working");
    CHECK(parsed->sessions[0].mood == "think");
    CHECK(parsed->sessions[0].step.empty());
    CHECK(parsed->sessions[0].said.empty());
    CHECK(parsed->sessions[0].steps == 0);
    CHECK(parsed->sessions[0].started == 0);
    CHECK(parsed->sessions[0].ended == 0);
    CHECK(parsed->sessions[0].helpers.empty());

    parsed = parse_snapshot(
        R"({"type":"state","pets":{"claude":{"seen":true,"hidden":"until-prompt"},"cmd":{"seen":"yes","hidden":"no"}},"sessions":[]})");
    CHECK(parsed.has_value());
    CHECK(parsed->claude.seen);
    CHECK(!parsed->claude.visible);
    CHECK(!parsed->cmd.seen);
    CHECK(!parsed->cmd.visible);

    parsed = parse_snapshot(
        R"({"type":"state","pets":{"claude":{"seen":true,"hidden":"always"},"cmd":{"seen":true,"hidden":"no"}},"sessions":[{"id":"s3","pet":"cmd","project":5,"title":false,"steps":"5","started":"x","ended":true,"helpers":"nope"}]})");
    CHECK(parsed.has_value());
    CHECK(parsed->claude.seen);
    CHECK(!parsed->claude.visible);
    CHECK(parsed->cmd.seen);
    CHECK(parsed->cmd.visible);
    CHECK(parsed->sessions.size() == 1);
    CHECK(parsed->sessions[0].project.empty());
    CHECK(parsed->sessions[0].title.empty());
    CHECK(parsed->sessions[0].steps == 0);
    CHECK(parsed->sessions[0].started == 0);
    CHECK(parsed->sessions[0].ended == 0);
    CHECK(parsed->sessions[0].helpers.empty());

    parsed = parse_snapshot(
        R"({"type":"state","sessions":[{"id":"a","pet":"claude"},{"id":"b","pet":"codex"},{"pet":"claude"},{"id":"","pet":"cmd"},5,{"id":"c","pet":"cmd","helpers":[{"id":"h","model":"sonnet"},7,{"id":"j","mood":"work"}]}]})");
    CHECK(parsed.has_value());
    CHECK(parsed->sessions.size() == 2);
    CHECK(parsed->sessions[0].id == "a");
    CHECK(parsed->sessions[1].id == "c");
    CHECK(parsed->sessions[1].helpers.size() == 2);
    CHECK(parsed->sessions[1].helpers[0].model == "sonnet");
    CHECK(parsed->sessions[1].helpers[0].mood == "think");
    CHECK(parsed->sessions[1].helpers[1].id == "j");
    CHECK(parsed->sessions[1].helpers[1].mood == "work");

    CHECK(!parse_snapshot("not json").has_value());
    CHECK(!parse_snapshot("[]").has_value());
    CHECK(!parse_snapshot("null").has_value());
    CHECK(!parse_snapshot(R"({"type":"other"})").has_value());
    CHECK(!parse_snapshot(R"({"type":5})").has_value());
    CHECK(!parse_snapshot("").has_value());

    parsed = parse_snapshot(
        R"({"type":"state","version":"0.1.0","pets":{"claude":{"seen":false,"hidden":"no"},"cmd":{"seen":false,"hidden":"no"}},"sessions":[]})");
    CHECK(parsed.has_value());
    CHECK(!parsed->claude.seen);
    CHECK(!parsed->claude.visible);
    CHECK(!parsed->cmd.seen);
    CHECK(!parsed->cmd.visible);
    CHECK(parsed->sessions.empty());

    return check_failures ? 1 : 0;
}
