#include "window/creature_painter.hpp"

#include <QColor>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QPolygonF>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <tuple>

namespace pets::window {
namespace {

const QColor kInk("#16204d");
const QColor kGold("#ffcf4a");

QPen pen(const QColor& color, double width) {
    return QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
}

QColor mix(const QColor& a, const QColor& b, double part) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * part, a.greenF() + (b.greenF() - a.greenF()) * part,
                            a.blueF() + (b.blueF() - a.blueF()) * part);
}

QPainterPath make_path(QPointF start, std::initializer_list<std::array<double, 6>> curves) {
    QPainterPath p(start);
    for (const auto& c : curves) {
        p.cubicTo(c[0], c[1], c[2], c[3], c[4], c[5]);
    }
    return p;
}

const QPainterPath& whale_body() {
    static const QPainterPath p = make_path({-40, -2}, {{-34, -26, -8, -35, 14, -32},
                                                        {38, -29, 47, -13, 46, 3},
                                                        {44, 23, 22, 31, 0, 28},
                                                        {-20, 25, -35, 14, -40, -2}});
    return p;
}

const QPainterPath& whale_tail() {
    static const QPainterPath p = make_path({8, -10}, {{-8, -8, -12, -10, -17, -14},
                                                       {-21, -27, -34, -27, -36, -22},
                                                       {-35, -15, -28, -11, -23, -8},
                                                       {-30, -4, -36, 2, -33, 8},
                                                       {-25, 11, -17, 4, -14, -2},
                                                       {-8, 4, 0, 10, 8, 11}});
    return p;
}

const QPainterPath& whale_fin() {
    static const QPainterPath p = make_path({-7, 0}, {{-10, 12, -14, 20, -11, 25}, {0, 24, 9, 12, 8, 0}});
    return p;
}

const QPainterPath& whale_belly() {
    static const QPainterPath p = [] {
        QPainterPath belly;
        belly.addEllipse(QRectF(-26, 8, 80, 40));
        return belly.intersected(whale_body());
    }();
    return p;
}

const QPainterPath& crab_body() {
    static const QPainterPath p = make_path(
        {-36, 2},
        {{-36, -20, -20, -28, 0, -28}, {20, -28, 36, -20, 36, 2}, {36, 17, 20, 25, 0, 25}, {-20, 25, -36, 17, -36, 2}});
    return p;
}

const QPainterPath& crab_belly() {
    static const QPainterPath p = [] {
        QPainterPath belly;
        belly.addEllipse(QRectF(-25, 12, 50, 30));
        return belly.intersected(crab_body());
    }();
    return p;
}

const QPainterPath& crab_claw() {
    static const QPainterPath p = [] {
        QPainterPath claw;
        claw.addEllipse(QRectF(-10, -11, 20, 21));
        QPainterPath cut(QPointF(0, 1));
        cut.lineTo(-5, -14);
        cut.lineTo(5, -14);
        cut.closeSubpath();
        return claw.subtracted(cut);
    }();
    return p;
}

const QPainterPath& quill_shape() {
    static const QPainterPath p = make_path({0, 2}, {{-13, -8, -11, -28, 3, -40}, {13, -27, 11, -8, 0, 2}});
    return p;
}

void eye(QPainter& p, const QRectF& box, double t, scene::Mood mood, double look) {
    double phase = std::fmod(t, 3.7);
    if (phase < 0)
        phase += 3.7;
    bool sleepy = mood == scene::Mood::Sleep;
    if (sleepy || mood == scene::Mood::Happy || phase < .14) {
        p.setPen(pen(kInk, 2.2));
        p.setBrush(Qt::NoBrush);
        double start = mood == scene::Mood::Happy ? 20.0 : 200.0;
        p.drawArc(box.adjusted(1.5, 3, -1.5, -3), start * 16, 140 * 16);
        p.setPen(Qt::NoPen);
        return;
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("white"));
    p.drawEllipse(box);
    double dy = 0;
    if (mood == scene::Mood::Think)
        dy = -2;
    else if (mood == scene::Mood::Read)
        dy = 2.5;
    else if (mood == scene::Mood::Sad)
        dy = 2;
    QPointF c = box.center() + QPointF(look, dy + .5);
    p.setBrush(kInk);
    p.drawEllipse(c, box.width() * .31, box.width() * .34);
    p.setBrush(QColor("white"));
    p.drawEllipse(c + QPointF(1.6, -2.2), 1.9, 1.9);
}

