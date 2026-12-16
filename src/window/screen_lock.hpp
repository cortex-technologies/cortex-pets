#pragma once
#include <QObject>

namespace pets::window {

class ScreenLock : public QObject {
    Q_OBJECT
public:
    explicit ScreenLock(QObject* parent = nullptr);
    bool locked() const;

signals:
    void changed(bool locked);

private slots:
    void active_changed(bool locked);

private:
    bool locked_ = false;

    void set_locked(bool locked);
};

}
