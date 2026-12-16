#include "scene/scene.hpp"

#include <algorithm>
#include <cmath>

namespace pets::scene {
namespace {

constexpr double kCrabFar = 110;
constexpr double kCrabNear = 160;

double clamp_value(double value, double low, double high) {
    return std::min(high, std::max(low, value));
}

double unit(Random& random) {
    std::uniform_real_distribution<double> distribution(0, 1);
    return distribution(random);
}

double range(Random& random, double low, double high) {
    std::uniform_real_distribution<double> distribution(low, high);
    return distribution(random);
}

Point home_for(Kind kind) {
    if (kind == Kind::Whale) {
        return {160, 95};
    }
    return {160, 140};
}

double rate_for(Kind kind, Mood mood) {
    if (kind == Kind::Crab) {
        switch (mood) {
        case Mood::Work:
            return 5;
        case Mood::Happy:
            return 7;
        default:
            return 0;
        }
    }
    switch (mood) {
    case Mood::Think:
        return 2.2;
    case Mood::Read:
        return 1;
    case Mood::Work:
        return 3;
    case Mood::Happy:
        return 5;
    case Mood::Sad:
        return .4;
    case Mood::Wait:
        return .6;
    case Mood::Sleep:
        return 0;
    }
    return 0;
}

bool inside(Point point, const Creature& other, double wide, double tall) {
    return std::hypot((point.x - other.at().x) / wide, (point.y - other.at().y) / tall) < 1;
}

}

Scene::Scene(Kind kind, std::uint32_t seed)
    : kind_(kind),
      random_(seed),
      main_(kind, home_for(kind), false, .5, 0) {
}

void Scene::set_main(Mood mood, Mark mark) {
    main_.set_mood(mood);
    main_.set_mark(mark);
    if (mood == Mood::Sleep) {
        for (auto& baby : babies_) {
            if (!baby.creature.leaving()) {
                baby.creature.leave();
            }
        }
    }
}

void Scene::set_babies(const std::vector<Baby>& babies) {
    std::vector<const Baby*> selected;
    for (std::size_t i = 0; i < babies.size() && selected.size() < kMaxBabies; ++i) {
        bool duplicate = false;
        for (const Baby* present : selected) {
            if (present->id == babies[i].id) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            selected.push_back(&babies[i]);
        }
    }

    for (auto& entry : babies_) {
        if (entry.creature.leaving()) {
            continue;
        }
        const Baby* found = nullptr;
        for (const Baby* present : selected) {
            if (present->id == entry.id) {
                found = present;
                break;
            }
        }
        if (found) {
            entry.creature.set_mood(found->mood);
            entry.creature.set_mark(found->mark);
        } else {
            entry.creature.leave();
        }
    }

    for (const Baby* present : selected) {
        bool exists = false;
        for (const auto& entry : babies_) {
            if (!entry.creature.leaving() && entry.id == present->id) {
                exists = true;
                break;
            }
        }
        if (exists) {
            continue;
        }
        double side = babies_.size() % 2 == 0 ? -1 : 1;
        double x = clamp_value(main_.at().x + side * 70, 40, kWidth - 40);
        double y = main_.at().y;
        double near = .5;
        if (kind_ == Kind::Whale) {
            static constexpr double kLanes[] = {.95, .1, .75, .25};
            near = kLanes[lane_ % 4];
            ++lane_;
        }
        double phase = range(random_, 0, 9);
        babies_.push_back({present->id, Creature(kind_, {x, y}, true, near, phase)});
        auto& added = babies_.back();
        added.creature.set_mood(present->mood);
        added.creature.set_mark(present->mark);
    }
}

void Scene::emit(const Creature& pet) {
    if (kind_ == Kind::Whale) {
        Speck speck;
        speck.at = pet.mouth();
        speck.size = range(random_, 1.5, 5) * (pet.small() ? .6 : 1);
        speck.phase = range(random_, 0, 6);
        specks_.push_back(speck);
        return;
    }
    for (int i = 0; i < 3; ++i) {
        double side = unit(random_) < .5 ? -1 : 1;
        Speck speck;
        speck.at.x = pet.at().x + side * range(random_, 18, 36) * pet.scale();
        speck.at.y = pet.at().y - 1;
        speck.speed.x = side * range(random_, 8, 30);
        speck.speed.y = -range(random_, 18, 42);
        speck.size = 1.7;
        speck.age = 0;
        specks_.push_back(speck);
    }
}

void Scene::spread(double dt) {
    std::vector<Creature*> kids;
    for (auto& entry : babies_) {
        if (!entry.creature.leaving()) {
            kids.push_back(&entry.creature);
        }
    }
    for (std::size_t i = 0; i < kids.size(); ++i) {
        Creature& kid = *kids[i];
        Point position = kid.at();
        auto push_away = [&](const Creature& other) {
            double both = kid.scale() + other.scale();
            double wide = kid.gap().x * both;
            double tall = kid.gap().y * both;
            double dx = (position.x - other.at().x) / wide;
            double dy = (position.y - other.at().y) / tall;
            double far = std::hypot(dx, dy);
            if (far < 1) {
                double push = std::min(1 - far, 2.2 * dt);
                if (far < .05) {
                    dx = unit(random_) < .5 ? -1 : 1;
                    dy = .3;
                    far = 1;
                }
                position.x += dx / far * push * wide;
                position.y += dy / far * push * tall;
                if (inside(kid.target(), other, wide, tall) || unit(random_) < dt) {
                    kid.set_target(free_spot(kid));
                }
            }
        };
        push_away(main_);
        for (std::size_t j = 0; j < i; ++j) {
            push_away(*kids[j]);
        }
        double low = kind_ == Kind::Crab ? kCrabFar : 44;
        double high = kind_ == Kind::Crab ? kCrabNear : 140;
        position.x = clamp_value(position.x, 22, kWidth - 22);
        position.y = clamp_value(position.y, low, high);
        kid.place(position);
    }
}

Point Scene::free_spot(const Creature& kid) {
    Point spot;
    for (int attempt = 0; attempt < 12; ++attempt) {
        spot = kid.somewhere(random_);
        double both = kid.scale() + main_.scale();
        if (!inside(spot, main_, kid.gap().x * both, kid.gap().y * both)) {
            break;
        }
    }
    return spot;
}

void Scene::step(double dt, double now) {
    dt = clamp_value(dt, 0, .12);
    bool sleeping = main_.mood() == Mood::Sleep;
    auto advance = [&](Creature& pet) {
        pet.step(dt, random_);
        if (!sleeping) {
            double rate = rate_for(kind_, pet.mood());
            if (unit(random_) < dt * rate * (pet.small() ? .4 : 1)) {
                emit(pet);
            }
        }
    };
    advance(main_);
    for (auto& entry : babies_) {
        advance(entry.creature);
    }
    babies_.erase(
        std::remove_if(babies_.begin(), babies_.end(), [](const BabyState& entry) { return entry.creature.gone(); }),
        babies_.end());
    spread(dt);
    if (kind_ == Kind::Whale) {
        for (auto& speck : specks_) {
            speck.at.y -= dt * (18 + speck.size * 5);
            speck.at.x += std::sin(now * 2 + speck.phase) * dt * 8;
        }
        specks_.erase(
            std::remove_if(specks_.begin(), specks_.end(), [](const Speck& speck) { return !(speck.at.y > 26); }),
            specks_.end());
    } else {
        for (auto& speck : specks_) {
            speck.at.x += speck.speed.x * dt;
            speck.at.y += speck.speed.y * dt;
            speck.speed.y += 130 * dt;
            speck.age += dt;
        }
        specks_.erase(
            std::remove_if(specks_.begin(), specks_.end(), [](const Speck& speck) { return !(speck.age < .6); }),
            specks_.end());
    }
    if (specks_.size() > 40) {
        specks_.erase(specks_.begin(), specks_.end() - 40);
    }
}

void Scene::poke(Point at) {
    std::vector<Creature*> creatures;
    creatures.push_back(&main_);
    for (auto& entry : babies_) {
        creatures.push_back(&entry.creature);
    }
    std::stable_sort(creatures.begin(), creatures.end(),
                     [](const Creature* a, const Creature* b) { return a->depth() > b->depth(); });
    for (Creature* creature : creatures) {
        if (std::hypot(at.x - creature->at().x, at.y - creature->middle()) < 46 * creature->scale()) {
            creature->flip();
            break;
        }
    }
}

void Scene::wake() {
    main_.set_mood(Mood::Think);
    main_.flip();
}

Kind Scene::kind() const {
    return kind_;
}

const Creature& Scene::main() const {
    return main_;
}

std::vector<const Creature*> Scene::by_depth() const {
    std::vector<const Creature*> creatures;
    creatures.push_back(&main_);
    for (const auto& entry : babies_) {
        creatures.push_back(&entry.creature);
    }
    std::stable_sort(creatures.begin(), creatures.end(),
                     [](const Creature* a, const Creature* b) { return a->depth() < b->depth(); });
    return creatures;
}

const std::vector<Speck>& Scene::specks() const {
    return specks_;
}

}
