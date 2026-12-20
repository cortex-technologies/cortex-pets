#include "scene/scene.hpp"
#include "view/demo_script.hpp"
#include "view/snapshot.hpp"
#include "window/app.hpp"
#include "window/daemon_client.hpp"
#include "window/layout.hpp"
#include "window/pet_window.hpp"
#include "window/position_store.hpp"
#include "window/screen_lock.hpp"

#include "core/paths.hpp"
#include "core/store.hpp"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QSize>
#include <QTimer>
#include <chrono>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace pets::window {
namespace {

double wall_seconds() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

}

struct App::Impl : QObject {
    App* owner;
    bool demo;
    bool locked = false;
    bool started = false;
    bool finished = false;
    PetWindow* windows[2] = {nullptr, nullptr};
    int percent[2] = {100, 100};
    bool raw_visible[2] = {false, false};
    bool suppress[2] = {false, false};
    double suppress_start[2] = {0, 0};
    int suppress_token[2] = {0, 0};
    DaemonClient* client = nullptr;
    ScreenLock* lock_watcher = nullptr;
    QTimer demoTimer;
    double demo_time = 0;

    static constexpr const char* pet_names[2] = {"claude", "cmd"};

    Impl(App* app, bool demo_mode)
        : QObject(app),
          owner(app),
          demo(demo_mode) {
        demoTimer.setTimerType(Qt::PreciseTimer);
        connect(&demoTimer, &QTimer::timeout, this, [this] { tick_demo(); });
    }

    ~Impl() override {
        for (PetWindow* window : windows) {
            delete window;
        }
    }

    scene::Kind kind_for(int index) const {
        return index == 0 ? scene::Kind::Crab : scene::Kind::Whale;
    }

    void finish(int code) {
        if (finished)
            return;
        finished = true;
        demoTimer.stop();
        for (int i = 0; i < 2; ++i) {
            if (windows[i]) {
                windows[i]->hide();
                windows[i]->deleteLater();
                windows[i] = nullptr;
            }
        }
        QCoreApplication::exit(code);
    }

    void connect_screen(QScreen* screen) {
        connect(screen, &QScreen::geometryChanged, this, [this](const QRect&) { screen_changed(); });
        connect(screen, &QScreen::availableGeometryChanged, this, [this](const QRect&) { screen_changed(); });
    }

    void connect_screens() {
        QGuiApplication* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
        if (app) {
            connect(app, &QGuiApplication::screenAdded, this, [this](QScreen* screen) {
                connect_screen(screen);
                screen_changed();
            });
            connect(app, &QGuiApplication::screenRemoved, this, [this](QScreen*) { screen_changed(); });
            connect(app, &QGuiApplication::primaryScreenChanged, this, [this](QScreen*) { screen_changed(); });
        }
        for (QScreen* screen : QGuiApplication::screens()) {
            connect_screen(screen);
        }
    }

    void screen_changed() {
        QScreen* primary = QGuiApplication::primaryScreen();
        QRect available = primary ? primary->availableGeometry() : QRect(0, 0, 1280, 720);
        QList<QRect> screens;
        for (QScreen* screen : QGuiApplication::screens()) {
            screens.append(screen->geometry());
        }
        for (int i = 0; i < 2; ++i) {
            if (windows[i] && !mostly_visible(QRect(windows[i]->pos(), windows[i]->size()), screens)) {
                windows[i]->move(
                    default_position(kind_for(i), available, windows[i]->size(), layout_for(percent[1]).width, demo));
            }
        }
    }

    void apply_visibility(int index) {
        if (!windows[index])
            return;
        bool show = raw_visible[index] && !suppress[index] && !locked;
        if (show) {
            if (!windows[index]->isVisible())
                windows[index]->show();
        } else if (windows[index]->isVisible()) {
            windows[index]->hide();
        }
    }

    void set_locked(bool value) {
        locked = value;
        double now = wall_seconds();
        for (int i = 0; i < 2; ++i) {
            if (!windows[i])
                continue;
            windows[i]->set_locked(value, now);
            apply_visibility(i);
        }
    }

    void clear_suppress(int index) {
        if (!suppress[index])
            return;
        suppress[index] = false;
        ++suppress_token[index];
        apply_visibility(index);
    }

    void suppress_for(int index, double now) {
        suppress[index] = true;
        suppress_start[index] = now;
        int token = ++suppress_token[index];
        QTimer::singleShot(1000, this, [this, index, token] {
            if (suppress[index] && suppress_token[index] == token && wall_seconds() - suppress_start[index] >= 1.0)
                clear_suppress(index);
        });
        apply_visibility(index);
    }

