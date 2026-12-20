#pragma once
#include "view/labels.hpp"
#include "view/pages.hpp"
#include "window/layout.hpp"

#include <QFont>
#include <QPainter>
#include <cstddef>
#include <vector>

namespace pets::window {

struct Palette;

void paint_words(QPainter& painter, const Layout& layout, const Palette& palette, const QFont& font,
                 const view::Label& label, int foot_width);
void paint_dots(QPainter& painter, const Layout& layout, const Palette& palette, const QFont& font,
                const std::vector<view::PageDot>& dots, double time);
int foot_width(const Layout& layout, std::size_t pages);
void round_corners(QPainter& painter, const Layout& layout);
void paint_controls(QPainter& painter, const Layout& layout, bool hovered, std::size_t current, std::size_t count);

}
