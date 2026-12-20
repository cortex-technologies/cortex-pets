#include "scene/scene.hpp"
#include "window/layout.hpp"
#include "window/pet_window.hpp"
#include "window/position_store.hpp"
#include "window/scene_painter.hpp"
#include "window/stage.hpp"

#include "core/files.hpp"
#include "core/paths.hpp"

#include <QApplication>
#include <QEnterEvent>
#include <QGuiApplication>
#include <QImage>
#include <QMouseEvent>
#include <QPixmap>
#include <QScreen>
#include <QWheelEvent>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

#include <unistd.h>

using namespace pets::window;
using pets::Session;
namespace scene = pets::scene;
namespace view = pets::view;

namespace {

int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "check failed: " << message << "\n";
        ++failures;
    }
}

bool near(double a, double b, double epsilon = 1e-9) {
    return std::abs(a - b) <= epsilon;
}

Session session(const std::string& id, const std::string& state = "working", const std::string& mood = "think",
                const std::string& model = "") {
    Session s;
    s.id = id;
    s.state = state;
    s.mood = mood;
    s.model = model;
    return s;
}

void test_hit_test() {
    for (int percent : {100, 75, 50}) {
        const Layout& layout = layout_for(percent);
        QPointF close(layout.width - layout.close_inset, layout.button_y);
        QPointF minimize(layout.width - layout.minimize_inset, layout.button_y);
        QPointF previous(layout.arrow_inset, layout.arrow_y);
        QPointF next(layout.width - layout.arrow_inset, layout.arrow_y);
        check(hit_test(layout, close, 0, 1).zone == Zone::Close, "close button");
        check(hit_test(layout, minimize, 0, 1).zone == Zone::Minimize, "minimize button");
        check(hit_test(layout, close, 0, 1).zone != Zone::Minimize, "close not minimize");
        check(hit_test(layout, minimize, 0, 1).zone != Zone::Close, "minimize not close");

        check(hit_test(layout, previous, 0, 1).zone == Zone::None, "no previous on first page");
        check(hit_test(layout, next, 0, 1).zone == Zone::None, "no next on one page");
        check(hit_test(layout, previous, 1, 2).zone == Zone::Previous, "previous exists");
        check(hit_test(layout, next, 0, 2).zone == Zone::Next, "next exists");
        check(hit_test(layout, previous, 1, 2).zone != Zone::Next, "previous not next");
        check(hit_test(layout, next, 0, 2).zone != Zone::Previous, "next not previous");
        check(hit_test(layout, next, 1, 2).zone == Zone::None, "no next on last page");

        for (std::size_t count : {std::size_t{2}, layout.max_dots}) {
            for (std::size_t i = 0; i < count; ++i) {
                QPointF center = dot_rect(layout, i, count).center();
                Hit hit = hit_test(layout, center, 0, count);
                check(hit.zone == Zone::Dot && hit.dot == i, "dot hit");
            }
        }
        check(hit_test(layout, dot_rect(layout, 0, 2).center(), 0, 1).zone == Zone::None, "one page no dots");
        check(hit_test(layout, dot_rect(layout, 0, layout.max_dots + 1).center(), 0, layout.max_dots + 1).zone ==
                  Zone::None,
              "too many pages no dots");
        check(hit_test(layout, dot_rect(layout, layout.max_dots - 1, layout.max_dots).center() + QPointF{0, 11}, 0,
                       layout.max_dots)
                      .zone == Zone::None,
              "dot box height");
        check(dot_rect(layout, 1, 1).isNull(), "out of range dot rect");
    }
}

