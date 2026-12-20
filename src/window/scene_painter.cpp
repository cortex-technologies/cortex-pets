#include "scene/scene.hpp"
#include "window/creature_painter.hpp"
#include "window/scene_painter.hpp"

#include <QLinearGradient>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QPolygonF>
#include <QRadialGradient>
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <tuple>
#include <utility>

namespace pets::window {
namespace {

const QPointF kSun(scene::kWidth * .72, 66);
const QColor kCloudColor(255, 246, 234, 150);
const QColor kWetSandColor(214, 178, 130, 110);
const QColor kWaveColor("#e4f6ff");
const QColor kPlantGreen("#3fae83");
const QColor kPlantDark("#2f9470");
const QColor kFoamColor(127, 183, 189);
const QColor kEdgeColor("#fffaf2");
const QColor kHeartColor("#ff5f86");
const QColor kBubblePenColor(255, 255, 255, 190);
const QColor kBubbleBrushColor(255, 255, 255, 60);
const QColor kLetterColor("white");
const QPen kBubblePen(kBubblePenColor, 1.1);
const QPen kEdgePen(kEdgeColor, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
const QPen kPlantGreenPen(kPlantGreen, 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
const QPen kPlantDarkPen(kPlantDark, 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
const QPen kLetterPen(kLetterColor, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);

QPainterPath make_path(QPointF start, std::initializer_list<std::array<double, 6>> curves) {
    QPainterPath p(start);
    for (const auto& c : curves) {
        p.cubicTo(c[0], c[1], c[2], c[3], c[4], c[5]);
    }
    return p;
}

QPainterPath ground(double height, double swell, double stretch, double offset) {
    QPainterPath p(QPointF(0, scene::kHeight));
    for (int x = 0; x < scene::kWidth + 8; x += 8) {
        p.lineTo(x, scene::kHeight - height - std::sin(x * stretch + offset) * swell);
    }
    p.lineTo(scene::kWidth, scene::kHeight);
    p.closeSubpath();
    return p;
}

void coral(QPainter& p, double x, double y, double size, const QColor& color) {
    p.setPen(QPen(color, 4 * size, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    for (const auto& [dx, dy] : {QPointF(0, -17), QPointF(-9, -12), QPointF(9, -13)}) {
        QPainterPath branch(QPointF(x, y));
        branch.quadTo(x + dx * size, y - 4 * size, x + dx * size, y + dy * size);
        p.drawPath(branch);
    }
    p.setPen(Qt::NoPen);
}

void sea_still(QPainter& p) {
    QLinearGradient water(0, 0, 0, scene::kHeight);
    water.setColorAt(0, QColor("#8fd3f4"));
    water.setColorAt(.25, QColor("#58a9e6"));
    water.setColorAt(1, QColor("#27509c"));
    p.setPen(Qt::NoPen);
    p.setBrush(water);
    p.drawRect(QRectF(0, 0, scene::kWidth, scene::kHeight));
    p.fillPath(ground(31, 9, .027, 3.4), QColor(38, 84, 160, 120));
    p.fillPath(ground(21, 6, .034, .6), QColor(33, 72, 143, 150));
    QLinearGradient sand(0, scene::kHeight - 19, 0, scene::kHeight);
    sand.setColorAt(0, QColor("#efdcb0"));
    sand.setColorAt(1, QColor("#d9bd88"));
    coral(p, 262, scene::kHeight - 9, 1, QColor("#f08fa0"));
    p.fillPath(ground(13, 5, .021, 1), sand);
    p.setBrush(QColor("#cdb07c"));
    for (const QPointF& stone : {QPointF(84, 160), QPointF(143, 163), QPointF(206, 164), QPointF(249, 162)}) {
        p.drawEllipse(stone, 2.4, 1.3);
    }
}

void beach_still(QPainter& p) {
    QLinearGradient sky(0, 0, 0, 70);
    sky.setColorAt(0, QColor("#f9d9b8"));
    sky.setColorAt(.6, QColor("#fbc49b"));
    sky.setColorAt(1, QColor("#f7a98a"));
    p.setPen(Qt::NoPen);
    p.setBrush(sky);
    p.drawRect(QRectF(0, 0, scene::kWidth, 70));
    QRadialGradient glow(kSun, 62);
    glow.setColorAt(0, QColor(255, 243, 214, 190));
    glow.setColorAt(.45, QColor(255, 243, 214, 80));
    glow.setColorAt(1, QColor(255, 243, 214, 0));
    p.setBrush(glow);
    p.drawEllipse(kSun, 62, 62);
    p.setBrush(QColor("#fff3d6"));
    p.drawEllipse(kSun, 25, 25);
    QLinearGradient water(0, 66, 0, 94);
    water.setColorAt(0, QColor("#e99a84"));
    water.setColorAt(.35, QColor("#b3a79f"));
    water.setColorAt(1, QColor("#7fb7bd"));
    p.setBrush(water);
    p.drawRect(QRectF(0, 66, scene::kWidth, 34));
    QLinearGradient sand(0, 88, 0, scene::kHeight);
    sand.setColorAt(0, QColor("#f6e2be"));
    sand.setColorAt(1, QColor("#eed3a5"));
    p.setBrush(sand);
    p.drawRect(QRectF(0, 88, scene::kWidth, scene::kHeight - 88));
    p.setBrush(QColor("#dfc08c"));
    for (const QPointF& stone : {QPointF(24, 124), QPointF(70, 158), QPointF(150, 154), QPointF(214, 162),
                                 QPointF(262, 120), QPointF(298, 150), QPointF(110, 118)}) {
        p.drawEllipse(stone, 2.4, 1.3);
    }
    p.setBrush(QColor("#f5a3a0"));
    QPolygonF star;
    for (int a = 0; a < 10; ++a) {
        double angle = (a * 36 - 90) * std::numbers::pi / 180;
        double r = a % 2 == 0 ? 8 : 3.6;
        star << QPointF(34 + std::cos(angle) * r, 152 + std::sin(angle) * r);
    }
    p.drawPolygon(star);
}

QPainterPath surface(double t, double depth, double speed, double offset) {
    QPainterPath wave(QPointF(0, 0));
    wave.lineTo(scene::kWidth, 0);
    for (int x = scene::kWidth; x > -8; x -= 8) {
        wave.lineTo(x, depth + std::sin(x * .045 + t * speed + offset) * 3);
    }
    wave.closeSubpath();
    return wave;
}

void sea_moving(QPainter& p, double t) {
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 3; ++i) {
        double x = 50 + i * 100 + std::sin(t * .3 + i) * 14;
        double strength = 42 + 16 * std::sin(t * .5 + i * 2.1);
        QLinearGradient light(0, 0, 0, scene::kHeight - 14);
        light.setColorAt(0, QColor(255, 255, 255, static_cast<int>(strength)));
        light.setColorAt(1, QColor(255, 255, 255, 0));
        p.setBrush(light);
        QPolygonF ray;
        ray << QPointF(x, 0) << QPointF(x + 26, 0) << QPointF(x - 2, scene::kHeight - 14)
            << QPointF(x - 62, scene::kHeight - 14);
        p.drawPolygon(ray);
    }
    p.fillPath(surface(t, 22, .9, 2), QColor(228, 246, 255, 90));
    p.fillPath(surface(t, 16, 1.4, 0), kWaveColor);
    p.setBrush(Qt::NoBrush);
    struct Plant {
        double x;
        double tall;
        const QPen& pen;
    };
    const Plant plants[] = {
        {26, 34, kPlantGreenPen}, {38, 24, kPlantDarkPen}, {scene::kWidth - 34, 30, kPlantGreenPen}};
    for (const Plant& plant : plants) {
        double x = plant.x;
        double tall = plant.tall;
        double sway = std::sin(t * 1.3 + x) * 6;
        p.setPen(plant.pen);
        p.drawPath(
            make_path({x, scene::kHeight - 9}, {{x - 8, scene::kHeight - tall * .5, x + 8 + sway,
                                                 scene::kHeight - tall * .8, x + sway, scene::kHeight - 9 - tall}}));
    }
}

void cloud(QPainter& p, double x, double y, double size) {
    QPainterPath shape;
    shape.setFillRule(Qt::WindingFill);
    shape.addRoundedRect(QRectF(x - 24 * size, y - 5 * size, 48 * size, 10 * size), 5 * size, 5 * size);
    shape.addEllipse(QPointF(x - 8 * size, y - 5 * size), 9 * size, 8 * size);
    shape.addEllipse(QPointF(x + 7 * size, y - 4 * size), 7 * size, 6 * size);
    p.fillPath(shape, kCloudColor);
}

double drift(double start, double speed, double t) {
    double span = scene::kWidth + 80;
    return std::fmod(start + speed * t, span) - 40;
}

void sailboat(QPainter& p, double x, double y, double tilt) {
    p.save();
    p.translate(x, y);
    p.rotate(tilt);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#fff6ea"));
    p.drawPolygon(QPolygonF({QPointF(1, -17), QPointF(1, -3), QPointF(10, -3)}));
    p.setBrush(QColor("#f6cdb6"));
    p.drawPolygon(QPolygonF({QPointF(-1, -14), QPointF(-1, -3), QPointF(-7, -3)}));
    p.setBrush(QColor("#a9604a"));
    p.drawPolygon(QPolygonF({QPointF(-9, -2), QPointF(11, -2), QPointF(7, 3), QPointF(-6, 3)}));
    p.restore();
}

QPainterPath shoreline(double t, double reach, double top) {
    QPainterPath p(QPointF(0, top));
    for (int x = 0; x <= scene::kWidth; x += 8) {
        p.lineTo(x, reach + std::sin(x * .05 + t) * 2.5);
    }
    p.lineTo(scene::kWidth, top);
    p.closeSubpath();
    return p;
}

void beach_moving(QPainter& p, double t) {
    cloud(p, drift(90, 1.6, t), 26, 1);
    cloud(p, drift(250, 1.1, t), 42, .7);
    sailboat(p, drift(108, .7, t), 72 + std::sin(t * 1.1) * .8, std::sin(t * .9) * 3);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 5; ++i) {
        double shimmer = .5 + .5 * std::sin(t * 1.7 + i * 1.9);
        double half = (20 - i * 2.4) * (.55 + .45 * shimmer);
        p.setBrush(QColor(255, 243, 214, static_cast<int>(60 + 110 * shimmer)));
        p.drawRoundedRect(QRectF(kSun.x() - half + std::sin(t + i) * 2, 69 + i * 4.2, half * 2, 1.6), .8, .8);
    }
    double reach = 97 + std::sin(t * .8) * 4;
    p.fillPath(shoreline(t * .5 + 1, 105.5, 92), kWetSandColor);
    p.fillPath(shoreline(t, reach, 86), kFoamColor);
    p.setPen(kEdgePen);
    p.setBrush(Qt::NoBrush);
    QPainterPath edge(QPointF(-4, reach + std::sin(t - .2) * 2.5));
    for (int x = 4; x <= scene::kWidth + 4; x += 8) {
        edge.lineTo(x, reach + std::sin(x * .05 + t) * 2.5);
    }
    p.drawPath(edge);
}

void heart(QPainter& p, double x, double y, double r) {
    p.fillPath(make_path({x, y + r}, {{x - r * 2, y - r * .4, x - r * .9, y - r * 1.6, x, y - r * .4},
                                      {x + r * .9, y - r * 1.6, x + r * 2, y - r * .4, x, y + r}}),
               kHeartColor);
}

void sleeping_letters(QPainter& p, const scene::Creature& m, double time) {
    double side = std::copysign(1.0, m.face());
    double size = m.scale();
    for (int i = 0; i < 3; ++i) {
        double raw = time / 3.6 + i / 3.0;
        double phase = raw - std::floor(raw);
        double opacity = .85 * std::sin(std::numbers::pi * phase);
        if (opacity <= 0)
            continue;
        double x = m.at().x + side * (30 * size + 22 * phase);
        if (x > 300 || x < 20) {
            side = -side;
            x = m.at().x + side * (30 * size + 22 * phase);
        }
        double y = m.middle() - 20 * size - 40 * phase;
        double half = 2.4 + 2.4 * phase;
        p.save();
        p.setOpacity(opacity);
        p.setPen(kLetterPen);
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(x - half, y - half), QPointF(x + half, y - half));
        p.drawLine(QPointF(x + half, y - half), QPointF(x - half, y + half));
        p.drawLine(QPointF(x - half, y + half), QPointF(x + half, y + half));
        p.restore();
    }
}

}

Palette palette_for(scene::Kind kind) {
    static const QColor sea_card("#141a33");
    static const QColor sea_loud("#ffffff");
    static const QColor sea_soft("#c3ccf0");
    static const QColor sea_faint("#8e9ac9");
    static const QColor beach_card("#2b1f1a");
    static const QColor beach_loud("#fff7f0");
    static const QColor beach_soft("#eccfbf");
    static const QColor beach_faint("#bd9885");
    if (kind == scene::Kind::Whale) {
        return {sea_card, sea_loud, sea_soft, sea_faint};
    }
    return {beach_card, beach_loud, beach_soft, beach_faint};
}

void paint_backdrop(QPainter& painter, scene::Kind kind) {
    painter.save();
    if (kind == scene::Kind::Whale)
        sea_still(painter);
    else
        beach_still(painter);
    painter.restore();
}

void paint_surroundings(QPainter& painter, scene::Kind kind, double time) {
    painter.save();
    if (kind == scene::Kind::Whale)
        sea_moving(painter, time);
    else
        beach_moving(painter, time);
    painter.restore();
}

void paint_scene(QPainter& painter, const scene::Scene& scene, double time) {
    painter.save();
    for (const scene::Creature* creature : scene.by_depth()) {
        paint_creature(painter, *creature, time);
    }
    if (scene.kind() == scene::Kind::Whale) {
        painter.setPen(kBubblePen);
        painter.setBrush(kBubbleBrushColor);
        for (const scene::Speck& speck : scene.specks()) {
            painter.drawEllipse(QPointF(speck.at.x, speck.at.y), speck.size, speck.size);
        }
    } else {
        painter.setPen(Qt::NoPen);
        for (const scene::Speck& speck : scene.specks()) {
            int alpha = std::clamp(static_cast<int>(230 * (1 - speck.age / .6)), 0, 255);
            painter.setBrush(QColor(203, 164, 106, alpha));
            painter.drawEllipse(QPointF(speck.at.x, speck.at.y), 1.7, 1.7);
        }
    }
    const scene::Creature& main = scene.main();
    double high = main.middle();
    double size = main.scale();
    if (main.mood() == scene::Mood::Think || main.mood() == scene::Mood::Wait) {
        painter.setPen(Qt::NoPen);
        double side = std::copysign(1.0, main.face());
        for (int i = 0; i < 3; ++i) {
            double pulse = std::max(0.0, std::sin(time * 4 - i * 1.1));
            painter.setBrush(QColor(255, 255, 255, static_cast<int>(125 + 120 * pulse)));
            painter.drawEllipse(
                QPointF(main.at().x + side * (36 + i * 11), high - 38 * size + std::sin(time * 2 + i) * 2), 3.6, 3.6);
        }
    } else if (main.mood() == scene::Mood::Happy) {
        for (int i = 0; i < 3; ++i) {
            double a = time * 1.7 + i * 2.1;
            heart(painter, main.at().x + std::cos(a) * 62, high - 14 + std::sin(a) * 34, 5 + std::sin(a * 2));
        }
    } else if (main.mood() == scene::Mood::Sleep) {
        sleeping_letters(painter, main, time);
    }
    painter.restore();
}

}
