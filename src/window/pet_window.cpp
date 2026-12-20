#include "scene/scene.hpp"
#include "view/labels.hpp"
#include "view/pages.hpp"
#include "view/swipe.hpp"
#include "window/card_painter.hpp"
#include "window/layout.hpp"
#include "window/pet_window.hpp"
#include "window/position_store.hpp"
#include "window/scene_painter.hpp"
#include "window/stage.hpp"

#include <QColor>
#include <QEnterEvent>
#include <QGuiApplication>
#include <QHideEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPixmap>
#include <QPoint>
#include <QScreen>
#include <QShowEvent>
#include <QSize>
#include <QTimer>
#include <QWheelEvent>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace pets::window {
namespace {

constexpr int kAwakeInterval = 40;
constexpr double kSceneryInterval = .095;
constexpr int kSlideInterval = 16;
constexpr int kAsleepInterval = 125;

double monotonic_seconds() {
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point start = Clock::now();
    return std::chrono::duration<double>(Clock::now() - start).count();
}

double wall_seconds() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

bool same_dots(const std::vector<view::PageDot>& a, const std::vector<view::PageDot>& b) {
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].state != b[i].state || a[i].current != b[i].current || a[i].pulsing != b[i].pulsing)
            return false;
    }
    return true;
}

bool same_label(const view::Label& a, const view::Label& b) {
    return a.headline == b.headline && a.said == b.said && a.foot == b.foot;
}

}

struct PetWindow::Impl : QObject {
    PetWindow* owner;
    scene::Kind kind;
    bool demo;
    int percent = 100;
    int whale_width = 320;
    std::string pet;
    Stage stage;
    view::Pages pages;
    view::Swipe swipe;
    QTimer timer;
    bool locked = false;
    bool shown = false;
    bool paused = true;
    bool hovered = false;
    bool pressed = false;
    bool control_press = false;
    bool dragging = false;
    Hit press_hit;
    QPoint press_global;
    QPoint drag_offset;
    double animation_time = 0;
    double last_now = 0;
    double anchor_time = 0;
    double anchor_mono = 0;
    bool has_time = false;
    double last_tick_mono = 0;
    view::Label label = view::sleeping_label();
    std::vector<view::PageDot> dots;
    int foot = 292;
    bool last_any_pulse = false;
    QPixmap backdrop_cache;
    bool has_backdrop = false;
    QSize cached_backdrop_size;
    qreal cached_backdrop_dpr = 0;
    QPixmap scenery_cache;
    double scenery_time = 0;
    double scenery_phase = 0;
    QPixmap words_cache;
    bool has_words = false;
    QSize cached_words_size;
    qreal cached_words_dpr = 0;
    view::Label cached_words_label;
    int cached_words_foot = -1;

    Impl(PetWindow* widget, scene::Kind scene_kind, bool demo_mode, int size_percent, int whale_width_value)
        : QObject(widget),
          owner(widget),
          kind(scene_kind),
          demo(demo_mode),
          percent(size_percent),
          whale_width(whale_width_value),
          pet(scene_kind == scene::Kind::Crab ? "claude" : "cmd"),
          stage(scene_kind, std::random_device{}()) {
        anchor_time = 0;
        anchor_mono = monotonic_seconds();
        last_now = 0;
        timer.setTimerType(Qt::PreciseTimer);
        connect(&timer, &QTimer::timeout, this, [this] { tick(); });
        apply_initial_position();
        foot = foot_width(layout(), 0);
    }

    const Layout& layout() const {
        return layout_for(percent);
    }

    double current_now() const {
        if (!demo)
            return wall_seconds();
        double value = anchor_time + (monotonic_seconds() - anchor_mono);
        return std::max(value, last_now);
    }

    QScreen* screen_for_center(QPoint center) const {
        for (QScreen* screen : QGuiApplication::screens()) {
            if (screen->geometry().contains(center))
                return screen;
        }
        return QGuiApplication::primaryScreen();
    }

