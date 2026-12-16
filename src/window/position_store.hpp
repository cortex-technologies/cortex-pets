#pragma once
#include "scene/creature.hpp"

#include <QList>
#include <QPoint>
#include <QRect>
#include <optional>
#include <string>

namespace pets::window {

std::optional<QPoint> load_position(const std::string& pet);
bool save_position(const std::string& pet, QPoint position);
bool mostly_visible(QPoint position, const QList<QRect>& screens);
QPoint default_position(scene::Kind kind, QRect available, bool demo);

}
