#pragma once
#include "scene/point.hpp"

#include <random>
#include <string>

namespace pets::scene {

constexpr double kCrabFar = 110;
constexpr double kCrabNear = 160;

enum class Kind { Whale, Crab };
enum class Mood { Think, Read, Work, Wait, Happy, Sad, Sleep };
enum class Mark { None, Opus, Sonnet, Haiku, Fable };

Mood mood_from_name(const std::string& name);
Mark mark_from_model(const std::string& model);
using Random = std::mt19937;

struct Pose {
    double claw_rest = 8;
    double claw_wave = 7;
    double droop = 0;
    double joy = 0;
    double effort = 0;
    double calm = 0;
    double stride = 0;
    double pitch = 0;
};

class Creature {
public:
    Creature(Kind kind, Point at, bool small, double near, double phase);
    void set_mood(Mood mood);
    void set_mark(Mark mark);
    void set_target(Point target);
    void place(Point at);
    void glance_off(Point away);
    void step(double dt, Random& random);
    void leave();
    void flip();
    Point somewhere(Random& random) const;
    Kind kind() const;
    Mood mood() const;
    Mark mark() const;
    Point at() const;
    Point target() const;
    bool small() const;
    bool leaving() const;
    bool gone() const;
    bool flipping() const;
    double flip_progress() const;
    double face() const;
    double near() const;
    double phase() const;
    double scale() const;
    double depth() const;
    double middle() const;
    double turn_degrees() const;
    double beat() const;
    double stroke() const;
    double gait() const;
    const Pose& pose() const;
    Point velocity() const;
    Point gap() const;
    Point mouth() const;

private:
    Kind kind_;
    Mood mood_ = Mood::Think;
    Mark mark_ = Mark::None;
    Point at_;
    Point target_;
    bool small_;
    bool leaving_ = false;
    double face_ = 1.0;
    double flip_ = 0.0;
    double near_;
    double phase_;
    double size_;
    double facing_ = 1.0;
    double turn_hold_ = 0;
    double rest_ = 0;
    double pace_;
    double stroke_;
    double gait_ = 0;
    Point velocity_;
    Pose pose_;

    void update_near();
    void settle(double dt);
    void travel(double dt, Random& random);
    void turn_towards(double speed_x, double dt);
    void animate(double dt);
};

}