    void apply_initial_position() {
        QScreen* primary = QGuiApplication::primaryScreen();
        QRect available = primary ? primary->availableGeometry() : QRect(0, 0, 1280, 720);
        QList<QRect> screens;
        for (QScreen* screen : QGuiApplication::screens())
            screens.append(screen->geometry());
        const Layout& current = layout();
        if (!demo) {
            std::optional<SavedPosition> saved = load_position(pet);
            if (saved) {
                QSize saved_size(layout_for(saved->percent).width, layout_for(saved->percent).height);
                QRect saved_rect(saved->at, saved_size);
                QPoint at = saved->at;
                if (saved->percent != percent) {
                    QScreen* screen = screen_for_center(saved_rect.center());
                    QRect geometry = screen ? screen->geometry() : QRect(0, 0, 1280, 720);
                    at = resized_position(saved_rect, QSize(current.width, current.height), geometry);
                }
                if (mostly_visible(QRect(at, QSize(current.width, current.height)), screens)) {
                    owner->move(at);
                    return;
                }
            }
        }
        owner->move(default_position(kind, available, QSize(current.width, current.height), whale_width, demo));
    }

    void set_size(int next_percent) {
        if (!valid_size(next_percent) || next_percent == percent)
            return;
        const Layout& before = layout();
        QRect old_rect(owner->pos(), QSize(before.width, before.height));
        percent = next_percent;
        const Layout& current = layout();
        owner->setFixedSize(current.width, current.height);
        has_backdrop = false;
        backdrop_cache = QPixmap();
        scenery_cache = QPixmap();
        has_words = false;
        words_cache = QPixmap();
        foot = foot_width(current, pages.count());
        QScreen* screen = screen_for_center(old_rect.center());
        QRect screen_rect = screen ? screen->geometry() : QRect(0, 0, 1280, 720);
        QPoint position = resized_position(old_rect, QSize(current.width, current.height), screen_rect);
        owner->move(position);
        if (!demo) {
            std::optional<SavedPosition> saved = load_position(pet);
            if (saved)
                save_position(pet, position, percent);
        }
        owner->update();
    }

    void set_sessions(const std::vector<Session>& sessions, double now) {
        double current = now;
        if (demo) {
            double mono = monotonic_seconds();
            if (!has_time) {
                anchor_time = now;
                anchor_mono = mono;
                has_time = true;
            } else {
                double guess = anchor_time + (mono - anchor_mono);
                if (now >= guess) {
                    anchor_time = now;
                    anchor_mono = mono;
                    current = now;
                } else {
                    anchor_time = guess;
                    anchor_mono = mono;
                    current = guess;
                }
            }
            last_now = current;
        } else {
            last_now = now;
            current = now;
        }
        pages.update(sessions, current);
        refresh_text(current, false);
        refresh_timer(current);
        if (shown && !locked)
            owner->update(QRect(0, layout().scene_height, layout().width, layout().height - layout().scene_height));
    }

    void set_locked(bool value, double now) {
        locked = value;
        if (!shown || locked) {
            timer.stop();
            pages.set_watched(false, now);
            paused = true;
        } else {
            pages.set_watched(true, now);
            paused = true;
            refresh_text(now, true);
            refresh_timer(now);
            tick();
        }
        owner->update();
    }

    void tick() {
        if (!shown || locked)
            return;
        double mono = monotonic_seconds();
        double now = 0;
        if (demo) {
            double guess = anchor_time + (mono - anchor_mono);
            now = std::max(guess, last_now);
            last_now = now;
        } else {
            now = wall_seconds();
            last_now = now;
        }
        double dt = 0;
        if (!paused)
            dt = std::max(0.0, mono - last_tick_mono);
        else
            paused = false;
        last_tick_mono = mono;
        pages.tick(now);
        std::optional<view::Move> move = pages.take_move();
        const Session* current = pages.current();
        std::string current_id = current ? current->id : std::string();
        stage.sync(pages.sessions(), current_id, move, now);
        stage.step(dt, now);
        animation_time += dt;
        owner->update(QRect(0, 0, layout().width, layout().scene_height));
        refresh_text(now, false);
        refresh_timer(now);
    }

