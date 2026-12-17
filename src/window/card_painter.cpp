#include "scene/scene.hpp"
#include "window/card_painter.hpp"
#include "window/scene_painter.hpp"

#include <QColor>
#include <QFontMetrics>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace pets::window {
namespace {

const QColor kControlBg(20, 20, 35, 150);
constexpr double kRestingControls = .7;
const QColor kWhite("white");
const QPen kControlPen(kWhite, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);

QPen pen(const QColor& color, double width) {
    return QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
}

QFont foot_font(const QFont& font) {
    QFont small(font);
    small.setPixelSize(11);
    return small;
}

void arrow(QPainter& p, double x, bool right) {
    p.setPen(Qt::NoPen);
    p.setBrush(kControlBg);
    p.drawEllipse(QPointF(x, 84), 11, 11);
    p.setPen(kControlPen);
    QPolygonF chevron;
    double dir = right ? 1.0 : -1.0;
    chevron << QPointF(x - dir * 4, 79) << QPointF(x + dir * 0, 84) << QPointF(x - dir * 4, 89);
    p.drawPolyline(chevron);
}

}

void paint_words(QPainter& painter, const Palette& palette, const QFont& font, const view::Label& label,
                 int foot_width) {
    painter.save();
    QFont small = foot_font(font);
    QFont bold(font);
    bold.setPixelSize(13);
    bold.setWeight(QFont::DemiBold);
    int width = kWidth - 2 * kPadding;
    painter.setFont(bold);
    painter.setPen(palette.loud);
    QString headline = QString::fromStdString(label.headline);
    painter.drawText(QRectF(kPadding, kHeadlineTop, width, 18), Qt::AlignVCenter,
                     QFontMetrics(bold).elidedText(headline, Qt::ElideRight, width));
    painter.setFont(small);
    painter.setPen(palette.soft);
    QFontMetrics metrics(small);
    QString said = QString::fromStdString(label.said).simplified();
    QStringList words = said.split(' ', Qt::SkipEmptyParts);
    QStringList lines;
    QString line;
    for (const QString& word : words) {
        QString candidate = line.isEmpty() ? word : line + " " + word;
        if (metrics.horizontalAdvance(candidate) > width && !line.isEmpty()) {
            lines.append(line);
            line = word;
        } else {
            line = candidate;
        }
    }
    lines.append(line);
    if (lines.size() > 2) {
        QString combined = lines[1];
        for (int i = 2; i < lines.size(); ++i) {
            combined += " " + lines[i];
        }
        lines.resize(1);
        lines.append(combined);
    }
    for (int i = 0; i < lines.size(); ++i) {
        painter.drawText(QRectF(kPadding, kSaidTop + i * kLineHeight, width, kLineHeight), Qt::AlignVCenter,
                         metrics.elidedText(lines[i], Qt::ElideRight, width));
    }
    painter.setPen(palette.faint);
    int footer = std::max(0, foot_width);
    painter.drawText(QRectF(kPadding, kFootTop, footer, kLineHeight), Qt::AlignVCenter,
                     metrics.elidedText(QString::fromStdString(label.foot), Qt::ElideRight, footer));
    painter.restore();
}

void paint_dots(QPainter& painter, const Palette& palette, const QFont& font, const std::vector<view::PageDot>& dots,
                double time) {
    if (dots.size() <= 1)
        return;
    painter.save();
    if (dots.size() > kMaxDots) {
        std::size_t current = 0;
        for (std::size_t i = 0; i < dots.size(); ++i) {
            if (dots[i].current) {
                current = i;
                break;
            }
        }
        QFont small = foot_font(font);
        painter.setFont(small);
        painter.setPen(palette.loud);
        QString counter = QString("%1 / %2").arg(current + 1).arg(dots.size());
        painter.drawText(QRectF(kPadding, kFootTop, kWidth - 2 * kPadding, kLineHeight),
                         static_cast<int>(Qt::AlignRight | Qt::AlignVCenter), counter);
        painter.restore();
        return;
    }
    painter.setPen(Qt::NoPen);
    for (std::size_t i = 0; i < dots.size(); ++i) {
        const view::PageDot& dot = dots[i];
        QColor color;
        switch (dot.state) {
        case view::Dot::Waiting:
            color = QColor("#ffc24a");
            break;
        case view::Dot::Done:
            color = QColor("#63d297");
            break;
        case view::Dot::Failed:
            color = QColor("#ff6b6b");
            break;
        case view::Dot::Working:
        case view::Dot::Stopped:
            color = dot.current ? palette.loud : palette.faint;
            break;
        }
        double diameter = dot.current ? 8.0 : 6.0;
        if (dot.pulsing) {
            diameter += 2.0 * std::abs(std::sin(4.0 * time));
        }
        painter.setBrush(color);
        painter.drawEllipse(dot_rect(i, dots.size()).center(), diameter / 2, diameter / 2);
    }
    painter.restore();
}

int foot_width(std::size_t pages) {
    constexpr int total = kWidth - 2 * kPadding;
    if (pages <= 1)
        return total;
    int reserved = 0;
    if (pages <= kMaxDots) {
        reserved = static_cast<int>((pages - 1) * 12 + 8);
    } else {
        QFont font;
        font.setPixelSize(11);
        QString text = QString::number(pages) + " / " + QString::number(pages);
        reserved = QFontMetrics(font).horizontalAdvance(text);
    }
    return total - reserved - 10;
}

void round_corners(QPainter& painter) {
    static const QPainterPath outside = [] {
        QRectF card(0, 0, kWidth, kHeight);
        QPainterPath square;
        square.addRect(card);
        QPainterPath rounded;
        rounded.addRoundedRect(card, 18, 18);
        return square.subtracted(rounded);
    }();
    painter.save();
    painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    painter.fillPath(outside, Qt::black);
    painter.restore();
}

void paint_controls(QPainter& painter, bool hovered, std::size_t current, std::size_t count) {
    painter.save();
    if (hovered && current > 0) {
        arrow(painter, 17, false);
    }
    if (hovered && current + 1 < count) {
        arrow(painter, kWidth - 17, true);
    }
    painter.setOpacity(hovered ? 1 : kRestingControls);
    painter.setPen(Qt::NoPen);
    painter.setBrush(kControlBg);
    painter.drawEllipse(QPointF(kWidth - 19, 19), 10, 10);
    painter.setPen(pen(kWhite, 1.6));
    painter.drawLine(QPointF(kWidth - 22.5, 15.5), QPointF(kWidth - 15.5, 22.5));
    painter.drawLine(QPointF(kWidth - 15.5, 15.5), QPointF(kWidth - 22.5, 22.5));
    painter.setPen(Qt::NoPen);
    painter.setBrush(kControlBg);
    painter.drawEllipse(QPointF(kWidth - 43, 19), 10, 10);
    painter.setPen(pen(kWhite, 1.6));
    painter.drawLine(QPointF(kWidth - 43 - 3.5, 19), QPointF(kWidth - 43 + 3.5, 19));
    painter.restore();
}

}