void test_stage() {
    {
        Stage stage(scene::Kind::Whale, 7);
        check(stage.asleep(), "stage starts asleep");
        check(stage.current().main().mood() == scene::Mood::Sleep, "start scene sleeps");
        check(!stage.sliding(0), "start has no slide");
        check(stage.outgoing(0) == nullptr, "start has no outgoing");
    }
    {
        Stage stage(scene::Kind::Crab, 7);
        Session a = session("a", "working", "read", "claude-opus-4");
        a.helpers.push_back({"h1", "sonnet", "work"});
        a.helpers.push_back({"h2", "haiku", "read"});
        Session b = session("b", "working", "work");
        check(stage.asleep(), "start asleep");
        const scene::Scene* sleeping_scene = &stage.current();
        stage.sync({a, b}, "a", std::nullopt, 0);
        check(!stage.asleep(), "first page wakes");
        check(&stage.current() == sleeping_scene, "sleeping scene becomes current");
        check(stage.current().main().mood() == scene::Mood::Read, "working mood");
        check(stage.current().main().mark() == scene::Mark::Opus, "main mark");
        check(stage.current().main().flipping(), "wake flips");
        std::vector<const scene::Creature*> creatures = stage.current().by_depth();
        check(creatures.size() == 3, "helpers become babies");
        bool sonnet = false;
        bool haiku = false;
        for (const scene::Creature* creature : creatures) {
            if (creature->mark() == scene::Mark::Sonnet)
                sonnet = creature->mood() == scene::Mood::Work;
            if (creature->mark() == scene::Mark::Haiku)
                haiku = creature->mood() == scene::Mood::Read;
        }
        check(sonnet, "sonnet baby mark and mood");
        check(haiku, "haiku baby mark and mood");

        stage.step(.1, .1);
        double kept_x = stage.current().main().at().x;
        double kept_y = stage.current().main().at().y;
        stage.sync({b, a}, "b", std::nullopt, .2);
        check(stage.current().main().mood() == scene::Mood::Work, "switch scene mood");
        stage.step(.1, .3);
        stage.sync({b, a}, "a", std::nullopt, .4);
        check(near(stage.current().main().at().x, kept_x) && near(stage.current().main().at().y, kept_y),
              "scene kept while page exists");

        a.state = "waiting";
        stage.sync({a}, "a", std::nullopt, .5);
        check(stage.current().main().mood() == scene::Mood::Wait, "waiting mood");
        a.state = "done";
        stage.sync({a}, "a", std::nullopt, .6);
        check(stage.current().main().mood() == scene::Mood::Happy, "done mood");
        a.state = "failed";
        stage.sync({a}, "a", std::nullopt, .7);
        check(stage.current().main().mood() == scene::Mood::Sad, "failed mood");
        a.state = "stopped";
        stage.sync({a}, "a", std::nullopt, .8);
        check(stage.current().main().mood() == scene::Mood::Wait, "stopped mood");
    }
    {
        Stage stage(scene::Kind::Whale, 7);
        Session a = session("a");
        Session b = session("b");
        Session c = session("c");
        stage.sync({a, b, c}, "a", std::nullopt, 0);
        const scene::Scene* a_scene = &stage.current();
        stage.sync({a, b, c}, "b", view::Move{"a", "b", 1}, 0);
        check(stage.sliding(0), "slide starts");
        check(stage.direction() == 1, "slide direction");
        check(stage.outgoing(0) == a_scene, "old scene outgoing");
        check(near(stage.progress(0), 0), "progress start");
        check(near(stage.progress(.13), .875), "progress half");
        check(near(stage.progress(.26), 1), "progress end");
        check(stage.sliding(.13), "still sliding half");
        check(!stage.sliding(.26), "slide ends at 260 ms");
        check(stage.outgoing(.26) == nullptr, "outgoing gone at end");
        const scene::Scene* b_scene = &stage.current();
        stage.sync({a, b, c}, "c", view::Move{"b", "c", -1}, .1);
        check(stage.sliding(.1), "second move slides");
        check(stage.direction() == -1, "second direction");
        check(stage.outgoing(.1) == b_scene, "second slide from current page");
        check(near(stage.progress(.1), 0), "second slide restarts progress");
        stage.step(.05, .15);
        check(stage.outgoing(.15) == b_scene, "outgoing during second slide");
    }
    {
        Stage stage(scene::Kind::Crab, 7);
        Session a = session("a");
        Session b = session("b");
        stage.sync({a}, "a", std::nullopt, 0);
        const scene::Scene* a_scene = &stage.current();
        stage.sync({b}, "b", view::Move{"a", "b", 1}, .1);
        check(stage.outgoing(.1) == a_scene, "left page kept during slide");
        check(stage.outgoing(.23) == a_scene, "left page kept before end");
        check(stage.outgoing(.36) == nullptr, "left page gone after slide");
        stage.step(.05, .36);
        check(stage.outgoing(.36) == nullptr, "left page pruned");
    }
    {
        Stage stage(scene::Kind::Whale, 7);
        Session a = session("a", "working", "work", "opus");
        a.helpers.push_back({"h", "fk", ""});
        stage.sync({a}, "a", std::nullopt, 0);
        const scene::Scene* current = &stage.current();
        double x = current->main().at().x;
        double y = current->main().at().y;
        stage.sync({}, "", std::nullopt, 1);
        check(stage.asleep(), "no pages sleeps");
        check(&stage.current() == current, "last scene becomes sleeping scene");
        check(stage.current().main().mood() == scene::Mood::Sleep, "sleeping mood");
        check(near(stage.current().main().at().x, x) && near(stage.current().main().at().y, y), "sleep keeps position");
        check(!stage.sliding(1), "sleep no slide");
        check(stage.outgoing(1) == nullptr, "sleep no outgoing");
        Session b = session("b");
        stage.sync({a, b}, "b", std::nullopt, 1.1);
        check(!stage.asleep(), "page wakes");
        check(&stage.current() == current, "sleeping scene becomes current page");
        check(near(stage.current().main().at().x, x) && near(stage.current().main().at().y, y), "wake keeps position");
        check(!stage.sliding(1.1), "wake no slide");
        check(stage.outgoing(1.1) == nullptr, "wake no outgoing");
    }
    {
        Stage stage(scene::Kind::Crab, 7);
        for (int i = 0; i < 60; ++i) {
            stage.step(.12, i * .12);
        }
        check(stage.at_rest(), "empty stage comes to rest");
        Session a = session("a", "working", "work");
        a.helpers.push_back({"h", "", "think"});
        stage.sync({a}, "a", std::nullopt, 7.2);
        check(!stage.at_rest(), "awake not at rest");
        stage.poke(stage.current().main().at());
        stage.sync({}, "", std::nullopt, 7.3);
        check(stage.asleep(), "sleeps after page leaves");
        check(!stage.at_rest(), "leaving babies or flipping not at rest");
        bool rested = false;
        double now = 7.3;
        for (int i = 0; i < 300; ++i) {
            now += .12;
            stage.step(.12, now);
            if (stage.at_rest()) {
                rested = true;
                break;
            }
        }
        check(rested, "eventually at rest");
    }
}

