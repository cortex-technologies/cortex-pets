#pragma once
#include "scene/scene.hpp"

#include <QColor>
#include <QPainter>

namespace pets::window {

struct Palette {
    QColor card;
    QColor loud;
    QColor soft;
    QColor faint;
};

Palette palette_for(scene::Kind kind);
void paint_backdrop(QPainter& painter, scene::Kind kind);
void paint_surroundings(QPainter& painter, scene::Kind kind, double time);
void paint_scene(QPainter& painter, const scene::Scene& scene, double time);

}
