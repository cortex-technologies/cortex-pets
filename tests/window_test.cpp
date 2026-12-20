#include "scene/scene.hpp"
#include "window/layout.hpp"
#include "window/pet_window.hpp"
#include "window/position_store.hpp"
#include "window/scene_painter.hpp"
#include "window/stage.hpp"

#include "core/paths.hpp"

#include <QApplication>
#include <QImage>
#include <QPixmap>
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
    const Layout& layout = layout_for(100);
    check(hit_test(layout, {301, 19}, 0, 1).zone == Zone::Close, "close button");
    check(hit_test(layout, {277, 19}, 0, 1).zone == Zone::Minimize, "minimize button");
    check(hit_test(layout, {301, 19}, 0, 1).zone != Zone::Minimize, "close not minimize");

    check(hit_test(layout, {17, 84}, 0, 1).zone == Zone::None, "no previous on first page");
    check(hit_test(layout, {303, 84}, 0, 1).zone == Zone::None, "no next on one page");

    check(hit_test(layout, {17, 84}, 1, 2).zone == Zone::Previous, "previous exists");
    check(hit_test(layout, {303, 84}, 0, 2).zone == Zone::Next, "next exists");
    check(hit_test(layout, {17, 84}, 1, 2).zone != Zone::Next, "previous not next");
    check(hit_test(layout, {303, 84}, 1, 2).zone == Zone::None, "no next on last page");

    for (std::size_t count : {std::size_t{2}, std::size_t{6}}) {
        for (std::size_t i = 0; i < count; ++i) {
            QPointF center = dot_rect(layout, i, count).center();
            Hit hit = hit_test(layout, center, 0, count);
            check(hit.zone == Zone::Dot && hit.dot == i, "dot hit");
        }
    }
    check(hit_test(layout, dot_rect(layout, 0, 2).center(), 0, 1).zone == Zone::None, "one page no dots");
    check(hit_test(layout, dot_rect(layout, 0, 7).center(), 0, 7).zone == Zone::None, "seven pages no dots");
    check(hit_test(layout, dot_rect(layout, 6, 6).center() + QPointF{0, 11}, 0, 6).zone == Zone::None,
          "dot box height");
    check(dot_rect(layout, 1, 1).isNull(), "out of range dot rect");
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
        const scene::Scene* scene = &stage.current();
        double x = scene->main().at().x;
        double y = scene->main().at().y;
        stage.sync({}, "", std::nullopt, 1);
        check(stage.asleep(), "no pages sleeps");
        check(&stage.current() == scene, "last scene becomes sleeping scene");
        check(stage.current().main().mood() == scene::Mood::Sleep, "sleeping mood");
        check(near(stage.current().main().at().x, x) && near(stage.current().main().at().y, y), "sleep keeps position");
        check(!stage.sliding(1), "sleep no slide");
        check(stage.outgoing(1) == nullptr, "sleep no outgoing");
        Session b = session("b");
        stage.sync({a, b}, "b", std::nullopt, 1.1);
        check(!stage.asleep(), "page wakes");
        check(&stage.current() == scene, "sleeping scene becomes current page");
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

    std::filesystem::path home =
        std::filesystem::temp_directory_path() / ("pets-window-test-" + std::to_string(::getpid()));
    std::filesystem::remove_all(home);
    std::filesystem::create_directories(home);
    setenv("XDG_STATE_HOME", home.c_str(), 1);
    check(!load_position("claude").has_value(), "missing position");
    check(save_position("claude", QPoint(123, 45), 100), "save position");
    auto loaded = load_position("claude");
    check(loaded.has_value() && loaded->at == QPoint(123, 45) && loaded->percent == 100, "load position");
    std::filesystem::create_directories(pets::state_file().parent_path());
    {
        std::ofstream broken(pets::state_file().parent_path() / "cmd.pos");
        broken << "not a position";
    }
    check(!load_position("cmd").has_value(), "broken position");
    {
        std::ofstream extra(pets::state_file().parent_path() / "extra.pos");
        extra << "1 2 3";
    }
    check(!load_position("extra").has_value(), "extra tokens");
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

QImage words_of(PetWindow& window) {
    const Layout& layout = layout_for(100);
    QRect words(layout.padding, layout.scene_height, 200, 60);
    return window.grab(words).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

void wheel(PetWindow& window, int pixels_x, bool inverted) {
    QWheelEvent event(QPointF(100, 100), QPointF(100, 100), QPoint(pixels_x, 0), QPoint(), Qt::NoButton, Qt::NoModifier,
                      Qt::ScrollUpdate, inverted);
    QApplication::sendEvent(&window, &event);
}

void test_inverted_wheel() {
    for (bool inverted : {false, true}) {
        for (int direction : {-1, 1}) {
            PetWindow window(scene::Kind::Crab, true);
            window.set_sessions(two_pages(), 10);
            window.show();
            QImage before = words_of(window);
            wheel(window, direction * 80, inverted);
            bool changed = words_of(window) != before;
            check(changed == (direction > 0), inverted ? "inverted wheel" : "plain wheel");
        }
    }
}

bool same_color(QColor a, QColor b) {
    return std::abs(a.red() - b.red()) <= 3 && std::abs(a.green() - b.green()) <= 3 &&
           std::abs(a.blue() - b.blue()) <= 3;
}

void test_proportions() {
    const Layout& layout = layout_for(100);
    for (scene::Kind kind : {scene::Kind::Crab, scene::Kind::Whale}) {
        PetWindow window(kind, true);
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
                for (int x = static_cast<int>(20 * scale); x < static_cast<int>((layout.width - 20) * scale); ++x) {
                    if (!same_color(image.pixelColor(x, y), card))
                        return true;
                }
            }
            return false;
        };
        check(image.height() == qRound(layout.height * scale), "window height follows the scale");
        check(!same_color(color_at(120, layout.scene_height - 2), card), "scene reaches its full height");
        check(same_color(color_at(120, layout.scene_height + 2), card), "card starts below the scene");
        check(has_text(layout.headline_top, layout.headline_top + layout.headline_height), "headline is in its row");
        check(!has_text(layout.scene_height + 1, layout.headline_top), "space above the headline");
        check(has_text(layout.said_top, layout.said_top + layout.line_height), "message is in its row");
        check(has_text(layout.foot_top, layout.foot_top + layout.line_height), "footer is in its row");
        check(!has_text(layout.foot_top + layout.line_height, layout.height - 1), "space below the footer");
    }
}

void test_corners() {
    for (scene::Kind kind : {scene::Kind::Crab, scene::Kind::Whale}) {
        PetWindow window(kind, true);
        window.set_sessions(two_pages(), 10);
        window.show();
        QImage image = window.grab().toImage().convertToFormat(QImage::Format_ARGB32);
        int width = image.width();
        int height = image.height();
        int soft[4] = {0, 0, 0, 0};
        for (int y = 0; y < 18; ++y) {
            for (int x = 0; x < 18; ++x) {
                QPoint corners[4] = {{x, y}, {width - 1 - x, y}, {x, height - 1 - y}, {width - 1 - x, height - 1 - y}};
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

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    test_hit_test();
    test_stage();
    test_positions();
    test_inverted_wheel();
    test_proportions();
    test_corners();
    if (failures)
        return 1;
    return 0;
}