void crown(QPainter& p) {
    p.setPen(pen(QColor("#c8901c"), 1.4));
    p.setBrush(kGold);
    QPolygonF points;
    points << QPointF(-16, -25) << QPointF(-19, -43) << QPointF(-8, -34) << QPointF(0, -47) << QPointF(8, -34)
           << QPointF(19, -43) << QPointF(16, -25);
    p.drawPolygon(points);
    p.setPen(Qt::NoPen);
    for (const auto& bead :
         {std::tuple<double, double, const char*>{-19, -43, "#ff6b8f"}, {0, -47, "#6cc5ff"}, {19, -43, "#ff6b8f"}}) {
        p.setBrush(QColor(std::get<2>(bead)));
        p.drawEllipse(QPointF(std::get<0>(bead), std::get<1>(bead)), 3, 3);
    }
}

void quill(QPainter& p) {
    p.save();
    p.translate(15, -22);
    p.rotate(28);
    p.setPen(pen(QColor("#5a63b8"), 1.2));
    p.setBrush(QColor("#aeb8ff"));
    p.drawPath(quill_shape());
    p.setPen(pen(QColor("#5a63b8"), 1.6));
    p.drawLine(QPointF(0, 8), QPointF(2, -32));
    p.restore();
}

void blossom(QPainter& p) {
    p.save();
    p.translate(15, -27);
    p.setPen(pen(QColor("#e57aa2"), 1));
    p.setBrush(QColor("#ffc2d9"));
    for (int i = 0; i < 5; ++i) {
        p.save();
        p.rotate(i * 72);
        p.drawEllipse(QRectF(-5.5, -15, 11, 13));
        p.restore();
    }
    p.setPen(Qt::NoPen);
    p.setBrush(kGold);
    p.drawEllipse(QPointF(0, 0), 4, 4);
    p.restore();
}

void wizard_hat(QPainter& p) {
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#6a4fc4"));
    QPolygonF points;
    points << QPointF(-15, -26) << QPointF(5, -56) << QPointF(15, -26);
    p.drawPolygon(points);
    p.drawEllipse(QRectF(-23, -30, 46, 9));
    p.setBrush(kGold);
    p.drawEllipse(QPointF(2, -38), 3.2, 3.2);
}

void mark(QPainter& p, scene::Mark value) {
    switch (value) {
    case scene::Mark::Opus:
        crown(p);
        break;
    case scene::Mark::Sonnet:
        quill(p);
        break;
    case scene::Mark::Haiku:
        blossom(p);
        break;
    case scene::Mark::Fable:
        wizard_hat(p);
        break;
    case scene::Mark::None:
        break;
    }
}

