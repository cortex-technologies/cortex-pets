#pragma once
#include "scene/creature.hpp"

#include <QList>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <optional>
#include <string>

namespace pets::window {

struct SavedPosition {
    QPoint at;
    int percent = 100;
};

std::optional<SavedPosition> load_position(const std::string& pet);
bool save_position(const std::string& pet, QPoint position, int percent);
bool mostly_visible(QRect window, const QList<QRect>& screens);
QPoint default_position(scene::Kind kind, QRect available, QSize window, int whale_width, bool demo);
QPoint resized_position(QRect window, QSize size, QRect screen);

}
