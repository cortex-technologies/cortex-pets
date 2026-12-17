#pragma once
#include <QPointF>
#include <QRectF>
#include <cmath>
#include <cstddef>

namespace pets::window {

constexpr int kWidth = 320;
constexpr int kSceneHeight = 168;
constexpr int kHeight = 264;
constexpr int kPadding = 14;
constexpr int kHeadlineTop = kSceneHeight + 10;
constexpr int kSaidTop = kSceneHeight + 32;
constexpr int kLineHeight = 16;
constexpr int kFootTop = kHeight - 26;
constexpr std::size_t kMaxDots = 6;

enum class Zone { None, Minimize, Close, Previous, Next, Dot };

struct Hit {
    Zone zone = Zone::None;
    std::size_t dot = 0;
};

inline QRectF dot_rect(std::size_t index, std::size_t count) {
    if (count == 0 || index >= count)
        return QRectF();
    double cx = static_cast<double>(kWidth - kPadding - 4) - 12.0 * static_cast<double>(count - 1 - index);
    double cy = kFootTop + kLineHeight / 2.0;
    return QRectF(cx - 6, cy - 10, 12, 20);
}

inline Hit hit_test(QPointF at, std::size_t current, std::size_t count) {
    auto near = [&](double x, double y, double radius) { return std::hypot(at.x() - x, at.y() - y) <= radius; };
    if (near(kWidth - 19, 19, 12))
        return {Zone::Close, 0};
    if (near(kWidth - 43, 19, 12))
        return {Zone::Minimize, 0};
    if (current > 0 && near(17, 84, 14))
        return {Zone::Previous, 0};
    if (current + 1 < count && near(kWidth - 17, 84, 14))
        return {Zone::Next, 0};
    if (count >= 2 && count <= kMaxDots) {
        for (std::size_t i = 0; i < count; ++i) {
            QRectF box = dot_rect(i, count);
            if (std::abs(at.x() - box.center().x()) <= 6 && std::abs(at.y() - box.center().y()) <= 10)
                return {Zone::Dot, i};
        }
    }
    return {Zone::None, 0};
}

}
