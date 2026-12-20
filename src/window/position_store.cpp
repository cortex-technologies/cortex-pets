#include "window/layout.hpp"
#include "window/position_store.hpp"

#include "core/files.hpp"
#include "core/paths.hpp"
#include "core/session.hpp"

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

std::optional<SavedPosition> load_position(const std::string& pet) {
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
    SavedPosition saved;
    saved.at = QPoint(x, y);
    int percent = 0;
    if (input >> percent) {
        if (!pets::valid_size(percent)) {
            return std::nullopt;
        }
        saved.percent = percent;
    }
    input >> std::ws;
    if (!input.eof()) {
        return std::nullopt;
    }
    return saved;
}

bool save_position(const std::string& pet, QPoint position, int percent) {
    std::string text =
        std::to_string(position.x()) + " " + std::to_string(position.y()) + " " + std::to_string(percent);
    return pets::write_file_atomic(position_path(pet), text, 0600);
}

bool mostly_visible(QRect window, const QList<QRect>& screens) {
    long long total = static_cast<long long>(window.width()) * window.height();
    if (total <= 0)
        return false;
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

QPoint default_position(scene::Kind kind, QRect available, QSize window, int whale_width, bool demo) {
    int x = available.right() - 24 - window.width();
    int y = available.bottom() - 24 - window.height();
    if (kind == scene::Kind::Crab) {
        x -= whale_width + 16;
    }
    if (demo) {
        y -= layout_for(100).height + 16;
    }
    return QPoint(x, y);
}

QPoint resized_position(QRect window, QSize size, QRect screen) {
    bool keep_right = 2LL * window.x() + window.width() > 2LL * screen.x() + screen.width();
    bool keep_bottom = 2LL * window.y() + window.height() > 2LL * screen.y() + screen.height();
    int x = keep_right ? window.x() + window.width() - size.width() : window.x();
    int y = keep_bottom ? window.y() + window.height() - size.height() : window.y();
    return QPoint(x, y);
}

}
