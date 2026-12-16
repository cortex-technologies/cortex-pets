#pragma once
#include "view/snapshot.hpp"

#include <QObject>
#include <string>

class QSocketNotifier;

namespace pets::window {

class DaemonClient : public QObject {
    Q_OBJECT
public:
    explicit DaemonClient(QObject* parent = nullptr);
    bool open();
    void send(const std::string& command, const std::string& pet);

signals:
    void received(const pets::view::Snapshot& snapshot);
    void closed();

private:
    int fd_ = -1;
    QSocketNotifier* notifier_ = nullptr;
    std::string buffer_;
    bool discarding_ = false;
    bool closed_sent_ = false;

    void on_readable();
    void process_lines();
    void close_socket();
};

}