void test_positions() {
    const Layout& layout = layout_for(100);
    QSize full(layout.width, layout.height);
    QList<QRect> half = {QRect(0, 0, layout.width / 2, layout.height)};
    check(mostly_visible(QRect(QPoint(0, 0), full), half), "exactly half visible");
    check(!mostly_visible(QRect(QPoint(0, 0), full), {QRect(0, 0, layout.width / 2 - 1, layout.height)}),
          "less than half visible");
    check(!mostly_visible(QRect(QPoint(0, 0), full), {QRect(1000, 1000, 1920, 1080)}), "off screen");
    check(!mostly_visible(QRect(QPoint(500, 500), full), {QRect(1000, 1000, 1920, 1080)}), "off screen far");
    check(mostly_visible(QRect(QPoint(0, 0), full), {QRect(0, 0, layout.width / 2, layout.height),
                                                     QRect(layout.width / 2, 0, layout.width / 2, layout.height)}),
          "two screens span");
    check(mostly_visible(QRect(QPoint(0, 0), full), {QRect(0, 0, layout.width, layout.height / 2)}),
          "exact half height");

    QRect available(0, 0, 1920, 1080);
    check(default_position(scene::Kind::Whale, available, full, layout.width, false) == QPoint(1575, 791),
          "whale default position");
    check(default_position(scene::Kind::Crab, available, full, layout.width, false) == QPoint(1239, 791),
          "crab default position");
    check(default_position(scene::Kind::Whale, available, full, layout.width, true) == QPoint(1575, 511),
          "demo default position");
    QSize small(layout_for(50).width, layout_for(50).height);
    QSize medium(layout_for(75).width, layout_for(75).height);
    check(default_position(scene::Kind::Whale, available, small, layout_for(50).width, false) == QPoint(1735, 923),
          "small whale default position");
    check(default_position(scene::Kind::Crab, available, full, layout_for(50).width, false) == QPoint(1399, 791),
          "large crab beside a small whale");
    check(default_position(scene::Kind::Whale, available, medium, layout_for(75).width, true) == QPoint(1655, 579),
          "demo medium whale default position");
    check(default_position(scene::Kind::Crab, available, small, layout_for(75).width, true) == QPoint(1479, 643),
          "demo small crab default position");

    QRect screen(0, 0, 1920, 1080);
    QSize standard(layout.width, layout.height);
    QRect top_left(QPoint(100, 100), standard);
    QRect top_right(QPoint(1400, 100), standard);
    QRect bottom_left(QPoint(100, 700), standard);
    QRect bottom_right(QPoint(1400, 700), standard);
    check(resized_position(top_left, small, screen) == QPoint(100, 100), "resize keeps top left");
    check(resized_position(top_right, small, screen) == QPoint(1560, 100), "resize keeps top right");
    check(resized_position(bottom_left, small, screen) == QPoint(100, 832), "resize keeps bottom left");
    check(resized_position(bottom_right, small, screen) == QPoint(1560, 832), "resize keeps bottom right");
    QRect centred(QPoint(960 - layout.width / 2, 540 - layout.height / 2), standard);
    check(resized_position(centred, small, screen) == centred.topLeft(), "centre equal keeps top left");
    for (QRect start : {top_left, top_right, bottom_left, bottom_right}) {
        QPoint shrunk = resized_position(start, small, screen);
        QPoint restored = resized_position(QRect(shrunk, small), standard, screen);
        check(restored == start.topLeft(), "100 to 50 and back");
    }

    std::filesystem::path home =
        std::filesystem::temp_directory_path() / ("pets-window-test-" + std::to_string(::getpid()));
    std::filesystem::remove_all(home);
    std::filesystem::create_directories(home);
    setenv("XDG_STATE_HOME", home.c_str(), 1);
    std::filesystem::path dir = pets::state_file().parent_path();
    std::filesystem::create_directories(dir);
    auto put = [&](const std::string& name, const std::string& text) {
        std::ofstream out(dir / (name + ".pos"));
        out << text;
    };
    check(!load_position("claude").has_value(), "missing position");
    check(save_position("claude", QPoint(123, 45), 75), "save position");
    auto loaded = load_position("claude");
    check(loaded.has_value() && loaded->at == QPoint(123, 45) && loaded->percent == 75, "load position");
    check(save_position("at100", QPoint(-5, 9), 100), "save position at 100");
    std::optional<std::string> content = pets::read_file(dir / "at100.pos");
    check(content && *content == "-5 9 100", "position file tokens");
    put("two", "10 20");
    auto two = load_position("two");
    check(two.has_value() && two->at == QPoint(10, 20) && two->percent == 100, "two tokens default to 100");
    put("three", "10 20 75");
    auto three = load_position("three");
    check(three.has_value() && three->at == QPoint(10, 20) && three->percent == 75, "three tokens load percent");
    put("four", "10 20 75 extra");
    check(!load_position("four").has_value(), "four tokens ignored");
    put("badpct", "10 20 60");
    check(!load_position("badpct").has_value(), "invalid percent ignored");
    put("badthird", "10 20 x");
    check(!load_position("badthird").has_value(), "non-integer percent ignored");
    put("badtext", "not a position");
    check(!load_position("badtext").has_value(), "broken position");

    QScreen* current_screen = QGuiApplication::primaryScreen();
    QRect screen_rect = current_screen ? current_screen->geometry() : QRect(0, 0, 1280, 720);
    QPoint saved_at(screen_rect.x() + screen_rect.width() / 2 - 50, screen_rect.y() + screen_rect.height() / 2 - 50);
    check(save_position("cmd", saved_at, 75), "save position at 75");
    PetWindow sized(scene::Kind::Whale, false, 50, layout_for(100).width);
    QRect saved_window(saved_at, QSize(layout_for(75).width, layout_for(75).height));
    QPoint expected = resized_position(saved_window, QSize(layout_for(50).width, layout_for(50).height), screen_rect);
    check(sized.pos() == expected, "created window resizes saved position");
    std::filesystem::remove_all(home);
}