    void refresh_timer(double now) {
        if (!shown || locked) {
            timer.stop();
            return;
        }
        int interval = kAwakeInterval;
        if (stage.sliding(now))
            interval = kSlideInterval;
        else if (stage.at_rest())
            interval = kAsleepInterval;
        if (!timer.isActive()) {
            paused = true;
            timer.start(interval);
        } else if (timer.interval() != interval) {
            timer.setInterval(interval);
        }
    }

    void refresh_text(double now, bool force) {
        view::Label next_label;
        std::vector<view::PageDot> next_dots;
        if (pages.asleep() || pages.count() == 0) {
            next_label = view::sleeping_label();
        } else if (const Session* current = pages.current()) {
            next_label = view::page_label(*current, pages.sessions(), now);
            next_dots = pages.dots(now);
        }
        int next_foot = foot_width(layout(), pages.count());
        bool any_pulse = false;
        for (const view::PageDot& dot : next_dots) {
            if (dot.pulsing)
                any_pulse = true;
        }
        bool changed = force || next_foot != foot || !same_label(label, next_label) || !same_dots(dots, next_dots) ||
                       any_pulse || last_any_pulse;
        label = next_label;
        dots = next_dots;
        foot = next_foot;
        last_any_pulse = any_pulse;
        if (changed && shown)
            owner->update(QRect(0, layout().scene_height, layout().width, layout().height - layout().scene_height));
    }

    void show_impl() {
        shown = true;
        double now = current_now();
        last_now = now;
        refresh_text(now, true);
        if (!locked) {
            pages.set_watched(true, now);
            paused = true;
            refresh_timer(now);
            tick();
        } else {
            timer.stop();
            pages.set_watched(false, now);
            paused = true;
        }
        owner->update();
    }

    void hide_impl() {
        shown = false;
        timer.stop();
        double now = current_now();
        pages.set_watched(false, now);
        paused = true;
    }

    void sync_after_action(double now) {
        last_now = now;
        pages.tick(now);
        std::optional<view::Move> move = pages.take_move();
        const Session* current = pages.current();
        std::string current_id = current ? current->id : std::string();
        stage.sync(pages.sessions(), current_id, move, now);
        stage.step(0, now);
        refresh_text(now, true);
        owner->update(QRect(0, 0, layout().width, layout().scene_height));
        owner->update(QRect(0, layout().scene_height, layout().width, layout().height - layout().scene_height));
        refresh_timer(now);
    }

    void ensure_backdrop() {
        const Layout& current = layout();
        QSize size = owner->size();
        qreal dpr = owner->devicePixelRatioF();
        if (has_backdrop && cached_backdrop_size == size && cached_backdrop_dpr == dpr)
            return;
        QPixmap picture(qRound(current.width * dpr), qRound(current.height * dpr));
        picture.setDevicePixelRatio(dpr);
        picture.fill(Qt::transparent);
        QPainter painter(&picture);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(QRectF(0, 0, current.width, current.height), palette_for(kind).card);
        painter.save();
        painter.setClipRect(QRectF(0, 0, current.width, current.scene_height), Qt::IntersectClip);
        painter.scale(current.scene_scale, current.scene_scale);
        paint_backdrop(painter, kind);
        painter.restore();
        painter.end();
        backdrop_cache = std::move(picture);
        has_backdrop = true;
        cached_backdrop_size = size;
        cached_backdrop_dpr = dpr;
    }

    void ensure_scenery() {
        bool resized = scenery_cache.size() != backdrop_cache.size() ||
                       scenery_cache.devicePixelRatio() != backdrop_cache.devicePixelRatio();
        double age = animation_time - scenery_time;
        if (!resized && age >= 0 && age < kSceneryInterval)
            return;
        bool sleeping = stage.asleep() || stage.current().main().mood() == scene::Mood::Sleep;
        scenery_phase += std::clamp(age, 0.0, .5) * (sleeping ? .4 : 1.0);
        scenery_time = animation_time;
        scenery_cache = backdrop_cache;
        QPainter painter(&scenery_cache);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.save();
        painter.setClipRect(QRectF(0, 0, layout().width, layout().scene_height));
        painter.scale(layout().scene_scale, layout().scene_scale);
        paint_surroundings(painter, kind, scenery_phase);
        painter.restore();
        round_corners(painter, layout());
    }

