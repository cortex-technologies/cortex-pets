#include "window/layout.hpp"
#include "window/position_store.hpp"

#include "core/files.hpp"
#include "core/paths.hpp"

#include <QSize>
#include <filesystem>
#include <sstream>
#include <string>

namespace pets::window {
namespace {

std::filesystem::path position_path(const std::string& pet) {
    return pets::state_file().parent_path() / (pet + ".pos");
}

}

std::optional<QPoint> load_position(const std::string& pet) {
    std::optional<std::string> text = pets::read_file(position_path(pet));
    if (!text) {
        return std::nullopt;
    }
    std::istringstream input(*text);
    int x = 0;
    int y = 0;
    if (!(input >> x >> y)) {
        return std::nullopt;
    }
    input >> std::ws;
    if (!input.eof()) {
        return std::nullopt;
    }
    return QPoint(x, y);
}

bool save_position(const std::string& pet, QPoint position) {
    std::string text = std::to_string(position.x()) + " " + std::to_string(position.y());
    return pets::write_file_atomic(position_path(pet), text, 0600);
}

bool mostly_visible(QPoint position, const QList<QRect>& screens) {
    QRect window(position, QSize(kWidth, kHeight));
    long long total = static_cast<long long>(kWidth) * kHeight;
    for (const QRect& screen : screens) {
        QRect overlap = window.intersected(screen);
        if (overlap.isEmpty()) {
            continue;
        }
        long long area = static_cast<long long>(overlap.width()) * overlap.height();
        if (area * 2 >= total) {
            return true;
        }
    }
    return false;
}

QPoint default_position(scene::Kind kind, QRect available, bool demo) {
    int x = available.right() - kWidth - 24;
    int y = available.bottom() - kHeight - 24;
    if (kind == scene::Kind::Crab) {
        x -= kWidth + 16;
    }
    if (demo) {
        y -= kHeight + 16;
    }
    return QPoint(x, y);
}

}
