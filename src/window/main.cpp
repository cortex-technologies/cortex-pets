#include "window/screenshots.hpp"

#include <QApplication>
#include <QByteArray>
#include <QString>
#include <cstdio>

int main(int argc, char** argv) {
    if (argc == 3 && QByteArray(argv[1]) == "--screenshots") {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        int qt_argc = 1;
        char* qt_argv[] = {argv[0], nullptr};
        QApplication app(qt_argc, qt_argv);
        return pets::window::write_screenshots(QString::fromLocal8Bit(argv[2]));
    }
    std::fprintf(stderr, "Usage: cortex-pets-window [--demo] [--screenshots DIR] [--version]\n");
    return 2;
}
