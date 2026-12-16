#include "scene/creature.hpp"

#include <algorithm>
#include <cmath>

namespace pets::scene {
namespace {

constexpr double kCrabFar = 110;
constexpr double kCrabNear = 160;
constexpr double kSleepSpeed = 26;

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
      size_(kind == Kind::Whale ? (small ? .44 : .88) : (small ? .42 : .76)) {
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

void Creature::step(double dt, Random& random) {
    dt = std::min(0.12, std::max(0.0, dt));
    double dx = target_.x - at_.x;
    double dy = target_.y - at_.y;
    double far = std::hypot(dx, dy);
    if (mood_ == Mood::Sleep && !leaving_) {
        if (far > 0) {
            double move = std::min(far, kSleepSpeed * dt);
            at_.x += dx / far * move;
            at_.y += dy / far * move;
        }
        if (std::abs(dx) > 8) {
            face_ += (std::copysign(1.0, dx) - face_) * std::min(1.0, dt * 9);
        }
        flip_ = std::max(0.0, flip_ - dt * 1.1);
        update_near();
        return;
    }

    bool retarget = false;
    if (!leaving_ && (far < 12 || unit(random) < dt * .12)) {
        target_ = somewhere(random);
        retarget = true;
    }
    if (!retarget && far) {
        double speed = speed_for(mood_) * dt;
        at_.x += dx / far * speed;
        at_.y += dy / far * speed * .6;
    }
    if (std::abs(dx) > 8) {
        face_ += (std::copysign(1.0, dx) - face_) * std::min(1.0, dt * 9);
    }
    if (mood_ == Mood::Happy && flip_ <= 0 && unit(random) < dt * 1.2) {
        flip_ = 1;
    }
    flip_ = std::max(0.0, flip_ - dt * 1.1);
    update_near();
}

void Creature::leave() {
    if (!leaving_) {
        leaving_ = true;
        mood_ = Mood::Happy;
        flip_ = 1;
        target_.x = at_.x < kWidth / 2 ? -60 : kWidth + 60;
        target_.y = at_.y;
        face_ = 1;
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
