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

QFont sized_font(const QFont& font, int pixels) {
    QFont small(font);
    small.setPixelSize(pixels);
    return small;
}

void arrow(QPainter& p, const Layout& layout, double x, bool right) {
    double y = layout.arrow_y;
    double radius = layout.arrow_radius;
    p.setPen(Qt::NoPen);
    p.setBrush(kControlBg);
    p.drawEllipse(QPointF(x, y), radius, radius);
    p.setPen(kControlPen);
    QPolygonF chevron;
    double dir = right ? 1.0 : -1.0;
    double width = radius * 4.0 / 11.0;
    double half = radius * 5.0 / 11.0;
    chevron << QPointF(x - dir * width, y - half) << QPointF(x, y) << QPointF(x - dir * width, y + half);
    p.drawPolyline(chevron);
}

QStringList wrapped(const QString& said, const QFontMetrics& metrics, int width) {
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
    return lines;
}

}

void paint_words(QPainter& painter, const Layout& layout, const Palette& palette, const QFont& font,
                 const view::Label& label, int foot_width) {
    painter.save();
    QFont small = sized_font(font, layout.small_pixels);
    QFont bold(font);
    bold.setPixelSize(layout.headline_pixels);
    bold.setWeight(QFont::DemiBold);
    int width = layout.width - 2 * layout.padding;
    painter.setFont(bold);
    painter.setPen(palette.loud);
    QString headline = QString::fromStdString(label.headline);
    painter.drawText(QRectF(layout.padding, layout.headline_top, width, layout.headline_height), Qt::AlignVCenter,
                     QFontMetrics(bold).elidedText(headline, Qt::ElideRight, width));
    painter.setFont(small);
    painter.setPen(palette.soft);
    QFontMetrics metrics(small);
    QString said = QString::fromStdString(label.said).simplified();
    if (layout.said_lines == 1) {
        painter.drawText(QRectF(layout.padding, layout.said_top, width, layout.line_height), Qt::AlignVCenter,
                         metrics.elidedText(said, Qt::ElideRight, width));
    } else if (layout.said_lines >= 2) {
        QStringList lines = wrapped(said, metrics, width);
        for (int i = 0; i < lines.size(); ++i) {
            painter.drawText(
                QRectF(layout.padding, layout.said_top + i * layout.line_height, width, layout.line_height),
                Qt::AlignVCenter, metrics.elidedText(lines[i], Qt::ElideRight, width));
        }
    }
    painter.setPen(palette.faint);
    int footer = std::max(0, foot_width);
    if (!layout.short_foot) {
        painter.drawText(QRectF(layout.padding, layout.foot_top, footer, layout.line_height), Qt::AlignVCenter,
                         metrics.elidedText(QString::fromStdString(label.foot), Qt::ElideRight, footer));
    } else if (!label.name.empty()) {
        QString sep = QString::fromUtf8(" \xC2\xB7 ");
        QString suffix = sep + QString::fromStdString(label.time);
        int name_width = std::max(0, footer - metrics.horizontalAdvance(suffix));
        QString name = QString::fromStdString(label.name);
        painter.drawText(QRectF(layout.padding, layout.foot_top, footer, layout.line_height), Qt::AlignVCenter,
                         metrics.elidedText(name, Qt::ElideRight, name_width) + suffix);
    }
    painter.restore();
}

void paint_dots(QPainter& painter, const Layout& layout, const Palette& palette, const QFont& font,
                const std::vector<view::PageDot>& dots, double time) {
    if (dots.size() <= 1)
        return;
    painter.save();
    if (dots.size() > layout.max_dots) {
        std::size_t current = 0;
        for (std::size_t i = 0; i < dots.size(); ++i) {
            if (dots[i].current) {
                current = i;
                break;
            }
        }
        QFont small = sized_font(font, layout.small_pixels);
        painter.setFont(small);
        painter.setPen(palette.loud);
        QString counter = QString("%1 / %2").arg(current + 1).arg(dots.size());
        painter.drawText(QRectF(layout.padding, layout.foot_top, layout.width - 2 * layout.padding, layout.line_height),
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
        painter.drawEllipse(dot_rect(layout, i, dots.size()).center(), diameter / 2, diameter / 2);
    }
    painter.restore();
}

int foot_width(const Layout& layout, std::size_t pages) {
    int total = layout.width - 2 * layout.padding;
    if (pages <= 1)
        return total;
    int reserved = 0;
    if (pages <= layout.max_dots) {
        reserved = static_cast<int>((pages - 1) * 12 + 8);
    } else {
        QFont font;
        font.setPixelSize(layout.small_pixels);
        QString text = QString::number(pages) + " / " + QString::number(pages);
        reserved = QFontMetrics(font).horizontalAdvance(text);
    }
    return total - reserved - 10;
}

void round_corners(QPainter& painter, const Layout& layout) {
    QRectF card(0, 0, layout.width, layout.height);
    QPainterPath square;
    square.addRect(card);
    QPainterPath rounded;
    rounded.addRoundedRect(card, layout.corner, layout.corner);
    QPainterPath outside = square.subtracted(rounded);
    painter.save();
    painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    painter.fillPath(outside, Qt::black);
    painter.restore();
}

void paint_controls(QPainter& painter, const Layout& layout, bool hovered, std::size_t current, std::size_t count) {
    painter.save();
    if (hovered && current > 0)
        arrow(painter, layout, layout.arrow_inset, false);
    if (hovered && current + 1 < count)
        arrow(painter, layout, layout.width - layout.arrow_inset, true);
    if (layout.buttons_on_hover && !hovered) {
        painter.restore();
        return;
    }
    painter.setOpacity(hovered ? 1 : kRestingControls);
    painter.setPen(Qt::NoPen);
    painter.setBrush(kControlBg);
    double close_x = layout.width - layout.close_inset;
    double minimize_x = layout.width - layout.minimize_inset;
    double button_y = layout.button_y;
    double radius = layout.button_radius;
    double arm = radius * 7.0 / 20.0;
    painter.drawEllipse(QPointF(close_x, button_y), radius, radius);
    painter.setPen(pen(kWhite, 1.6));
    painter.drawLine(QPointF(close_x - arm, button_y - arm), QPointF(close_x + arm, button_y + arm));
    painter.drawLine(QPointF(close_x + arm, button_y - arm), QPointF(close_x - arm, button_y + arm));
    painter.setPen(Qt::NoPen);
    painter.setBrush(kControlBg);
    painter.drawEllipse(QPointF(minimize_x, button_y), radius, radius);
    painter.setPen(pen(kWhite, 1.6));
    painter.drawLine(QPointF(minimize_x - arm, button_y), QPointF(minimize_x + arm, button_y));
    painter.restore();
}

}
