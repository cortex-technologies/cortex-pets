#pragma once
#include <QObject>

namespace pets::window {

class App : public QObject {
    Q_OBJECT
public:
    explicit App(bool demo);
    bool start();

private:
    struct Impl;
    Impl* impl_;
};

}
