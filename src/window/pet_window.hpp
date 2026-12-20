#pragma once
#include "core/session.hpp"

#include <QWidget>
#include <vector>

namespace pets::scene {
enum class Kind;
class Scene;
}

class QEnterEvent;
class QHideEvent;
class QMouseEvent;
class QPaintEvent;
class QShowEvent;
class QWheelEvent;

namespace pets::window {

class PetWindow : public QWidget {
    Q_OBJECT
public:
    PetWindow(scene::Kind kind, bool demo, int percent, int whale_width);
    void set_size(int percent);
    void set_sessions(const std::vector<Session>& sessions, double now);
    void set_locked(bool locked, double now);
    const scene::Scene& current_scene() const;

signals:
    void minimize_requested();
    void close_requested();

private:
    struct Impl;
    Impl* impl_;

    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
};

}
