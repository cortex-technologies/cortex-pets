#include "window/daemon_client.hpp"

#include "core/paths.hpp"
#include "core/socket.hpp"

#include <QSocketNotifier>
#include <cerrno>
#include <cstddef>

#include <sys/socket.h>

namespace pets::window {
namespace {

constexpr std::size_t kMaxLine = 1024 * 1024;

}

DaemonClient::DaemonClient(QObject* parent)
    : QObject(parent) {
}

bool DaemonClient::open() {
    if (notifier_) {
        notifier_->setEnabled(false);
        notifier_->deleteLater();
        notifier_ = nullptr;
    }
    if (fd_ >= 0) {
        pets::socket_close(fd_);
        fd_ = -1;
    }
    fd_ = pets::connect_unix_socket(pets::socket_path().string(), 500);
    if (fd_ < 0) {
        return false;
    }
    buffer_.clear();
    discarding_ = false;
    closed_sent_ = false;
    notifier_ = new QSocketNotifier(fd_, QSocketNotifier::Read, this);
    connect(notifier_, &QSocketNotifier::activated, this, [this](auto, auto) { on_readable(); });
    return true;
}

void DaemonClient::send(const std::string& command, const std::string& pet) {
    if (fd_ < 0 || closed_sent_) {
        return;
    }
    std::string line = "{\"command\":\"" + command + "\"";
    if (!pet.empty()) {
        line += ",\"pet\":\"" + pet + "\"";
    }
    line += "}";
    if (!pets::socket_send_line(fd_, line, 250)) {
        close_socket();
    }
}

void DaemonClient::on_readable() {
    if (fd_ < 0) {
        return;
    }
    char chunk[8192];
    while (true) {
        ssize_t got = ::recv(fd_, chunk, sizeof(chunk), MSG_DONTWAIT);
        if (got > 0) {
            buffer_.append(chunk, static_cast<std::size_t>(got));
            process_lines();
            continue;
        }
        if (got == 0) {
            close_socket();
            return;
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            break;
        }
        close_socket();
        return;
    }
}

void DaemonClient::process_lines() {
    while (true) {
        if (discarding_) {
            std::size_t newline = buffer_.find('\n');
            if (newline == std::string::npos) {
                buffer_.clear();
                return;
            }
            buffer_.erase(0, newline + 1);
            discarding_ = false;
            continue;
        }
        std::size_t newline = buffer_.find('\n');
        if (newline == std::string::npos) {
            if (buffer_.size() > kMaxLine) {
                buffer_.clear();
                discarding_ = true;
            }
            return;
        }
        if (newline > kMaxLine) {
            buffer_.erase(0, newline + 1);
            continue;
        }
        std::string line = buffer_.substr(0, newline);
        buffer_.erase(0, newline + 1);
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        std::optional<view::Snapshot> snapshot = view::parse_snapshot(line);
        if (snapshot) {
            emit received(*snapshot);
        }
    }
}

void DaemonClient::close_socket() {
    if (notifier_) {
        notifier_->setEnabled(false);
        notifier_->deleteLater();
        notifier_ = nullptr;
    }
    if (fd_ >= 0) {
        pets::socket_close(fd_);
        fd_ = -1;
    }
    buffer_.clear();
    discarding_ = false;
    if (!closed_sent_) {
        closed_sent_ = true;
        emit closed();
    }
}

}