    void ensure_words() {
        const Layout& current = layout();
        QSize size = owner->size();
        qreal dpr = owner->devicePixelRatioF();
        if (has_words && cached_words_size == size && cached_words_dpr == dpr && cached_words_foot == foot &&
            same_label(cached_words_label, label))
            return;
        QPixmap picture(qRound(current.width * dpr), qRound(current.height * dpr));
        picture.setDevicePixelRatio(dpr);
        picture.fill(Qt::transparent);
        QPainter painter(&picture);
        painter.setRenderHint(QPainter::Antialiasing);
        paint_words(painter, current, palette_for(kind), owner->font(), label, foot);
        painter.end();
        words_cache = std::move(picture);
        has_words = true;
        cached_words_size = size;
        cached_words_dpr = dpr;
        cached_words_foot = foot;
        cached_words_label = label;
    }

    void paint(QPainter& painter, const QRect& region) {
        if (locked)
            return;
        painter.setRenderHint(QPainter::Antialiasing);
        ensure_backdrop();
        ensure_scenery();
        const Layout& current = layout();
        QRect scene_rect(0, 0, current.width, current.scene_height);
        QRect text_rect(0, current.scene_height, current.width, current.height - current.scene_height);
        painter.drawPixmap(0, 0, scenery_cache);
        Palette palette = palette_for(kind);
        if (region.intersects(scene_rect)) {
            painter.save();
            painter.setClipRect(QRectF(0, 0, current.width, current.scene_height), Qt::IntersectClip);
            painter.save();
            painter.scale(current.scene_scale, current.scene_scale);
            if (stage.sliding(last_now)) {
                double progress = stage.progress(last_now);
                int direction = stage.direction();
                const scene::Scene* out = stage.outgoing(last_now);
                if (out) {
                    painter.save();
                    painter.translate(-direction * scene::kWidth * progress, 0);
                    paint_scene(painter, *out, animation_time);
                    painter.restore();
                }
                painter.save();
                painter.translate(direction * scene::kWidth * (1 - progress), 0);
                paint_scene(painter, stage.current(), animation_time);
                painter.restore();
            } else {
                paint_scene(painter, stage.current(), animation_time);
            }
            painter.restore();
            paint_controls(painter, current, hovered, pages.current_index(), pages.count());
            painter.restore();
        }
        if (region.intersects(text_rect)) {
            ensure_words();
            painter.drawPixmap(0, 0, words_cache);
            if (!dots.empty())
                paint_dots(painter, current, palette, owner->font(), dots, animation_time);
        }
    }

    void press(QMouseEvent* event) {
        if (event->button() != Qt::LeftButton || !shown || locked) {
            event->ignore();
            return;
        }
        pressed = true;
        dragging = false;
        control_press = false;
        Hit hit = hit_test(layout(), event->position(), pages.current_index(), pages.count());
        press_hit = hit;
        press_global = event->globalPosition().toPoint();
        if (hit.zone != Zone::None) {
            control_press = true;
        } else {
            drag_offset = press_global - owner->pos();
        }
        event->accept();
    }

    void move_mouse(QMouseEvent* event) {
        if (!pressed || control_press)
            return;
        if (!(event->buttons() & Qt::LeftButton))
            return;
        QPoint global = event->globalPosition().toPoint();
        if (!dragging) {
            if ((global - press_global).manhattanLength() <= 4)
                return;
            dragging = true;
        }
        owner->move(global - drag_offset);
    }

