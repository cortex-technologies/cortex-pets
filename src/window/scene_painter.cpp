#include "scene/scene.hpp"
#include "window/creature_painter.hpp"
#include "window/layout.hpp"
#include "window/scene_painter.hpp"

#include <QLinearGradient>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QPolygonF>
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <tuple>
#include <utility>

namespace pets::window {
namespace {

const QColor kRayColor(255, 255, 255, 18);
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

void sea_still(QPainter& p) {
    QLinearGradient water(0, 0, 0, kSceneHeight);
    water.setColorAt(0, QColor("#8fd3f4"));
    water.setColorAt(.25, QColor("#58a9e6"));
    water.setColorAt(1, QColor("#27509c"));
    p.setPen(Qt::NoPen);
    p.setBrush(water);
    p.drawRect(QRectF(0, 0, kWidth, kSceneHeight));
    QPainterPath sand(QPointF(0, kSceneHeight));
    for (int x = 0; x < kWidth + 8; x += 8) {
        sand.lineTo(x, kSceneHeight - 13 - std::sin(x * .021 + 1) * 5);
    }
    sand.lineTo(kWidth, kSceneHeight);
    p.fillPath(sand, QColor("#e6cf9f"));
}

void beach_still(QPainter& p) {
    QLinearGradient sky(0, 0, 0, 74);
    sky.setColorAt(0, QColor("#f9d9b8"));
    sky.setColorAt(.6, QColor("#fbc49b"));
    sky.setColorAt(1, QColor("#f7a98a"));
    p.setPen(Qt::NoPen);
    p.setBrush(sky);
    p.drawRect(QRectF(0, 0, kWidth, 76));
    const std::pair<double, int> suns[] = {{34, 60}, {25, 255}};
    for (const auto& sun : suns) {
        p.setBrush(QColor(255, 243, 214, sun.second));
        p.drawEllipse(QPointF(kWidth * .72, 66), sun.first, sun.first);
    }
    QLinearGradient water(0, 66, 0, 94);
    water.setColorAt(0, QColor("#e58f7d"));
    water.setColorAt(1, QColor("#7fb7bd"));
    p.setBrush(water);
    p.drawRect(QRectF(0, 66, kWidth, 34));
    p.setBrush(QColor("#f3dcb4"));
    p.drawRect(QRectF(0, 88, kWidth, kSceneHeight - 88));
    p.setBrush(QColor("#e5c896"));
    for (const QPointF& stone : {QPointF(24, 120), QPointF(70, 158), QPointF(150, 152), QPointF(214, 162),
                                 QPointF(262, 112), QPointF(298, 150), QPointF(110, 108)}) {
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

void sea_moving(QPainter& p, double t) {
    p.setPen(Qt::NoPen);
    p.setBrush(kRayColor);
    for (int i = 0; i < 3; ++i) {
        double x = 50 + i * 100 + std::sin(t * .3 + i) * 14;
        QPolygonF ray;
        ray << QPointF(x, 0) << QPointF(x + 26, 0) << QPointF(x - 6, kSceneHeight - 20)
            << QPointF(x - 52, kSceneHeight - 20);
        p.drawPolygon(ray);
    }
    QPainterPath wave(QPointF(1, 18));
    wave.quadTo(1, 1, 18, 1);
    wave.lineTo(kWidth - 18, 1);
    wave.quadTo(kWidth - 1, 1, kWidth - 1, 18);
    for (int x = kWidth - 1; x > 0; x -= 12) {
        wave.lineTo(x, 18 + std::sin(x * .045 + t * 1.4) * 3);
    }
    p.fillPath(wave, kWaveColor);
    p.setBrush(Qt::NoBrush);
    struct Plant {
        double x;
        double tall;
        int color;
    };
    const Plant plants[] = {{26, 34, 0}, {38, 24, 1}, {kWidth - 40, 30, 0}};
    for (const Plant& plant : plants) {
        double x = plant.x;
        double tall = plant.tall;
        double sway = std::sin(t * 1.3 + x) * 6;
        p.setPen(plant.color == 0 ? kPlantGreenPen : kPlantDarkPen);
        p.drawPath(make_path({x, kSceneHeight - 9}, {{x - 8, kSceneHeight - tall * .5, x + 8 + sway,
                                                      kSceneHeight - tall * .8, x + sway, kSceneHeight - 9 - tall}}));
    }
}

void beach_moving(QPainter& p, double t) {
    QPainterPath foam(QPointF(0, 84));
    double reach = std::sin(t * .8) * 4;
    for (int x = 0; x < kWidth + 16; x += 16) {
        foam.lineTo(x, 97 + reach + std::sin(x * .05 + t) * 2.5);
    }
    foam.lineTo(kWidth, 84);
    p.setPen(Qt::NoPen);
    p.fillPath(foam, kFoamColor);
    p.setPen(kEdgePen);
    p.setBrush(Qt::NoBrush);
    QPainterPath edge(QPointF(1, 97 + reach + std::sin(t) * 2.5));
    for (int x = 16; x < kWidth; x += 16) {
        edge.lineTo(x, 97 + reach + std::sin(x * .05 + t) * 2.5);
    }
    edge.lineTo(kWidth - 1, 97 + reach + std::sin(kWidth * .05 + t) * 2.5);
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
        double x = m.at().x + side * (30 * size + 10 * phase);
        if (x > 300 || x < 20) {
            side = -side;
            x = m.at().x + side * (30 * size + 10 * phase);
        }
        double y = m.middle() - 20 * size - 30 * phase;
        double half = 3 + 3 * phase;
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
            painter.setBrush(QColor(255, 255, 255, static_cast<int>(time * 2.2) % 3 == i ? 240 : 125));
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
