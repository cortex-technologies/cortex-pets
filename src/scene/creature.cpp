#include "scene/creature.hpp"

#include <algorithm>
#include <cmath>

namespace pets::scene {
namespace {

constexpr double kSleepSpeed = 26;
constexpr double kSteering = 3.6;
constexpr double kTurnSpeed = 6.5;

double speed_for(Mood mood) {
    switch (mood) {
    case Mood::Read:
        return 34;
    case Mood::Work:
        return 78;
    case Mood::Wait:
        return 14;
    case Mood::Happy:
        return 110;
    case Mood::Sad:
        return 12;
    case Mood::Sleep:
    case Mood::Think:
        return 26;
    }
    return 26;
}

double beat_for(Mood mood) {
    switch (mood) {
    case Mood::Read:
        return 2.6;
    case Mood::Work:
        return 7;
    case Mood::Wait:
        return 1.6;
    case Mood::Happy:
        return 10;
    case Mood::Sad:
        return 1.2;
    case Mood::Sleep:
        return 1;
    case Mood::Think:
        return 2.2;
    }
    return 2.2;
}

double rest_for(Mood mood) {
    switch (mood) {
    case Mood::Work:
    case Mood::Happy:
        return .35;
    case Mood::Read:
        return 2.4;
    case Mood::Think:
        return 1.6;
    case Mood::Wait:
    case Mood::Sad:
        return 3;
    case Mood::Sleep:
        return 0;
    }
    return 0;
}

double claw_wave_for(Mood mood) {
    switch (mood) {
    case Mood::Work:
        return 26;
    case Mood::Happy:
        return 30;
    case Mood::Sad:
        return 2;
    case Mood::Sleep:
        return 0;
    default:
        return 7;
    }
}

Point sleep_target(Kind kind) {
    if (kind == Kind::Whale) {
        return {160, 138};
    }
    return {160, 146};
}

double unit(Random& random) {
    std::uniform_real_distribution<double> distribution(0, 1);
    return distribution(random);
}

double range(Random& random, double low, double high) {
    std::uniform_real_distribution<double> distribution(low, high);
    return distribution(random);
}

}

Creature::Creature(Kind kind, Point at, bool small, double near, double phase)
    : kind_(kind),
      at_(at),
      target_(at),
      small_(small),
      near_(near),
      phase_(phase),
      size_(kind == Kind::Whale ? (small ? .44 : .88) : (small ? .42 : .76)),
      pace_(beat_for(Mood::Think)),
      stroke_(phase) {
    if (kind_ == Kind::Crab) {
        update_near();
    }
}

void Creature::update_near() {
    if (kind_ == Kind::Crab) {
        near_ = std::min(1.0, std::max(0.0, (at_.y - kCrabFar) / (kCrabNear - kCrabFar)));
    }
}

void Creature::set_mood(Mood mood) {
    mood_ = mood;
    if (mood == Mood::Sleep) {
        target_ = sleep_target(kind_);
    }
}

void Creature::set_mark(Mark mark) {
    mark_ = mark;
}

void Creature::set_target(Point target) {
    target_ = target;
}

void Creature::place(Point at) {
    at_ = at;
    update_near();
}

void Creature::glance_off(Point away) {
    double length = std::hypot(away.x, away.y);
    if (length <= 0)
        return;
    Point normal{away.x / length, away.y / length};
    double inward = velocity_.x * normal.x + velocity_.y * normal.y;
    if (inward < 0) {
        velocity_.x -= inward * normal.x;
        velocity_.y -= inward * normal.y;
    }
}

void Creature::settle(double dt) {
    double dx = target_.x - at_.x;
    double dy = target_.y - at_.y;
    double far = std::hypot(dx, dy);
    velocity_ = {0, 0};
    if (far > 0) {
        double speed = std::min(kSleepSpeed, 4 + far * 1.4);
        double move = std::min(far, speed * dt);
        at_.x += dx / far * move;
        at_.y += dy / far * move;
        velocity_ = {dx / far * speed, dy / far * speed};
    }
}

void Creature::travel(double dt, Random& random) {
    double dx = target_.x - at_.x;
    double dy = target_.y - at_.y;
    double far = std::hypot(dx, dy);
    if (!leaving_ && rest_ <= 0 && (far < 12 || unit(random) < dt * .12)) {
        if (far < 12) {
            rest_ = rest_for(mood_) * range(random, .4, 1.4);
        }
        target_ = somewhere(random);
        return;
    }
    Point wanted;
    if (rest_ > 0 && !leaving_) {
        rest_ -= dt;
    } else if (far > 0) {
        double arrive = leaving_ ? 1.0 : std::min(1.0, .3 + far / 40);
        double speed = speed_for(mood_) * arrive;
        wanted = {dx / far * speed, dy / far * speed * .6};
    }
    double ease = std::min(1.0, dt * kSteering);
    velocity_.x += (wanted.x - velocity_.x) * ease;
    velocity_.y += (wanted.y - velocity_.y) * ease;
    at_.x += velocity_.x * dt;
    at_.y += velocity_.y * dt;
}

void Creature::turn_towards(double speed_x, double dt) {
    turn_hold_ = std::max(0.0, turn_hold_ - dt);
    if (std::abs(speed_x) > 5 && turn_hold_ <= 0 && std::copysign(1.0, speed_x) != facing_) {
        facing_ = std::copysign(1.0, speed_x);
        turn_hold_ = .8;
    }
    double step = kTurnSpeed * dt;
    face_ += std::clamp(facing_ - face_, -step, step);
}

void Creature::animate(double dt) {
    double ease = std::min(1.0, dt * 5);
    auto approach = [ease](double& value, double goal) { value += (goal - value) * ease; };
    double speed = std::hypot(velocity_.x, velocity_.y);
    bool sleeping = mood_ == Mood::Sleep;
    approach(pace_, beat_for(mood_));
    approach(pose_.claw_rest, sleeping ? 50 : mood_ == Mood::Sad ? 70 : 8);
    approach(pose_.claw_wave, claw_wave_for(mood_));
    approach(pose_.droop, mood_ == Mood::Sad ? 1 : 0);
    approach(pose_.joy, mood_ == Mood::Happy ? 1 : 0);
    approach(pose_.effort, mood_ == Mood::Work || mood_ == Mood::Happy ? 1 : 0);
    approach(pose_.calm, sleeping ? 1 : 0);
    approach(pose_.stride, std::min(1.0, speed / 24));
    approach(pose_.pitch, std::clamp(velocity_.y / 16, -1.0, 1.0) * 11);
    stroke_ += pace_ * dt;
    gait_ += speed / scale() * .13 * dt;
}

void Creature::step(double dt, Random& random) {
    dt = std::min(0.12, std::max(0.0, dt));
    if (mood_ == Mood::Sleep && !leaving_) {
        settle(dt);
    } else {
        travel(dt, random);
        if (mood_ == Mood::Happy && flip_ <= 0 && unit(random) < dt * .8) {
            flip_ = 1;
        }
    }
    turn_towards(velocity_.x, dt);
    flip_ = std::max(0.0, flip_ - dt * 1.1);
    update_near();
    animate(dt);
}

void Creature::leave() {
    if (!leaving_) {
        leaving_ = true;
        mood_ = Mood::Happy;
        flip_ = 1;
        target_.x = at_.x < kWidth / 2 ? -60 : kWidth + 60;
        target_.y = at_.y;
        rest_ = 0;
    }
}

void Creature::flip() {
    flip_ = 1;
}

Point Creature::somewhere(Random& random) const {
    if (kind_ == Kind::Whale) {
        double edge = small_ ? 40 : 70;
        if (mood_ == Mood::Sad) {
            return {range(random, edge, kWidth - edge), 126};
        }
        double y = small_ ? range(random, 48, 134) : range(random, 66, 112);
        return {range(random, edge, kWidth - edge), y};
    }
    double edge = small_ ? 34 : 64;
    double y = small_ ? range(random, kCrabFar, kCrabNear) : range(random, 128, 148);
    return {range(random, edge, kWidth - edge), y};
}

Kind Creature::kind() const {
    return kind_;
}

Mood Creature::mood() const {
    return mood_;
}

Mark Creature::mark() const {
    return mark_;
}

Point Creature::at() const {
    return at_;
}

Point Creature::target() const {
    return target_;
}

bool Creature::small() const {
    return small_;
}

bool Creature::leaving() const {
    return leaving_;
}

bool Creature::gone() const {
    return leaving_ && !(-40 < at_.x && at_.x < kWidth + 40);
}

bool Creature::flipping() const {
    return flip_ > 0;
}

double Creature::flip_progress() const {
    return flip_;
}

double Creature::face() const {
    return face_;
}

double Creature::near() const {
    return near_;
}

double Creature::phase() const {
    return phase_;
}

double Creature::scale() const {
    return size_ * (.78 + .44 * near_);
}

double Creature::depth() const {
    return kind_ == Kind::Whale ? near_ : at_.y;
}

double Creature::middle() const {
    return kind_ == Kind::Whale ? at_.y : at_.y - 31 * scale();
}

double Creature::turn_degrees() const {
    return -360 * flip_ * flip_ * (3 - 2 * flip_);
}

double Creature::beat() const {
    return beat_for(mood_);
}

double Creature::stroke() const {
    return stroke_;
}

double Creature::gait() const {
    return gait_;
}

const Pose& Creature::pose() const {
    return pose_;
}

Point Creature::velocity() const {
    return velocity_;
}

Point Creature::gap() const {
    if (kind_ == Kind::Whale) {
        return {47, 33};
    }
    return {50, 21};
}

Point Creature::mouth() const {
    if (kind_ == Kind::Whale) {
        return {at_.x + std::copysign(40, face_) * scale(), at_.y + 4 * scale()};
    }
    return {at_.x, middle() + 5.5 * scale()};
}

Mood mood_from_name(const std::string& name) {
    if (name == "read") {
        return Mood::Read;
    }
    if (name == "work") {
        return Mood::Work;
    }
    if (name == "wait" || name == "stopped") {
        return Mood::Wait;
    }
    if (name == "happy" || name == "done") {
        return Mood::Happy;
    }
    if (name == "sad" || name == "failed") {
        return Mood::Sad;
    }
    if (name == "sleep") {
        return Mood::Sleep;
    }
    return Mood::Think;
}

Mark mark_from_model(const std::string& model) {
    if (model.find("opus") != std::string::npos) {
        return Mark::Opus;
    }
    if (model.find("sonnet") != std::string::npos) {
        return Mark::Sonnet;
    }
    if (model.find("haiku") != std::string::npos) {
        return Mark::Haiku;
    }
    if (model.find("fable") != std::string::npos) {
        return Mark::Fable;
    }
    return Mark::None;
}

}
