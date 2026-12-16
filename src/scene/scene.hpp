#pragma once
#include "scene/creature.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pets::scene {

struct Baby {
    std::string id;
    Mark mark = Mark::None;
    Mood mood = Mood::Think;
};

struct Speck {
    Point at;
    double size = 0;
    double phase = 0;
    Point speed;
    double age = 0;
};

class Scene {
public:
    static constexpr std::size_t kMaxBabies = 6;
    Scene(Kind kind, std::uint32_t seed);
    void set_main(Mood mood, Mark mark);
    void set_babies(const std::vector<Baby>& babies);
    void step(double dt, double now);
    void poke(Point at);
    void wake();
    Kind kind() const;
    const Creature& main() const;
    std::vector<const Creature*> by_depth() const;
    const std::vector<Speck>& specks() const;

private:
    struct BabyState {
        std::string id;
        Creature creature;
    };

    Kind kind_;
    Random random_;
    Creature main_;
    std::vector<BabyState> babies_;
    std::vector<Speck> specks_;
    unsigned lane_ = 0;

    void emit(const Creature& pet);
    void spread(double dt);
    Point free_spot(const Creature& kid);
};

}
