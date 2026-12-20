#include "scene/scene.hpp"
#include "view/labels.hpp"
#include "view/pages.hpp"
#include "window/card_painter.hpp"
#include "window/layout.hpp"
#include "window/scene_painter.hpp"
#include "window/screenshots.hpp"
#include "window/stage.hpp"

#include <QColor>
#include <QDir>
#include <QFont>
#include <QImage>
#include <QPainter>
#include <QPen>
#include <QRectF>
#include <QString>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pets::window {
namespace {

constexpr double kLabelTime = 27;
constexpr double kDrawTime = 2.0;

Session make_session(const std::string& id, const std::string& project, const std::string& step,
                     const std::string& said, const std::string& model, const std::string& state,
                     const std::string& mood, int steps, double ended, const std::vector<Helper>& helpers = {}) {
    Session session;
    session.id = id;
    session.project = project;
    session.step = step;
    session.said = said;
    session.model = model;
    session.state = state;
    session.mood = mood;
    session.steps = steps;
    session.started = 12;
    session.ended = ended;
    session.helpers = helpers;
    return session;
}

Helper helper(const std::string& id, const std::string& model, const std::string& mood) {
    Helper item;
    item.id = id;
    item.model = model;
    item.mood = mood;
    return item;
}

void run_for(Stage& stage, double seconds, double start = 0) {
    double now = start;
    int count = static_cast<int>(std::lround(seconds / .05));
    for (int i = 0; i < count; ++i) {
        now += .05;
        stage.step(.05, now);
    }
}

void draw_card(QPainter& painter, int percent, scene::Kind kind, const Stage& stage,
               const std::vector<Session>& sessions, const std::string& current, const std::vector<view::PageDot>& dots,
               bool hovered, double now, double time, double label_time) {
    Palette palette = palette_for(kind);
    std::size_t current_index = 0;
    const Session* current_session = nullptr;
    for (std::size_t i = 0; i < sessions.size(); ++i) {
        if (sessions[i].id == current) {
            current_index = i;
            current_session = &sessions[i];
            break;
        }
    }
    if (!current_session && !sessions.empty()) {
        current_session = &sessions.front();
    }
    view::Label label =
        current_session ? view::page_label(*current_session, sessions, label_time) : view::sleeping_label();
    QFont font;
    const Layout& layout = layout_for(percent);
    painter.fillRect(QRectF(0, 0, layout.width, layout.height), palette.card);
    painter.save();
    painter.setClipRect(QRectF(0, 0, layout.width, layout.scene_height), Qt::IntersectClip);
    painter.save();
    painter.scale(layout.scene_scale, layout.scene_scale);
    paint_backdrop(painter, kind);
    bool sleeping = stage.asleep() || stage.current().main().mood() == scene::Mood::Sleep;
    paint_surroundings(painter, kind, sleeping ? time * .4 : time);
    if (stage.sliding(now)) {
        double progress = stage.progress(now);
        int direction = stage.direction();
        const scene::Scene* out = stage.outgoing(now);
        if (out) {
            painter.save();
            painter.translate(-direction * scene::kWidth * progress, 0);
            paint_scene(painter, *out, time);
            painter.restore();
        }
        painter.save();
        painter.translate(direction * scene::kWidth * (1 - progress), 0);
        paint_scene(painter, stage.current(), time);
        painter.restore();
    } else {
        paint_scene(painter, stage.current(), time);
    }
    painter.restore();
    paint_controls(painter, layout, hovered, current_index, sessions.size());
    painter.restore();
    paint_words(painter, layout, palette, font, label, foot_width(layout, sessions.size()));
    paint_dots(painter, layout, palette, font, dots, time);
    round_corners(painter, layout);
}

QImage render_image(scene::Kind kind, const Stage& stage, const std::vector<Session>& sessions,
                    const std::string& current, const std::vector<view::PageDot>& dots, bool hovered, double now,
                    double time, double label_time = kLabelTime, int percent = 100) {
    const Layout& layout = layout_for(percent);
    QImage image(layout.width * 2, layout.height * 2, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(2.0);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    draw_card(painter, percent, kind, stage, sessions, current, dots, hovered, now, time, label_time);
    painter.end();
    return image;
}

QImage animated_shot(scene::Kind kind, const std::vector<Session>& sessions, const std::string& current, double seconds,
                     const std::vector<view::PageDot>& dots = {}, bool hovered = false, double time = kDrawTime,
                     int percent = 100) {
    Stage stage(kind, 7);
    stage.sync(sessions, current, std::nullopt, 0);
    run_for(stage, seconds);
    return render_image(kind, stage, sessions, current, dots, hovered, seconds, time, kLabelTime, percent);
}

QImage sleeping_shot(scene::Kind kind, int percent = 100) {
    Stage stage(kind, 7);
    double now = 0;
    for (int i = 0; i < 30; ++i) {
        now += .1;
        stage.step(.1, now);
    }
    return render_image(kind, stage, {}, "", {}, false, now, 1.5, kLabelTime, percent);
}

std::vector<view::PageDot> working_dots(std::size_t count, std::size_t current) {
    std::vector<view::PageDot> dots(count);
    for (std::size_t i = 0; i < count; ++i) {
        dots[i].state = view::Dot::Working;
        dots[i].current = i == current;
    }
    return dots;
}

std::vector<Session> whale_work_sessions() {
    std::vector<Helper> helpers = {helper("h1", "sonnet", "work"), helper("h2", "haiku", "read"),
                                   helper("h3", "opus", "think")};
    return {make_session("work", "crawler", "Building the window", "Writing the drawing code and fixing the borders.",
                         "opus", "working", "work", 14, 0, helpers)};
}

std::vector<Session> crab_work_sessions() {
    std::vector<Helper> helpers = {helper("h1", "sonnet", "work"), helper("h2", "haiku", "read"),
                                   helper("h3", "opus", "think")};
    return {make_session("work", "website", "Building the card", "Checking each dot and arrow.", "opus", "working",
                         "work", 14, 0, helpers)};
}

std::vector<Session> crab_long_sessions() {
    std::vector<Helper> helpers = {helper("h1", "sonnet", "work"), helper("h2", "haiku", "read")};
    std::string project = "A very long project name for the crab window";
    std::string title = "A long session title that should be shown after the project";
    std::string step = "Writing a very long step description that must be elided at the end";
    std::string said =
        "This is a deliberately long sentence for the spoken line so that it wraps onto a second line and then "
        "continues far enough to test that the extra words are elided without clipping anything.";
    std::vector<Session> sessions = {
        make_session("long", project, step, said, "opus", "working", "work", 123, 0, helpers),
        make_session("other", project, "Another step", "Another said line.", "sonnet", "working", "read", 8, 0)};
    sessions[0].title = title;
    return sessions;
}

std::vector<Session> crab_failed_sessions() {
    return {make_session("failed", "website", "Draw the card", "The draw stopped before the last card.", "opus",
                         "failed", "sad", 11, 19)};
}

QImage crab_dots_shot(int percent) {
    std::vector<Session> sessions = {
        make_session("one", "one", "First page", "A working page.", "", "working", "think", 2, 0),
        make_session("two", "two", "Second page", "A waiting page.", "", "waiting", "wait", 3, 0),
        make_session("three", "three", "Third page", "A finished page.", "opus", "done", "happy", 4, 18),
        make_session("four", "four", "Fourth page", "A failed page.", "", "failed", "sad", 5, 18),
        make_session("five", "five", "Fifth page", "A stopped page.", "", "stopped", "wait", 6, 18)};
    std::vector<view::PageDot> dots = {{view::Dot::Working, false, false},
                                       {view::Dot::Waiting, false, true},
                                       {view::Dot::Done, true, false},
                                       {view::Dot::Failed, false, false},
                                       {view::Dot::Stopped, false, false}};
    Stage stage(scene::Kind::Crab, 7);
    stage.sync(sessions, "three", std::nullopt, 0);
    run_for(stage, .8);
    return render_image(scene::Kind::Crab, stage, sessions, "three", dots, true, .8, 1.2, kLabelTime, percent);
}

}

int write_screenshots(const QString& folder) {
    if (folder.isEmpty())
        return 1;
    QDir dir;
    if (!dir.mkpath(folder))
        return 1;
    dir.setPath(folder);

    struct Named {
        QString name;
        QImage image;
    };
    std::vector<Named> images;
    auto add = [&](const QString& name, QImage image) { images.push_back({name, std::move(image)}); };

    add("whale_work", animated_shot(scene::Kind::Whale, whale_work_sessions(), "work", 1.5));
    add("crab_work", animated_shot(scene::Kind::Crab, crab_work_sessions(), "work", 1.5));
    {
        std::vector<Session> sessions = {make_session("hat", "website", "Thinking about hats",
                                                      "The wizard hat is the Fable mark.", "fable", "working", "think",
                                                      6, 0)};
        add("crab_marks_fable", animated_shot(scene::Kind::Crab, sessions, "hat", .8));
    }
    {
        std::vector<Session> sessions = {make_session("read", "notes", "Reading a map",
                                                      "Looking through the notes for the next step.", "deepseek",
                                                      "working", "read", 8, 0)};
        add("whale_read", animated_shot(scene::Kind::Whale, sessions, "read", .8));
    }
    {
        std::vector<Session> sessions = {make_session("read", "website", "Reading a map",
                                                      "Looking through the page for details.", "sonnet", "working",
                                                      "read", 8, 0)};
        add("crab_read", animated_shot(scene::Kind::Crab, sessions, "read", .8));
    }
    {
        std::vector<Session> sessions = {
            make_session("wait", "website", "Waiting for you", "Ready when you are.", "opus", "waiting", "wait", 9, 0)};
        add("crab_waiting", animated_shot(scene::Kind::Crab, sessions, "wait", .8));
    }
    {
        std::vector<Session> sessions = {make_session(
            "done", "crawler", "Build the card", "All the pieces are in place.", "deepseek", "done", "happy", 18, 20)};
        add("whale_done", animated_shot(scene::Kind::Whale, sessions, "done", 1.2));
    }
    {
        std::vector<Session> sessions = {make_session("done", "website", "Draw the card", "Every card is in place.",
                                                      "opus", "done", "happy", 18, 20)};
        add("crab_done", animated_shot(scene::Kind::Crab, sessions, "done", 1.2));
    }
    {
        std::vector<Session> sessions = {make_session("failed", "crawler", "Build the card",
                                                      "The build stopped before the last step.", "deepseek", "failed",
                                                      "sad", 11, 19)};
        add("whale_failed", animated_shot(scene::Kind::Whale, sessions, "failed", .8));
    }
    add("crab_failed", animated_shot(scene::Kind::Crab, crab_failed_sessions(), "failed", .8));
    add("whale_sleep", sleeping_shot(scene::Kind::Whale));
    add("crab_sleep", sleeping_shot(scene::Kind::Crab));
    add("crab_dots", crab_dots_shot(100));
    {
        std::vector<Session> sessions;
        for (int i = 0; i < 9; ++i) {
            std::string id = "p" + std::to_string(i + 1);
            std::string project = "page " + std::to_string(i + 1);
            sessions.push_back(make_session(id, project, "A page of nine", "One of nine pages is showing.",
                                            i == 2 ? "sonnet" : "", i == 8 ? "done" : "working",
                                            i == 8 ? "happy" : "work", i + 1, i == 8 ? 19 : 0));
        }
        Stage stage(scene::Kind::Crab, 7);
        stage.sync(sessions, sessions[2].id, std::nullopt, 0);
        run_for(stage, .8);
        add("crab_nine_pages",
            render_image(scene::Kind::Crab, stage, sessions, sessions[2].id, working_dots(9, 2), false, .8, kDrawTime));
    }
    {
        std::vector<Session> sessions = {
            make_session("a", "website", "Build the card", "Sliding to the next page.", "opus", "working", "work", 5,
                         0),
            make_session("b", "api", "Read the map", "The new page slides in.", "sonnet", "working", "read", 7, 0)};
        Stage stage(scene::Kind::Whale, 7);
        stage.sync(sessions, "a", std::nullopt, 0);
        run_for(stage, 1.2);
        stage.sync(sessions, "b", view::Move{"a", "b", 1}, 1.2);
        add("whale_slide",
            render_image(scene::Kind::Whale, stage, sessions, "b", working_dots(2, 1), false, 1.33, 2.1));
    }
    add("crab_long_text", animated_shot(scene::Kind::Crab, crab_long_sessions(), "long", 1.0, working_dots(2, 0)));
    {
        std::vector<Helper> helpers = {helper("h1", "opus", "work"),   helper("h2", "sonnet", "read"),
                                       helper("h3", "haiku", "think"), helper("h4", "fable", "wait"),
                                       helper("h5", "sonnet", "work"), helper("h6", "haiku", "read")};
        std::vector<Session> sessions = {make_session("six", "website", "Watching six helpers",
                                                      "All six helpers are out on the sand.", "opus", "working", "work",
                                                      21, 0, helpers)};
        add("crab_six_babies", animated_shot(scene::Kind::Crab, sessions, "six", 2.0));
    }
    for (int percent : {75, 50}) {
        QString suffix = "_" + QString::number(percent);
        add("crab_work" + suffix,
            animated_shot(scene::Kind::Crab, crab_work_sessions(), "work", 1.5, {}, false, kDrawTime, percent));
        add("whale_work" + suffix,
            animated_shot(scene::Kind::Whale, whale_work_sessions(), "work", 1.5, {}, false, kDrawTime, percent));
        add("crab_long_text" + suffix, animated_shot(scene::Kind::Crab, crab_long_sessions(), "long", 1.0,
                                                     working_dots(2, 0), false, kDrawTime, percent));
        add("crab_sleep" + suffix, sleeping_shot(scene::Kind::Crab, percent));
        add("crab_dots" + suffix, crab_dots_shot(percent));
        add("crab_failed" + suffix,
            animated_shot(scene::Kind::Crab, crab_failed_sessions(), "failed", .8, {}, false, kDrawTime, percent));
    }

    bool ok = true;
    for (const Named& item : images) {
        QString path = dir.filePath(item.name + ".png");
        if (!item.image.save(path, "PNG"))
            ok = false;
    }

    constexpr int columns = 4;
    constexpr int cell_width = 340;
    constexpr int cell_height = 300;
    const Layout& slot = layout_for(100);
    int rows = static_cast<int>((images.size() + columns - 1) / columns);
    QImage sheet(cell_width * columns * 2, cell_height * rows * 2, QImage::Format_ARGB32_Premultiplied);
    sheet.setDevicePixelRatio(2.0);
    sheet.fill(QColor("#eceef5"));
    QPainter painter(&sheet);
    painter.setRenderHint(QPainter::Antialiasing);
    QFont caption;
    caption.setPixelSize(12);
    painter.setFont(caption);
    for (std::size_t i = 0; i < images.size(); ++i) {
        int col = static_cast<int>(i % columns);
        int row = static_cast<int>(i / columns);
        double picture_width = images[i].image.width() / images[i].image.devicePixelRatio();
        double picture_height = images[i].image.height() / images[i].image.devicePixelRatio();
        double cell_x = col * cell_width;
        double cell_y = row * cell_height;
        double x = cell_x + (cell_width - picture_width) / 2.0;
        double y = cell_y + 10 + (slot.height - picture_height) / 2.0;
        painter.drawImage(QRectF(x, y, picture_width, picture_height), images[i].image);
        painter.setPen(QColor("#1a1a1a"));
        painter.drawText(QRectF(cell_x, cell_y + 10 + slot.height + 4, cell_width, 22),
                         static_cast<int>(Qt::AlignHCenter | Qt::AlignVCenter), images[i].name);
    }
    painter.end();
    if (!sheet.save(dir.filePath("sheet.png"), "PNG"))
        ok = false;
    return ok ? 0 : 1;
}

}