void draw_whale(QPainter& p, const scene::Creature& c, double time) {
    const scene::Mood mood = c.mood();
    const bool sleepy = mood == scene::Mood::Sleep;
    const double size = c.scale();
    const double beat = c.beat();
    const double bob = sleepy ? 1.5 : 4.0;
    const double breath = sleepy ? 1 + .02 * std::sin(1.0 * time) : 1.0;
    const QColor base = c.small() ? QColor("#93b4ff") : QColor("#4d6bfe");
    const QColor deep_base = c.small() ? QColor("#7698f2") : QColor("#3a53d6");
    const QColor belly_base = c.small() ? QColor("#eff4ff") : QColor("#dfe6ff");
    const QColor lines_base = c.small() ? QColor("#cfdcff") : QColor("#b9c6fb");
    double haze = std::max(0.0, .5 - c.near()) * .9;
    QColor skin = mix(base, QColor("#4a8fd0"), haze);
    QColor deep = mix(deep_base, QColor("#4a8fd0"), haze);
    QColor belly = mix(belly_base, QColor("#4a8fd0"), haze);
    QColor lines = mix(lines_base, QColor("#4a8fd0"), haze);

    double t = time + c.phase();
    p.save();
    p.translate(c.at().x, c.at().y + std::sin(t * 1.9) * bob * size);
    double face = c.face();
    double face_scale = std::abs(face) > .15 ? face : std::copysign(.15, face);
    p.scale(size * face_scale, size * breath);
    p.rotate(std::sin(t * 1.5) * 4 + (mood == scene::Mood::Sad ? 10 : 0) + c.turn_degrees());
    p.setPen(Qt::NoPen);
    p.save();
    p.translate(-35, -3);
    p.rotate(std::sin(t * beat) * (sleepy ? 4.0 : 15.0) + 12);
    p.fillPath(whale_tail(), deep);
    p.restore();
    p.fillPath(whale_body(), skin);
    p.fillPath(whale_belly(), belly);
    if (!c.small()) {
        p.setPen(QPen(lines, 1.4));
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < 4; ++i) {
            p.drawArc(QRectF(-17 + i * 9, 10 + i * .5, 40, 17), 215 * 16, 50 * 16);
        }
        p.setPen(Qt::NoPen);
    }
    p.setBrush(QColor(255, 255, 255, 55));
    p.drawEllipse(QRectF(-10, -28, 30, 8));
    p.save();
    p.translate(-2, 12);
    p.rotate(28 + std::sin(t * beat * .8) * 20);
    p.fillPath(whale_fin(), deep);
    p.restore();
    p.setBrush(QColor(255, 140, 170, 150));
    p.drawEllipse(QRectF(14, 4, 11, 7));
    eye(p, QRectF(19, -14, 16, 17), t, mood, 1);
    p.setPen(pen(kInk, 2.2));
    p.setBrush(Qt::NoBrush);
    if (mood == scene::Mood::Sad) {
        p.drawArc(QRectF(30, 10, 11, 8), 30 * 16, 120 * 16);
    } else if (mood == scene::Mood::Think || mood == scene::Mood::Wait || sleepy) {
        p.drawEllipse(QRectF(35, 7, 4, 4));
    } else {
        p.drawArc(QRectF(27, 2, 14, 10), 200 * 16, 140 * 16);
    }
    if (mood == scene::Mood::Read) {
        p.setPen(QPen(kGold, 2));
        p.drawEllipse(QRectF(17, -16, 20, 20));
        p.drawLine(QPointF(17, -7), QPointF(2, -11));
    }
    if ((mood == scene::Mood::Work || mood == scene::Mood::Happy) && c.flip_progress() <= 0) {
        p.setPen(pen(QColor("#eaf8ff"), 2.6));
        double up = 10 + 4 * std::sin(t * 8);
        for (int side : {-1, 1}) {
            p.drawPath(
                make_path({10, -34}, {{10, -34 - up, 10 + side * 4.0, -38 - up, 10 + side * 11.0, -32 - up * .6}}));
        }
    }
    p.restore();
}

