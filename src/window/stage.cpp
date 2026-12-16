#include "window/stage.hpp"

#include <algorithm>
#include <cmath>

namespace pets::window {
namespace {

constexpr double kSlideSeconds = .26;

scene::Mood mood_for(const Session& session) {
    if (session.state == "waiting")
        return scene::Mood::Wait;
    if (session.state == "done")
        return scene::Mood::Happy;
    if (session.state == "failed")
        return scene::Mood::Sad;
    if (session.state == "stopped")
        return scene::Mood::Wait;
    return scene::mood_from_name(session.mood);
}

}

Stage::Stage(scene::Kind kind, std::uint32_t seed)
    : kind_(kind),
      seed_(seed) {
    sleeping_ = std::make_unique<scene::Scene>(kind_, seed_);
    sleeping_->set_main(scene::Mood::Sleep, scene::Mark::None);
    current_scene_ = sleeping_.get();
    asleep_ = true;
}

scene::Scene& Stage::scene_for(const std::string& id) {
    auto& pointer = scenes_[id];
    if (!pointer)
        pointer = std::make_unique<scene::Scene>(kind_, seed_);
    return *pointer;
}

void Stage::apply_session(scene::Scene& scene, const Session& session) {
    scene.set_main(mood_for(session), scene::mark_from_model(session.model));
    std::vector<scene::Baby> babies;
    babies.reserve(session.helpers.size());
    for (const Helper& helper : session.helpers) {
        babies.push_back({helper.id, scene::mark_from_model(helper.model), scene::mood_from_name(helper.mood)});
    }
    scene.set_babies(babies);
}

void Stage::prune_scenes(double now) {
    for (auto it = scenes_.begin(); it != scenes_.end();) {
        bool keep = std::find(page_ids_.begin(), page_ids_.end(), it->first) != page_ids_.end();
        if (!keep && current_scene_ == it->second.get())
            keep = true;
        if (!keep && sliding(now) && it->first == slide_from_)
            keep = true;
        if (keep)
            ++it;
        else
            it = scenes_.erase(it);
    }
}

void Stage::sync(const std::vector<Session>& pages, const std::string& current, const std::optional<view::Move>& move,
                 double now) {
    page_ids_.clear();
    for (const Session& session : pages) {
        page_ids_.push_back(session.id);
    }

    if (pages.empty()) {
        if (!asleep_) {
            std::unique_ptr<scene::Scene> keep;
            if (current_scene_ && current_scene_ != sleeping_.get()) {
                for (auto it = scenes_.begin(); it != scenes_.end(); ++it) {
                    if (it->second.get() == current_scene_) {
                        keep = std::move(it->second);
                        scenes_.erase(it);
                        break;
                    }
                }
            }
            scenes_.clear();
            if (keep) {
                sleeping_ = std::move(keep);
                current_scene_ = sleeping_.get();
            } else if (!sleeping_) {
                sleeping_ = std::make_unique<scene::Scene>(kind_, seed_);
                current_scene_ = sleeping_.get();
            } else {
                current_scene_ = sleeping_.get();
            }
            current_id_.clear();
            asleep_ = true;
            has_slide_ = false;
            slide_from_.clear();
            slide_to_.clear();
            if (current_scene_) {
                current_scene_->set_babies({});
                current_scene_->set_main(scene::Mood::Sleep, current_scene_->main().mark());
            }
        }
        return;
    }

    std::string target = current;
    bool found = false;
    for (const Session& session : pages) {
        if (session.id == target) {
            found = true;
            break;
        }
    }
    if (!found) {
        target = pages.front().id;
    }

    if (asleep_) {
        for (const Session& session : pages) {
            if (session.id == target && sleeping_) {
                scenes_[session.id] = std::move(sleeping_);
                scene::Scene& scene = *scenes_[session.id];
                scene.wake();
                apply_session(scene, session);
            } else {
                scene::Scene& scene = scene_for(session.id);
                apply_session(scene, session);
            }
        }
        current_id_ = target;
        current_scene_ = scenes_[target].get();
        asleep_ = false;
        has_slide_ = false;
        slide_from_.clear();
        slide_to_.clear();
        prune_scenes(now);
        return;
    }

    for (const Session& session : pages) {
        scene::Scene& scene = scene_for(session.id);
        apply_session(scene, session);
    }

    std::string old_id = current_id_;
    scene::Scene* old_scene = current_scene_;
    auto target_it = scenes_.find(target);
    if (target_it == scenes_.end()) {
        target = pages.front().id;
        target_it = scenes_.find(target);
    }
    bool slide_requested = move && move->direction != 0 && !old_id.empty() && old_id != target && old_scene != nullptr;
    if (slide_requested) {
        has_slide_ = true;
        slide_from_ = old_id;
        slide_to_ = target;
        slide_direction_ = move->direction;
        slide_start_ = now;
        current_id_ = target;
        current_scene_ = target_it->second.get();
    } else if (target != old_id) {
        has_slide_ = false;
        slide_from_.clear();
        slide_to_.clear();
        current_id_ = target;
        current_scene_ = target_it->second.get();
    } else {
        current_scene_ = target_it->second.get();
    }
    prune_scenes(now);
}

void Stage::step(double dt, double now) {
    if (!current_scene_)
        return;
    if (sliding(now)) {
        auto it = scenes_.find(slide_from_);
        if (it != scenes_.end() && it->second.get() != current_scene_)
            it->second->step(dt, now);
        current_scene_->step(dt, now);
        return;
    }
    prune_scenes(now);
    current_scene_->step(dt, now);
}

void Stage::poke(scene::Point at) {
    if (current_scene_)
        current_scene_->poke(at);
}

bool Stage::asleep() const {
    return asleep_;
}

bool Stage::at_rest() const {
    if (!asleep_ || !current_scene_)
        return false;
    const scene::Creature& main = current_scene_->main();
    double dx = main.at().x - main.target().x;
    double dy = main.at().y - main.target().y;
    bool arrived = std::hypot(dx, dy) <= 1e-6;
    bool no_babies = current_scene_->by_depth().size() == 1;
    bool no_specks = current_scene_->specks().empty();
    bool not_flipping = !main.flipping();
    return arrived && no_babies && no_specks && not_flipping;
}

bool Stage::sliding(double now) const {
    if (!has_slide_)
        return false;
    double elapsed = now - slide_start_;
    return elapsed >= 0 && elapsed < kSlideSeconds;
}

double Stage::progress(double now) const {
    if (!has_slide_)
        return 0;
    double p = (now - slide_start_) / kSlideSeconds;
    p = std::min(1.0, std::max(0.0, p));
    double remainder = 1 - p;
    return 1 - remainder * remainder * remainder;
}

int Stage::direction() const {
    return slide_direction_;
}

const scene::Scene& Stage::current() const {
    return *current_scene_;
}

const scene::Scene* Stage::outgoing(double now) const {
    if (!sliding(now))
        return nullptr;
    auto it = scenes_.find(slide_from_);
    if (it == scenes_.end())
        return nullptr;
    return it->second.get();
}

}
