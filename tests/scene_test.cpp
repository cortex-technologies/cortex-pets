#include "check.hpp"
#include "scene/creature.hpp"
#include "scene/scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace {

std::vector<pets::scene::Baby> make_babies(int count) {
    using namespace pets::scene;
    std::vector<Baby> babies;
    const Mood moods[] = {Mood::Think, Mood::Read, Mood::Work,  Mood::Wait,
                          Mood::Happy, Mood::Sad,  Mood::Think, Mood::Work};
    const Mark marks[] = {Mark::None,  Mark::Opus, Mark::Sonnet, Mark::Haiku,
                          Mark::Fable, Mark::None, Mark::Opus,   Mark::Haiku};
    for (int i = 0; i < count; ++i) {
        babies.push_back({"b" + std::to_string(i), marks[i % 8], moods[i % 8]});
    }
    return babies;
}

}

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
    CHECK(mover.at().x > before);
    CHECK(mover.at().x - before < 78 * .12);

    Creature leaver(Kind::Whale, {100, 100}, false, .5, 0);
    leaver.leave();
    CHECK(leaver.leaving());
    CHECK(leaver.mood() == Mood::Happy);
    CHECK(leaver.flipping());
    CHECK(leaver.target().x == -60);
    Random leaving_random(3);
    Creature left_facing(Kind::Crab, {250, 130}, true, .5, 0);
    left_facing.set_target({40, 130});
    for (int i = 0; i < 20; ++i) {
        left_facing.step(.05, leaving_random);
    }
    double facing = left_facing.face();
    CHECK(facing < 0);
    left_facing.leave();
    CHECK(left_facing.face() == facing);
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

    for (Kind kind : {Kind::Whale, Kind::Crab}) {
        constexpr double tick = 1.0 / 30;
        const Mood moods[] = {Mood::Work, Mood::Think, Mood::Happy, Mood::Sad, Mood::Read, Mood::Wait, Mood::Sleep};
        Creature pet(kind, {160, 130}, false, .5, 0);
        Random random(5);
        int narrow_frames = 0;
        int longest_narrow = 0;
        for (int frame = 0; frame < 4200; ++frame) {
            pet.set_mood(moods[frame / 120 % 7]);
            Point velocity = pet.velocity();
            double stroke = pet.stroke();
            double claw = pet.pose().claw_rest;
            bool asleep = pet.mood() == Mood::Sleep;
            pet.step(tick, random);
            if (!asleep) {
                double change = std::hypot(pet.velocity().x - velocity.x, pet.velocity().y - velocity.y);
                CHECK(change < 30);
            }
            CHECK(pet.stroke() >= stroke && pet.stroke() - stroke <= 10 * tick + 1e-9);
            CHECK(std::abs(pet.pose().claw_rest - claw) < 13);
            narrow_frames = std::abs(pet.face()) < .5 ? narrow_frames + 1 : 0;
            longest_narrow = std::max(longest_narrow, narrow_frames);
        }
        CHECK(longest_narrow <= 6);
    }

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

    for (Kind kind : {Kind::Whale, Kind::Crab}) {
        Scene scene(kind, 1);
        scene.set_main(Mood::Work, Mark::Opus);
        CHECK(scene.kind() == kind);
        CHECK(scene.main().kind() == kind);
        CHECK(scene.main().mark() == Mark::Opus);
        if (kind == Kind::Whale) {
            CHECK(scene.main().near() == .5);
        } else {
            CHECK(std::abs(scene.main().near() - .6) < .0001);
        }
        const double lanes[] = {.95, .1, .75, .25, .95, .1};
        for (int count = 1; count <= 6; ++count) {
            scene.set_babies(make_babies(count));
            CHECK(scene.by_depth().size() == static_cast<std::size_t>(count + 1));
            int small_count = 0;
            std::vector<double> near_values;
            for (const Creature* creature : scene.by_depth()) {
                CHECK(creature->kind() == kind);
                if (!creature->small()) {
                    continue;
                }
                ++small_count;
                if (kind == Kind::Whale) {
                    near_values.push_back(creature->near());
                } else {
                    CHECK(std::abs(creature->near() - std::clamp((creature->at().y - 110) / 50.0, 0.0, 1.0)) < .0001);
                }
            }
            CHECK(small_count == count);
            if (kind == Kind::Whale) {
                std::vector<double> expected(lanes, lanes + count);
                std::sort(expected.begin(), expected.end());
                std::sort(near_values.begin(), near_values.end());
                CHECK(near_values.size() == expected.size());
                for (std::size_t i = 0; i < near_values.size() && i < expected.size(); ++i) {
                    CHECK(std::abs(near_values[i] - expected[i]) < .0001);
                }
            }
        }
    }

    {
        Scene scene(Kind::Whale, 9);
        scene.set_main(Mood::Work, Mark::None);
        scene.set_babies(make_babies(8));
        int small_count = 0;
        for (const Creature* creature : scene.by_depth()) {
            if (creature->small()) {
                ++small_count;
            }
        }
        CHECK(small_count == static_cast<int>(Scene::kMaxBabies));
    }

    for (Kind kind : {Kind::Whale, Kind::Crab}) {
        for (std::uint32_t seed = 0; seed < 20; ++seed) {
            Scene scene(kind, seed);
            scene.set_main(Mood::Work, Mark::None);
            scene.set_babies(make_babies(6));
            long long close = 0;
            long long total = 0;
            for (int step = 0; step < 1200; ++step) {
                double now = step * .05;
                scene.step(.05, now);
                std::vector<const Creature*> all = scene.by_depth();
                for (const Creature* creature : all) {
                    if (!creature->leaving()) {
                        CHECK(creature->at().x >= 0 && creature->at().x <= kWidth);
                        CHECK(creature->at().y >= 0 && creature->at().y <= kHeight);
                    }
                }
                for (const Creature* kid : all) {
                    if (!kid->small()) {
                        continue;
                    }
                    for (const Creature* other : all) {
                        if (other == kid) {
                            continue;
                        }
                        double both = kid->scale() + other->scale();
                        double wide = kid->gap().x * both;
                        double tall = kid->gap().y * both;
                        double far =
                            std::hypot((kid->at().x - other->at().x) / wide, (kid->at().y - other->at().y) / tall);
                        ++total;
                        if (far < .8) {
                            ++close;
                        }
                    }
                }
            }
            CHECK(total > 0);
            CHECK(close * 100 <= total * 3);
        }
    }

    {
        Scene scene(Kind::Whale, 12);
        Baby a_baby{"a", Mark::None, Mood::Think};
        Baby b_baby{"b", Mark::None, Mood::Think};
        scene.set_babies({a_baby, b_baby});
        scene.step(.05, 0);
        scene.set_babies({b_baby});
        int leaving_count = 0;
        for (const Creature* creature : scene.by_depth()) {
            if (creature->small() && creature->leaving()) {
                ++leaving_count;
            }
        }
        CHECK(leaving_count == 1);
        double now = .05;
        for (int i = 0; i < 60; ++i) {
            scene.step(.12, now);
            now += .12;
        }
        int small_count = 0;
        for (const Creature* creature : scene.by_depth()) {
            if (creature->small() && !creature->leaving()) {
                ++small_count;
            }
        }
        CHECK(small_count == 1);

        Scene returned(Kind::Whale, 13);
        returned.set_babies({a_baby});
        returned.step(.05, 0);
        returned.set_babies({});
        returned.set_babies({a_baby});
        int leaving = 0;
        int active = 0;
        double active_near = 0;
        for (const Creature* creature : returned.by_depth()) {
            if (!creature->small()) {
                continue;
            }
            if (creature->leaving()) {
                ++leaving;
            } else {
                ++active;
                active_near = creature->near();
            }
        }
        CHECK(leaving == 1);
        CHECK(active == 1);
        CHECK(active_near == .1);
        for (int i = 0; i < 80; ++i) {
            returned.step(.12, i * .12);
        }
        small_count = 0;
        for (const Creature* creature : returned.by_depth()) {
            if (creature->small() && !creature->leaving()) {
                ++small_count;
            }
        }
        CHECK(small_count == 1);
    }

    for (Kind kind : {Kind::Whale, Kind::Crab}) {
        Scene scene(kind, 3);
        scene.set_babies(make_babies(3));
        scene.set_main(Mood::Sleep, Mark::Opus);
        CHECK(scene.main().mood() == Mood::Sleep);
        CHECK(scene.main().beat() == 1);
        Point target = kind == Kind::Whale ? Point{160, 138} : Point{160, 146};
        CHECK(scene.main().target().x == target.x && scene.main().target().y == target.y);
        double now = 0;
        for (int i = 0; i < 120; ++i) {
            scene.step(.12, now);
            now += .12;
        }
        CHECK(std::abs(scene.main().at().x - target.x) < .001);
        CHECK(std::abs(scene.main().at().y - target.y) < .001);
        CHECK(scene.main().target().x == target.x && scene.main().target().y == target.y);
        CHECK(scene.specks().empty());
        CHECK(scene.by_depth().size() == 1);
        Point placed = scene.main().at();
        scene.step(.12, now);
        CHECK(scene.main().at().x == placed.x && scene.main().at().y == placed.y);
        CHECK(scene.main().target().x == target.x && scene.main().target().y == target.y);
    }

    {
        Scene scene(Kind::Whale, 14);
        scene.set_main(Mood::Sleep, Mark::None);
        for (int i = 0; i < 40; ++i) {
            scene.step(.12, i * .12);
        }
        scene.wake();
        CHECK(scene.main().mood() == Mood::Think);
        CHECK(scene.main().flipping());
        CHECK(scene.main().beat() == 2.2);
    }

    {
        Scene scene(Kind::Whale, 15);
        scene.set_main(Mood::Think, Mark::None);
        Point point{scene.main().at().x, scene.main().middle()};
        scene.poke(point);
        CHECK(scene.main().flipping());
    }

    {
        bool found = false;
        for (std::uint32_t seed = 20; seed < 80 && !found; ++seed) {
            for (Kind kind : {Kind::Whale, Kind::Crab}) {
                Scene scene(kind, seed);
                scene.set_main(Mood::Think, Mark::None);
                scene.set_babies({{"x", Mark::None, Mood::Think}});
                double now = 0;
                for (int i = 0; i < 800 && !found; ++i) {
                    scene.step(.05, now);
                    now += .05;
                    std::vector<const Creature*> all = scene.by_depth();
                    if (all.size() != 2) {
                        continue;
                    }
                    const Creature* first_creature = all[0];
                    const Creature* second_creature = all[1];
                    double xdiff = second_creature->at().x - first_creature->at().x;
                    double ydiff = second_creature->middle() - first_creature->middle();
                    double d = std::hypot(xdiff, ydiff);
                    double first_radius = 46 * first_creature->scale();
                    double second_radius = 46 * second_creature->scale();
                    if (d >= first_radius + second_radius || d <= std::abs(first_radius - second_radius)) {
                        continue;
                    }
                    double from_second =
                        std::max(0.0, d - first_radius) + (second_radius - std::max(0.0, d - first_radius)) / 2;
                    double t = from_second / d;
                    Point point{second_creature->at().x - xdiff * t, second_creature->middle() - ydiff * t};
                    const Creature* front =
                        first_creature->depth() > second_creature->depth() ? first_creature : second_creature;
                    const Creature* back = front == first_creature ? second_creature : first_creature;
                    scene.poke(point);
                    CHECK(front->flipping());
                    CHECK(!back->flipping());
                    found = true;
                }
            }
        }
        CHECK(found);
    }

    {
        Scene scene(Kind::Whale, 16);
        scene.set_main(Mood::Happy, Mark::None);
        scene.set_babies(make_babies(6));
        bool saw_specks = false;
        for (int i = 0; i < 400; ++i) {
            scene.step(.12, i * .12);
            CHECK(scene.specks().size() <= 40);
            if (!scene.specks().empty()) {
                saw_specks = true;
            }
        }
        CHECK(saw_specks);

        Scene beach(Kind::Crab, 17);
        beach.set_main(Mood::Work, Mark::None);
        beach.set_babies(make_babies(6));
        saw_specks = false;
        for (int i = 0; i < 400; ++i) {
            beach.step(.12, i * .12);
            CHECK(beach.specks().size() <= 40);
            if (!beach.specks().empty()) {
                saw_specks = true;
            }
        }
        CHECK(saw_specks);
    }

    for (Kind kind : {Kind::Whale, Kind::Crab}) {
        Scene first_scene(kind, 77);
        Scene second_scene(kind, 77);
        for (Scene* scene : {&first_scene, &second_scene}) {
            scene->set_main(Mood::Work, Mark::Sonnet);
            scene->set_babies(make_babies(4));
        }
        for (int i = 0; i < 1200; ++i) {
            first_scene.step(.05, i * .05);
            second_scene.step(.05, i * .05);
            CHECK(first_scene.main().at().x == second_scene.main().at().x);
            CHECK(first_scene.main().at().y == second_scene.main().at().y);
            CHECK(first_scene.main().target().x == second_scene.main().target().x);
            CHECK(first_scene.main().target().y == second_scene.main().target().y);
            std::vector<const Creature*> one = first_scene.by_depth();
            std::vector<const Creature*> two = second_scene.by_depth();
            CHECK(one.size() == two.size());
            for (std::size_t j = 0; j < one.size() && j < two.size(); ++j) {
                CHECK(one[j]->at().x == two[j]->at().x);
                CHECK(one[j]->at().y == two[j]->at().y);
            }
            CHECK(first_scene.specks().size() == second_scene.specks().size());
            for (std::size_t j = 0; j < first_scene.specks().size() && j < second_scene.specks().size(); ++j) {
                CHECK(first_scene.specks()[j].at.x == second_scene.specks()[j].at.x);
                CHECK(first_scene.specks()[j].at.y == second_scene.specks()[j].at.y);
            }
        }
    }

    return check_failures ? 1 : 0;
}