void draw_crab(QPainter& p, const scene::Creature& c, double time) {
    const scene::Mood mood = c.mood();
    const bool sleepy = mood == scene::Mood::Sleep;
    const double size = c.scale();
    const double beat = c.beat();
    const double breath = sleepy ? 1 + .02 * std::sin(1.0 * time) : 1.0;
    double t = time + c.phase();
    const double walk = sleepy ? 0.0 : t * beat * 1.6;
    const double hop = mood == scene::Mood::Happy ? std::abs(std::sin(t * 6)) * 14 : std::abs(std::sin(walk)) * 2;
    const QColor skin = c.small() ? QColor("#f6bfa5") : QColor("#d97757");
    const QColor deep = c.small() ? QColor("#eaa183") : QColor("#b95a3c");
    const QColor belly = c.small() ? QColor("#ffe9dc") : QColor("#f3c3ac");
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(120, 70, 40, 46));
    p.drawEllipse(QPointF(c.at().x, c.at().y), (36 - hop * .6) * size, 5 * size);
    p.save();
    p.translate(c.at().x, c.at().y - (31 + hop + 26 * std::sin(std::numbers::pi * c.flip_progress())) * size);
    p.scale(size, size * (mood == scene::Mood::Sad ? .93 : 1) * breath);
    p.rotate(c.turn_degrees() + std::sin(walk) * ((mood == scene::Mood::Work || mood == scene::Mood::Happy) ? 3 : 1.2));
    p.setBrush(Qt::NoBrush);
    p.setPen(pen(deep, 5.5));
    for (int side : {-1, 1}) {
        for (int i = 0; i < 3; ++i) {
            double lift = std::sin(walk * 1.5 + i * 2 + side) * 3;
            QPolygonF leg;
            leg << QPointF(side * (20 + i * 5), 12 - i * 3) << QPointF(side * (33 + i * 5), 17 - i * 5 + lift)
                << QPointF(side * (34 + i * 6), 29 - i * 4 + lift);
            p.drawPolyline(leg);
        }
    }
    for (int side : {-1, 1}) {
        p.save();
        p.translate(side * 33, -6);
        if (sleepy) {
            p.rotate(side * 50);
        } else {
            double wave_amp = 7;
            if (mood == scene::Mood::Work)
                wave_amp = 26;
            else if (mood == scene::Mood::Happy)
                wave_amp = 30;
            else if (mood == scene::Mood::Sad)
                wave_amp = 2;
            double wave = wave_amp * std::sin(t * beat + (mood == scene::Mood::Happy ? 0 : side));
            p.rotate(side * ((mood == scene::Mood::Sad ? 70 : 8) + wave * .6));
        }
        p.setPen(pen(deep, 6));
        p.drawLine(QPointF(0, 4), QPointF(side * 8, -9));
        p.translate(side * 10, -19);
        p.setPen(Qt::NoPen);
        p.fillPath(crab_claw(), skin);
        p.restore();
    }
    p.setPen(Qt::NoPen);
    p.fillPath(crab_body(), skin);
    p.fillPath(crab_belly(), belly);
    p.setBrush(QColor(255, 255, 255, 60));
    p.drawEllipse(QRectF(-22, -23, 22, 7));
    p.setBrush(QColor(255, 110, 120, 120));
    p.drawEllipse(QRectF(-29, 1, 10, 6));
    p.drawEllipse(QRectF(19, 1, 10, 6));
    for (int x : {-18, 3}) {
        eye(p, QRectF(x, -15, 15, 17), t, mood, c.face() * 2);
    }
    p.setPen(pen(QColor("#5a2a1b"), 2.2));
    p.setBrush(Qt::NoBrush);
    if (mood == scene::Mood::Sad) {
        p.drawArc(QRectF(-5, 8, 10, 8), 30 * 16, 120 * 16);
    } else if (mood == scene::Mood::Think || mood == scene::Mood::Wait || sleepy) {
        p.drawEllipse(QRectF(-2, 7, 4, 4));
    } else {
        p.drawArc(QRectF(-7, 0, 14, 11), 200 * 16, 140 * 16);
    }
    if (mood == scene::Mood::Read) {
        p.setPen(QPen(QColor("#5a3a2e"), 2));
        p.drawEllipse(QRectF(-20, -16, 19, 19));
        p.drawEllipse(QRectF(1, -16, 19, 19));
    }
    mark(p, c.mark());
    p.restore();
}

}

void paint_creature(QPainter& painter, const scene::Creature& creature, double time) {
    if (creature.kind() == scene::Kind::Whale)
        draw_whale(painter, creature, time);
    else
        draw_crab(painter, creature, time);
}

}