    void create_window(int index) {
        PetWindow* window = new PetWindow(kind_for(index), false, percent[index], layout_for(percent[1]).width);
        windows[index] = window;
        connect(window, &PetWindow::minimize_requested, this, [this, index] {
            double now = wall_seconds();
            suppress_for(index, now);
            if (client)
                client->send("minimize", pet_names[index]);
        });
        connect(window, &PetWindow::close_requested, this, [this, index] {
            double now = wall_seconds();
            suppress_for(index, now);
            if (client)
                client->send("hide", pet_names[index]);
        });
        window->set_locked(locked, wall_seconds());
    }

    void on_snapshot(const view::Snapshot& snapshot) {
        double now = wall_seconds();
        int sizes[2] = {snapshot.claude.size, snapshot.cmd.size};
        for (int i = 0; i < 2; ++i) {
            if (valid_size(sizes[i]) && sizes[i] != percent[i]) {
                percent[i] = sizes[i];
                if (windows[i])
                    windows[i]->set_size(sizes[i]);
            }
        }
        bool visible[2] = {snapshot.claude.visible, snapshot.cmd.visible};
        for (int i = 0; i < 2; ++i) {
            if (suppress[i]) {
                if (!visible[i]) {
                    suppress[i] = false;
                    ++suppress_token[i];
                } else if (now - suppress_start[i] >= 1.0) {
                    suppress[i] = false;
                    ++suppress_token[i];
                }
            }
            raw_visible[i] = visible[i];
            if (visible[i] && !windows[i])
                create_window(i);
        }
        std::vector<Session> claude_sessions;
        std::vector<Session> cmd_sessions;
        for (const Session& session : snapshot.sessions) {
            if (session.pet == "claude")
                claude_sessions.push_back(session);
            else if (session.pet == "cmd")
                cmd_sessions.push_back(session);
        }
        if (windows[0])
            windows[0]->set_sessions(claude_sessions, now);
        if (windows[1])
            windows[1]->set_sessions(cmd_sessions, now);
        for (int i = 0; i < 2; ++i) {
            apply_visibility(i);
        }
    }

    void close_demo_window(int index) {
        if (!windows[index])
            return;
        windows[index]->hide();
        windows[index]->deleteLater();
        windows[index] = nullptr;
        if (!windows[0] && !windows[1])
            finish(0);
    }

    void show_demo_frame(double time) {
        view::DemoFrame frame = view::demo_frame(time);
        if (windows[0])
            windows[0]->set_sessions(frame.claude, time);
        if (windows[1])
            windows[1]->set_sessions(frame.cmd, time);
    }

    void tick_demo() {
        if (!demo || finished)
            return;
        demo_time += .2;
        view::DemoFrame frame = view::demo_frame(demo_time);
        if (frame.finished) {
            finish(0);
            return;
        }
        if (windows[0])
            windows[0]->set_sessions(frame.claude, demo_time);
        if (windows[1])
            windows[1]->set_sessions(frame.cmd, demo_time);
    }

    bool start_demo() {
        std::printf("Demo: swipe sideways or use the arrows to change pages.\n");
        std::fflush(stdout);
        PersistedState state = load_state(state_file());
        percent[0] = state.claude.size;
        percent[1] = state.cmd.size;
        for (int i = 0; i < 2; ++i) {
            PetWindow* window = new PetWindow(kind_for(i), true, percent[i], layout_for(percent[1]).width);
            windows[i] = window;
            connect(window, &PetWindow::minimize_requested, this, [this, i] { close_demo_window(i); });
            connect(window, &PetWindow::close_requested, this, [this, i] { close_demo_window(i); });
            raw_visible[i] = true;
        }
        show_demo_frame(0);
        if (windows[0])
            windows[0]->show();
        if (windows[1])
            windows[1]->show();
        lock_watcher = new ScreenLock(this);
        connect(lock_watcher, &ScreenLock::changed, this, [this](bool value) { set_locked(value); });
        connect_screens();
        demoTimer.start(200);
        started = true;
        return true;
    }

    bool start_daemon() {
        client = new DaemonClient(this);
        connect(client, &DaemonClient::received, this,
                [this](const view::Snapshot& snapshot) { on_snapshot(snapshot); });
        connect(client, &DaemonClient::closed, this, [this] { finish(0); });
        if (!client->open()) {
            std::fprintf(stderr, "cortex-pets-window: cannot connect to the daemon\n");
            return false;
        }
        lock_watcher = new ScreenLock(this);
        connect(lock_watcher, &ScreenLock::changed, this, [this](bool value) { set_locked(value); });
        connect_screens();
        client->send("subscribe", "");
        started = true;
        return true;
    }

    bool start() {
        if (started)
            return true;
        return demo ? start_demo() : start_daemon();
    }
};

App::App(bool demo)
    : QObject(nullptr),
      impl_(new Impl(this, demo)) {
}

bool App::start() {
    return impl_->start();
}

}