std::vector<Session> two_pages() {
    std::vector<Session> sessions(2);
    sessions[0].id = "one";
    sessions[0].project = "first project";
    sessions[1].id = "two";
    sessions[1].project = "second project";
    for (Session& session : sessions) {
        session.state = "working";
        session.mood = "work";
        session.step = session.project;
        session.said = session.project;
    }
    return sessions;
}

QImage text_image(PetWindow& window, const Layout& layout) {
    QRect words(layout.padding, layout.scene_height, layout.width - 2 * layout.padding,
                layout.height - layout.scene_height);
    return window.grab(words).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

QImage headline_image(PetWindow& window, const Layout& layout) {
    QRect headline(layout.padding, layout.headline_top, layout.width - 2 * layout.padding, layout.headline_height);
    return window.grab(headline).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

QImage words_of(PetWindow& window) {
    return text_image(window, layout_for(100));
}

void wheel(PetWindow& window, int pixels_x, bool inverted) {
    QWheelEvent event(QPointF(100, 100), QPointF(100, 100), QPoint(pixels_x, 0), QPoint(), Qt::NoButton, Qt::NoModifier,
                      Qt::ScrollUpdate, inverted);
    QApplication::sendEvent(&window, &event);
}

void click(PetWindow& window, QPointF at) {
    QPointF global = window.mapToGlobal(at.toPoint());
    QMouseEvent press(QEvent::MouseButtonPress, at, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&window, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, at, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&window, &release);
}

void test_inverted_wheel() {
    for (bool inverted : {false, true}) {
        for (int direction : {-1, 1}) {
            PetWindow window(scene::Kind::Crab, true, 100, layout_for(100).width);
            window.set_sessions(two_pages(), 10);
            window.show();
            QImage before = words_of(window);
            wheel(window, direction * 80, inverted);
            bool changed = words_of(window) != before;
            check(changed == (direction > 0), inverted ? "inverted wheel" : "plain wheel");
        }
    }
}

void test_set_size() {
    const Layout& at100 = layout_for(100);
    const Layout& at50 = layout_for(50);
    PetWindow window(scene::Kind::Crab, true, 100, at100.width);
    window.set_sessions(two_pages(), 10);
    window.show();
    QImage first = headline_image(window, at100);
    wheel(window, 80, false);
    QImage second = headline_image(window, at100);
    check(second != first, "wheel reached the other page");
    window.set_size(50);
    check(window.width() == at50.width && window.height() == at50.height, "window resized to 50");
    QImage resized = headline_image(window, at50);
    click(window, QPointF(at50.arrow_inset, at50.arrow_y));
    QImage after_previous = headline_image(window, at50);
    check(after_previous == resized, "current page kept across resize");
    click(window, QPointF(at50.width - at50.arrow_inset, at50.arrow_y));
    QImage after_next = headline_image(window, at50);
    check(after_next != after_previous, "next works after resize");
    window.set_size(50);
    check(window.width() == at50.width, "same size does nothing");
    window.set_size(60);
    check(window.width() == at50.width, "invalid size does nothing");
    window.set_size(100);
    check(window.width() == at100.width && window.height() == at100.height, "window grows back to 100");
}

void test_hover_buttons() {
    const Layout& layout = layout_for(50);
    PetWindow window(scene::Kind::Crab, true, 50, layout_for(100).width);
    window.set_sessions(two_pages(), 10);
    window.show();
    QRect area(static_cast<int>(layout.width - layout.minimize_inset - layout.button_radius - 2),
               static_cast<int>(layout.button_y - layout.button_radius - 2),
               static_cast<int>(layout.minimize_inset - layout.close_inset + 2 * layout.button_radius + 4),
               static_cast<int>(2 * layout.button_radius + 4));
    QImage before = window.grab(area).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPointF center(layout.width - layout.close_inset, layout.button_y);
    QEnterEvent enter(center, center, window.mapToGlobal(center.toPoint()));
    QApplication::sendEvent(&window, &enter);
    QImage after = window.grab(area).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    check(before != after, "buttons appear on hover at 50");
}

void test_long_footer() {
    const Layout& at50 = layout_for(50);
    std::string long_name = "A very long project name that cannot fit at all";
    std::vector<Session> sessions(1);
    sessions[0].id = "long";
    sessions[0].project = long_name;
    sessions[0].state = "working";
    sessions[0].mood = "work";
    sessions[0].step = long_name;
    sessions[0].said = long_name;
    QRect footer(at50.padding, at50.foot_top, at50.width - 2 * at50.padding, at50.line_height);
    PetWindow first(scene::Kind::Crab, true, 50, layout_for(100).width);
    first.set_sessions(sessions, 10);
    first.show();
    QImage first_footer = first.grab(footer).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    PetWindow second(scene::Kind::Crab, true, 50, layout_for(100).width);
    second.set_sessions(sessions, 95);
    second.show();
    QImage second_footer = second.grab(footer).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    check(first_footer != second_footer, "time stays visible after a long project name");
}

bool same_color(QColor a, QColor b) {
    return std::abs(a.red() - b.red()) <= 3 && std::abs(a.green() - b.green()) <= 3 &&
           std::abs(a.blue() - b.blue()) <= 3;
}

void test_proportions() {
    for (int percent : {100, 75, 50}) {
        const Layout& layout = layout_for(percent);
        for (scene::Kind kind : {scene::Kind::Crab, scene::Kind::Whale}) {
            PetWindow window(kind, true, percent, layout_for(100).width);
            window.set_sessions(two_pages(), 10);
            window.show();
            QImage image = window.grab().toImage().convertToFormat(QImage::Format_ARGB32);
            double scale = image.devicePixelRatio();
            QColor card = palette_for(kind).card;
            auto color_at = [&](double x, double y) {
                return image.pixelColor(static_cast<int>(x * scale), static_cast<int>(y * scale));
            };
            auto has_text = [&](double top, double bottom) {
                for (int y = static_cast<int>(std::ceil(top * scale)); y < static_cast<int>(bottom * scale); ++y) {
                    for (int x = static_cast<int>(layout.padding * scale);
                         x < static_cast<int>((layout.width - layout.padding) * scale); ++x) {
                        if (!same_color(image.pixelColor(x, y), card))
                            return true;
                    }
                }
                return false;
            };
            check(image.width() == qRound(layout.width * scale), "window width follows the scale");
            check(image.height() == qRound(layout.height * scale), "window height follows the scale");
            check(!same_color(color_at(layout.width / 2, layout.scene_height - 2), card),
                  "scene reaches its full height");
            check(same_color(color_at(layout.width / 2, layout.scene_height + 2), card), "card starts below the scene");
            check(has_text(layout.headline_top, layout.headline_top + layout.headline_height),
                  "headline is in its row");
            check(!has_text(layout.scene_height + 1, layout.headline_top), "space above the headline");
            if (layout.said_lines == 0) {
                check(!has_text(layout.headline_top + layout.headline_height, layout.foot_top),
                      "rows between headline and footer are empty");
            } else {
                check(has_text(layout.said_top, layout.said_top + layout.line_height), "message is in its row");
            }
            check(!has_text(layout.said_top + layout.said_lines * layout.line_height, layout.foot_top),
                  "rows below the message are empty");
            check(has_text(layout.foot_top, layout.foot_top + layout.line_height), "footer is in its row");
            check(!has_text(layout.foot_top + layout.line_height, layout.height - 1), "space below the footer");
        }
    }
}

void test_corners() {
    for (int percent : {100, 75, 50}) {
        const Layout& layout = layout_for(percent);
        for (scene::Kind kind : {scene::Kind::Crab, scene::Kind::Whale}) {
            PetWindow window(kind, true, percent, layout_for(100).width);
            window.set_sessions(two_pages(), 10);
            window.show();
            QImage image = window.grab().toImage().convertToFormat(QImage::Format_ARGB32);
            int width = image.width();
            int height = image.height();
            int span = static_cast<int>(std::ceil(layout.corner * image.devicePixelRatio()));
            int soft[4] = {0, 0, 0, 0};
            for (int y = 0; y < span; ++y) {
                for (int x = 0; x < span; ++x) {
                    QPoint corners[4] = {
                        {x, y}, {width - 1 - x, y}, {x, height - 1 - y}, {width - 1 - x, height - 1 - y}};
                    for (int i = 0; i < 4; ++i) {
                        int alpha = qAlpha(image.pixel(corners[i]));
                        if (alpha > 0 && alpha < 255)
                            ++soft[i];
                    }
                }
            }
            for (int count : soft) {
                check(count >= 12, "corner is smooth");
            }
            check(qAlpha(image.pixel(0, 0)) == 0, "corner is empty");
            check(qAlpha(image.pixel(width / 2, 0)) == 255, "top edge is solid");
            check(qAlpha(image.pixel(width / 2, height - 1)) == 255, "bottom edge is solid");
        }
    }
}

}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    test_hit_test();
    test_stage();
    test_positions();
    test_inverted_wheel();
    test_set_size();
    test_hover_buttons();
    test_long_footer();
    test_proportions();
    test_corners();
    if (failures)
        return 1;
    return 0;
}
