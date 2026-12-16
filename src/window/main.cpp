#include "cortex_pets_version.hpp"
#include "window/app.hpp"
#include "window/screenshots.hpp"

#include <QApplication>
#include <QByteArray>
#include <QCoreApplication>
#include <QObject>
#include <QSocketNotifier>
#include <QString>
#include <csignal>
#include <cstdio>
#include <memory>

#include <fcntl.h>
#include <unistd.h>

namespace {

int signal_pipe[2] = {-1, -1};

extern "C" void handle_signal(int) {
    if (signal_pipe[1] >= 0) {
        char byte = 1;
        ssize_t ignored = ::write(signal_pipe[1], &byte, 1);
        (void)ignored;
    }
}

void usage() {
    std::fputs("Usage: cortex-pets-window [--demo] [--screenshots DIR] [--version]\n", stderr);
}

}

int main(int argc, char** argv) {
    enum class Mode { Daemon, Demo, Screenshots };
    Mode mode = Mode::Daemon;
    QString folder;
    if (argc == 2 && QByteArray(argv[1]) == "--version") {
        std::printf("cortex-pets-window %s\n", CORTEX_PETS_VERSION);
        return 0;
    }
    if (argc == 2 && QByteArray(argv[1]) == "--demo") {
        mode = Mode::Demo;
    } else if (argc == 3 && QByteArray(argv[1]) == "--screenshots" && argv[2][0] != '\0') {
        mode = Mode::Screenshots;
        folder = QString::fromLocal8Bit(argv[2]);
    } else if (argc != 1) {
        usage();
        return 2;
    }
    QString platform;
    if (mode == Mode::Screenshots) {
        platform = QStringLiteral("offscreen");
    } else {
        QByteArray configured = qgetenv("CORTEX_PETS_PLATFORM");
        platform = configured.isEmpty() ? QStringLiteral("xcb") : QString::fromLocal8Bit(configured);
    }
    qputenv("QT_QPA_PLATFORM", platform.toLocal8Bit());
    int qt_argc = 1;
    char* qt_argv[] = {argv[0], nullptr};
    QApplication app(qt_argc, qt_argv);
    app.setQuitOnLastWindowClosed(false);
    if (mode == Mode::Screenshots)
        return pets::window::write_screenshots(folder);
    if (::pipe(signal_pipe) == 0) {
        ::fcntl(signal_pipe[0], F_SETFL, O_NONBLOCK);
        ::fcntl(signal_pipe[1], F_SETFL, O_NONBLOCK);
    }
    std::signal(SIGTERM, handle_signal);
    std::signal(SIGINT, handle_signal);
    std::unique_ptr<QSocketNotifier> notifier;
    if (signal_pipe[0] >= 0) {
        notifier = std::make_unique<QSocketNotifier>(signal_pipe[0], QSocketNotifier::Read);
        QObject::connect(notifier.get(), &QSocketNotifier::activated, &app, [](auto, auto) {
            char buffer[64];
            while (::read(signal_pipe[0], buffer, sizeof(buffer)) > 0) {
            }
            QCoreApplication::exit(0);
        });
    }
    pets::window::App application(mode == Mode::Demo);
    if (!application.start())
        return 1;
    return app.exec();
}
