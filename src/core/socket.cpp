#include "core/socket.hpp"

#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstring>

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace pets {

namespace {

using Clock = std::chrono::steady_clock;

int leftover_ms(Clock::time_point deadline) {
    auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
    if (remaining <= 0)
        return 0;
    return static_cast<int>(remaining);
}

} // namespace

int connect_unix_socket(const std::string& path, int timeout_ms) {
    if (path.size() >= sizeof(sockaddr_un::sun_path))
        return -1;
    int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -1;
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, path.c_str(), path.size());
    address.sun_path[path.size()] = '\0';
    int rc = ::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address));
    if (rc == 0)
        return fd;
    if (errno != EINPROGRESS) {
        ::close(fd);
        return -1;
    }
    auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    while (true) {
        int ms = leftover_ms(deadline);
        if (timeout_ms >= 0 && ms <= 0) {
            ::close(fd);
            return -1;
        }
        pollfd pfd{};
        pfd.fd = fd;
        pfd.events = POLLOUT;
        int ready = ::poll(&pfd, 1, ms);
        if (ready < 0) {
            if (errno == EINTR) {
                if (leftover_ms(deadline) <= 0) {
                    ::close(fd);
                    return -1;
                }
                continue;
            }
            ::close(fd);
            return -1;
        }
        if (ready == 0) {
            ::close(fd);
            return -1;
        }
        int error = 0;
        socklen_t len = sizeof(error);
        if (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &len) != 0 || error != 0) {
            ::close(fd);
            return -1;
        }
        return fd;
    }
}

bool socket_send_line(int fd, const std::string& line, int timeout_ms) {
    std::string data = line;
    if (data.empty() || data.back() != '\n')
        data.push_back('\n');
    auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    std::size_t offset = 0;
    while (offset < data.size()) {
        ssize_t sent = ::send(fd, data.data() + offset, data.size() - offset, MSG_NOSIGNAL | MSG_DONTWAIT);
        if (sent > 0) {
            offset += static_cast<std::size_t>(sent);
            continue;
        }
        if (sent < 0 && errno == EINTR)
            continue;
        if (sent < 0 && errno != EAGAIN && errno != EWOULDBLOCK)
            return false;
        int ms = leftover_ms(deadline);
        if (ms <= 0)
            return false;
        pollfd pfd{};
        pfd.fd = fd;
        pfd.events = POLLOUT;
        int ready = ::poll(&pfd, 1, ms);
        if (ready <= 0) {
            if (ready < 0 && errno == EINTR)
                continue;
            return false;
        }
    }
    return true;
}

std::optional<std::string> socket_read_line(int fd, int timeout_ms, std::size_t max_bytes) {
    auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    std::string buffer;
    char chunk[4096];
    while (true) {
        ssize_t got = ::recv(fd, chunk, sizeof(chunk), MSG_DONTWAIT);
        if (got > 0) {
            buffer.append(chunk, static_cast<std::size_t>(got));
            std::size_t newline = buffer.find('\n');
            if (newline != std::string::npos) {
                std::string line = buffer.substr(0, newline);
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                return line;
            }
            if (buffer.size() > max_bytes)
                return std::nullopt;
            continue;
        }
        if (got == 0) {
            if (buffer.empty())
                return std::nullopt;
            return buffer;
        }
        if (errno == EINTR)
            continue;
        if (errno != EAGAIN && errno != EWOULDBLOCK)
            return std::nullopt;
        int ms = leftover_ms(deadline);
        if (ms <= 0)
            return std::nullopt;
        pollfd pfd{};
        pfd.fd = fd;
        pfd.events = POLLIN;
        int ready = ::poll(&pfd, 1, ms);
        if (ready < 0) {
            if (errno == EINTR) {
                if (leftover_ms(deadline) <= 0)
                    return std::nullopt;
                continue;
            }
            return std::nullopt;
        }
        if (ready == 0)
            return std::nullopt;
    }
}

void socket_close(int fd) {
    if (fd >= 0)
        ::close(fd);
}

} // namespace pets
