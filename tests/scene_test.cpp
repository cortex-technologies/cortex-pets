#include "check.hpp"
#include "scene/creature.hpp"

#include <cmath>

#include <random>

int main() {
    using namespace pets::scene;

    CHECK(mood_from_name("think") == Mood::Think);
    CHECK(mood_from_name("read") == Mood::Read);
    CHECK(mood_from_name("work") == Mood::Work);
    CHECK(mood_from_name("wait") == Mood::Wait);
    CHECK(mood_from_name("done") == Mood::Happy);
    CHECK(mood_from_name("failed") == Mood::Sad);
    CHECK(mood_from_name("stopped") == Mood::Wait);
    CHECK(mood_from_name("unknown") == Mood::Think);

    CHECK(mark_from_model("claude-opus-4") == Mark::Opus);
    CHECK(mark_from_model("sonnet") == Mark::Sonnet);
    CHECK(mark_from_model("haiku") == Mark::Haiku);
    CHECK(mark_from_model("fable") == Mark::Fable);
    CHECK(mark_from_model("opus-sonnet") == Mark::Opus);
    CHECK(mark_from_model("other") == Mark::None);

    Creature whale(Kind::Whale, {100, 95}, false, .5, 0);
    CHECK(whale.kind() == Kind::Whale);
    CHECK(whale.near() == .5);
    CHECK(whale.scale() == .88 * (.78 + .44 * .5));
    CHECK(whale.depth() == .5);
    CHECK(whale.middle() == 95);
    CHECK(whale.gap().x == 47 && whale.gap().y == 33);
    CHECK(whale.beat() == 2.2);
    whale.set_mood(Mood::Sleep);
    CHECK(whale.beat() == 1);
    CHECK(whale.target().x == 160 && whale.target().y == 138);

    Creature crab(Kind::Crab, {100, 140}, false, .1, 0);
    CHECK(crab.near() == .6);
    CHECK(crab.depth() == 140);
    CHECK(crab.middle() == 140 - 31 * crab.scale());
    CHECK(crab.gap().x == 50 && crab.gap().y == 21);
    crab.set_mood(Mood::Sleep);
    CHECK(crab.target().x == 160 && crab.target().y == 146);

    Creature mover(Kind::Whale, {100, 100}, false, .5, 0);
    mover.set_mood(Mood::Work);
    mover.set_target({300, 100});
    double before = mover.at().x;
    Random move_random(1);
    mover.step(10, move_random);
    CHECK(std::abs(mover.at().x - before - 78 * .12) < .001);

    Creature leaver(Kind::Whale, {100, 100}, false, .5, 0);
    leaver.leave();
    CHECK(leaver.leaving());
    CHECK(leaver.mood() == Mood::Happy);
    CHECK(leaver.flipping());
    CHECK(leaver.target().x == -60);
    leaver.place({-39, 100});
    CHECK(!leaver.gone());
    leaver.place({-40, 100});
    CHECK(leaver.gone());

    Creature flipper(Kind::Whale, {100, 100}, false, .5, 0);
    flipper.flip();
    CHECK(flipper.flipping());
    CHECK(std::abs(flipper.turn_degrees() + 360) < .001);
    Random flip_random(2);
    flipper.step(.12, flip_random);
    CHECK(flipper.turn_degrees() > -360);

    Random a(42);
    Random b(42);
    Creature first(Kind::Whale, {100, 95}, true, .95, 1);
    Creature second(Kind::Whale, {100, 95}, true, .95, 1);
    for (int i = 0; i < 100; ++i) {
        first.step(.05, a);
        second.step(.05, b);
    }
    CHECK(first.at().x == second.at().x && first.at().y == second.at().y);
    CHECK(first.target().x == second.target().x && first.target().y == second.target().y);

    return check_failures ? 1 : 0;
}
