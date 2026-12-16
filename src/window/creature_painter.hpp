#pragma once
#include "scene/creature.hpp"

#include <QPainter>

namespace pets::window {

void paint_creature(QPainter& painter, const scene::Creature& creature, double time);

}
