#pragma once
#include <QPointF>
#include <QRectF>
#include <cmath>
#include <cstddef>

namespace pets::window {

struct Layout {
    int percent;
    int width;
    int height;
    int scene_height;
    double scene_scale;
    int padding;
    int corner;
    int headline_top;
    int headline_height;
    int headline_pixels;
    int said_top;
    int said_lines;
    int line_height;
    int small_pixels;
    int foot_top;
    bool short_foot;
    std::size_t max_dots;
    double button_radius;
    double button_reach;
    double button_y;
    double close_inset;
    double minimize_inset;
    bool buttons_on_hover;
    double arrow_radius;
    double arrow_reach;
    double arrow_inset;
    double arrow_y;
};

inline constexpr Layout kLayout100{100, 320,   264, 168, 1,  14, 18, 178, 18,    13, 200, 2,  16, 11,
                                   238, false, 6,   10,  12, 19, 19, 43,  false, 11, 14,  17, 84};
inline constexpr Layout kLayout75{75,  240,   196, 124, .75,  12, 16, 131, 17,    12, 149, 1,  15, 11,
                                  173, false, 6,   9,   10.5, 16, 16, 37,  false, 10, 13,  15, 62};
inline constexpr Layout kLayout50{50,  160,  132, 84, .5, 8,  14, 90, 16,   11, 106, 0,  14, 10,
                                  109, true, 3,   8,  9,  13, 13, 31, true, 8,  11,  12, 42};

inline const Layout& layout_for(int percent) {
    if (percent == 75)
        return kLayout75;
    if (percent == 50)
        return kLayout50;
    return kLayout100;
}

enum class Zone { None, Minimize, Close, Previous, Next, Dot };

struct Hit {
    Zone zone = Zone::None;
    std::size_t dot = 0;
};

inline QRectF dot_rect(const Layout& layout, std::size_t index, std::size_t count) {
    if (count == 0 || index >= count)
        return QRectF();
    double cx = static_cast<double>(layout.width - layout.padding - 4) - 12.0 * static_cast<double>(count - 1 - index);
    double cy = layout.foot_top + layout.line_height / 2.0;
    return QRectF(cx - 6, cy - 10, 12, 20);
}

inline Hit hit_test(const Layout& layout, QPointF at, std::size_t current, std::size_t count) {
    auto near = [&](double x, double y, double radius) { return std::hypot(at.x() - x, at.y() - y) <= radius; };
    if (near(layout.width - layout.close_inset, layout.button_y, layout.button_reach))
        return {Zone::Close, 0};
    if (near(layout.width - layout.minimize_inset, layout.button_y, layout.button_reach))
        return {Zone::Minimize, 0};
    if (current > 0 && near(layout.arrow_inset, layout.arrow_y, layout.arrow_reach))
        return {Zone::Previous, 0};
    if (current + 1 < count && near(layout.width - layout.arrow_inset, layout.arrow_y, layout.arrow_reach))
        return {Zone::Next, 0};
    if (count >= 2 && count <= layout.max_dots) {
        for (std::size_t i = 0; i < count; ++i) {
            QRectF box = dot_rect(layout, i, count);
            if (std::abs(at.x() - box.center().x()) <= 6 && std::abs(at.y() - box.center().y()) <= 10)
                return {Zone::Dot, i};
        }
    }
    return {Zone::None, 0};
}

}