    bool release(QMouseEvent* event) {
        if (event->button() != Qt::LeftButton)
            return false;
        if (!pressed)
            return false;
        pressed = false;
        if (control_press) {
            control_press = false;
            Hit release_hit = hit_test(layout(), event->position(), pages.current_index(), pages.count());
            bool same =
                release_hit.zone == press_hit.zone && (press_hit.zone != Zone::Dot || release_hit.dot == press_hit.dot);
            if (!same)
                return false;
            if (press_hit.zone == Zone::Minimize) {
                owner->hide();
                emit owner->minimize_requested();
                return true;
            }
            if (press_hit.zone == Zone::Close) {
                owner->hide();
                emit owner->close_requested();
                return true;
            }
            double now = current_now();
            if (press_hit.zone == Zone::Previous) {
                if (pages.previous(now))
                    sync_after_action(now);
                return true;
            }
            if (press_hit.zone == Zone::Next) {
                if (pages.next(now))
                    sync_after_action(now);
                return true;
            }
            if (press_hit.zone == Zone::Dot) {
                if (pages.choose(press_hit.dot, now))
                    sync_after_action(now);
                return true;
            }
            return true;
        }
        if (dragging) {
            dragging = false;
            if (!demo)
                save_position(pet, owner->pos(), percent);
            return true;
        }
        double scale = layout().scene_scale;
        stage.poke(scene::Point{event->position().x() / scale, event->position().y() / scale});
        owner->update(QRect(0, 0, layout().width, layout().scene_height));
        return true;
    }
};

PetWindow::PetWindow(scene::Kind kind, bool demo, int percent, int whale_width)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus |
                           Qt::BypassWindowManagerHint),
      impl_(nullptr) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    const Layout& layout = layout_for(percent);
    setFixedSize(layout.width, layout.height);
    setMouseTracking(true);
    setWindowTitle(kind == scene::Kind::Crab ? "Cortex Pets: Claude Code" : "Cortex Pets: Command Code");
    impl_ = new Impl(this, kind, demo, percent, whale_width);
}

void PetWindow::set_size(int percent) {
    impl_->set_size(percent);
}

void PetWindow::set_sessions(const std::vector<Session>& sessions, double now) {
    impl_->set_sessions(sessions, now);
}

void PetWindow::set_locked(bool locked, double now) {
    impl_->set_locked(locked, now);
}

const scene::Scene& PetWindow::current_scene() const {
    return impl_->stage.current();
}

void PetWindow::paintEvent(QPaintEvent* event) {
    QPainter painter(this);
    impl_->paint(painter, event->rect());
}

void PetWindow::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    impl_->show_impl();
}

void PetWindow::hideEvent(QHideEvent* event) {
    QWidget::hideEvent(event);
    impl_->hide_impl();
}

void PetWindow::mousePressEvent(QMouseEvent* event) {
    impl_->press(event);
}

void PetWindow::mouseMoveEvent(QMouseEvent* event) {
    impl_->move_mouse(event);
}

void PetWindow::mouseReleaseEvent(QMouseEvent* event) {
    if (!impl_->release(event))
        event->ignore();
    else
        event->accept();
}

void PetWindow::wheelEvent(QWheelEvent* event) {
    if (impl_->locked) {
        event->accept();
        return;
    }
    double now = impl_->current_now();
    view::SwipeStep result = impl_->swipe.scroll(event->pixelDelta().x(), event->pixelDelta().y(),
                                                 event->angleDelta().x(), event->angleDelta().y(), now);
    if (result == view::SwipeStep::Next) {
        if (impl_->pages.next(now))
            impl_->sync_after_action(now);
    } else if (result == view::SwipeStep::Previous) {
        if (impl_->pages.previous(now))
            impl_->sync_after_action(now);
    }
    event->accept();
}

void PetWindow::enterEvent(QEnterEvent* event) {
    QWidget::enterEvent(event);
    impl_->hovered = true;
    const Layout& layout = impl_->layout();
    update(QRect(0, 0, layout.width, layout.scene_height));
}

void PetWindow::leaveEvent(QEvent* event) {
    QWidget::leaveEvent(event);
    impl_->hovered = false;
    const Layout& layout = impl_->layout();
    update(QRect(0, 0, layout.width, layout.scene_height));
}

}
