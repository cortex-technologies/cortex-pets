#pragma once
#include "scene/scene.hpp"
#include "view/pages.hpp"

#include "core/session.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace pets::window {

class Stage {
public:
    Stage(scene::Kind kind, std::uint32_t seed);
    void sync(const std::vector<Session>& pages, const std::string& current, const std::optional<view::Move>& move,
              double now);
    void step(double dt, double now);
    void poke(scene::Point at);
    bool asleep() const;
    bool at_rest() const;
    bool sliding(double now) const;
    double progress(double now) const;
    int direction() const;
    const scene::Scene& current() const;
    const scene::Scene* outgoing(double now) const;

private:
    scene::Kind kind_;
    std::uint32_t seed_;
    std::map<std::string, std::unique_ptr<scene::Scene>> scenes_;
    std::unique_ptr<scene::Scene> sleeping_;
    scene::Scene* current_scene_ = nullptr;
    std::string current_id_;
    bool asleep_ = true;
    std::vector<std::string> page_ids_;
    bool has_slide_ = false;
    std::string slide_from_;
    std::string slide_to_;
    int slide_direction_ = 1;
    double slide_start_ = 0;

    scene::Scene& scene_for(const std::string& id);
    void apply_session(scene::Scene& scene, const Session& session);
    void prune_scenes(double now);
};

}
