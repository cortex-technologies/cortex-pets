#include "cortex_pets_version.hpp"

#include "cli/cli.hpp"
#include "core/paths.hpp"
#include "core/session.hpp"
#include "core/socket.hpp"
#include "core/store.hpp"
#include "core/tracker.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <limits>
#include <string>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

constexpr std::size_t kMaxLine = 64 * 1024;
constexpr std::size_t kMaxOutput = 1024 * 1024;

double now_seconds() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

struct Client {
    int fd = -1;
    std::string input;
    std::string output;
    std::size_t offset = 0;
    bool subscribed = false;
    bool dead = false;
};

}

namespace pets::cli {

int run_daemon() {
    std::signal(SIGPIPE, SIG_IGN);
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGTERM);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGCHLD);
    if (sigprocmask(SIG_BLOCK, &mask, nullptr) != 0) {
        std::fprintf(stderr, "cortex-pets: cannot set signal mask: %s\n", std::strerror(errno));
        return 1;
    }
    int signal_fd = signalfd(-1, &mask, SFD_NONBLOCK | SFD_CLOEXEC);
    if (signal_fd < 0) {
        std::fprintf(stderr, "cortex-pets: cannot create signalfd: %s\n", std::strerror(errno));
        return 1;
    }
    std::filesystem::path sock_path = socket_path();
    std::filesystem::path sock_dir = sock_path.parent_path();
    std::error_code ec;
    std::filesystem::create_directories(sock_dir, ec);
    if (ec) {
        std::fprintf(stderr, "cortex-pets: cannot create %s\n", sock_dir.c_str());
        ::close(signal_fd);
        return 1;
    }
    ::chmod(sock_dir.c_str(), 0700);
    struct stat existing {};
    if (::lstat(sock_path.c_str(), &existing) == 0) {
        int probe = connect_unix_socket(sock_path.string(), 200);
        if (probe >= 0) {
            pets::socket_close(probe);
            std::fprintf(stderr, "cortex-pets: another daemon is already running\n");
            ::close(signal_fd);
            return 1;
        }
        if (::unlink(sock_path.c_str()) != 0 && errno != ENOENT) {
            std::fprintf(stderr, "cortex-pets: cannot remove stale socket: %s\n", std::strerror(errno));
            ::close(signal_fd);
            return 1;
        }
    }
    int listen_fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (listen_fd < 0) {
        std::fprintf(stderr, "cortex-pets: cannot create socket: %s\n", std::strerror(errno));
        ::close(signal_fd);
        return 1;
    }
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::string path_text = sock_path.string();
    if (path_text.size() >= sizeof(address.sun_path)) {
        std::fprintf(stderr, "cortex-pets: socket path too long\n");
        ::close(listen_fd);
        ::close(signal_fd);
        return 1;
    }
    std::memcpy(address.sun_path, path_text.c_str(), path_text.size());
    if (::bind(listen_fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        std::fprintf(stderr, "cortex-pets: cannot bind socket: %s\n", std::strerror(errno));
        ::close(listen_fd);
        ::close(signal_fd);
        return 1;
    }
    ::chmod(sock_path.c_str(), 0600);
    if (::listen(listen_fd, 128) != 0) {
        std::fprintf(stderr, "cortex-pets: cannot listen: %s\n", std::strerror(errno));
        ::close(listen_fd);
        ::unlink(sock_path.c_str());
        ::close(signal_fd);
        return 1;
    }

    pets::Tracker tracker(pets::default_process_ops());
    tracker.load(pets::load_state(pets::state_file()));

    std::vector<Client> clients;
    bool stop = false;

    auto pending_bytes = [](const Client& client) -> std::size_t {
        return client.offset < client.output.size() ? client.output.size() - client.offset : 0;
    };

    auto queue_line = [&](Client& client, const std::string& line) {
        if (client.dead)
            return;
        client.output.append(line);
        client.output.push_back('\n');
        if (pending_bytes(client) > kMaxOutput)
            client.dead = true;
    };

    auto broadcast = [&](const std::string& line) {
        for (Client& client : clients) {
            if (client.dead || !client.subscribed)
                continue;
            queue_line(client, line);
        }
    };

    auto sync_changes = [&](double now) {
        (void)now;
        if (tracker.take_state_changed()) {
            pets::save_state(pets::state_file(), tracker.persisted());
        }
        if (tracker.take_snapshot_changed()) {
            broadcast(pets::dump_safe(tracker.snapshot()));
        }
    };

    auto close_dead_clients = [&]() {
        for (Client& client : clients) {
            if (client.dead && client.fd >= 0) {
                ::close(client.fd);
                client.fd = -1;
            }
        }
        clients.erase(std::remove_if(clients.begin(), clients.end(), [](const Client& client) { return client.dead; }),
                      clients.end());
    };

    pid_t window_pid = -1;
    bool window_stopping = false;
    bool window_unavailable = false;
    bool window_restart_pending = false;
    double window_restart_at = 0;
    double window_retry_delay = 0;
    double window_started_at = 0;

    auto window_wanted = [&]() {
        for (const char* pet : {"claude", "cmd"}) {
            pets::PetState state = tracker.pet_state(pet);
            if (state.seen && state.hidden == pets::Hidden::No)
                return true;
        }
        return false;
    };

    auto start_window = [&](double now) {
        if (window_unavailable)
            return;
        std::string program = pets::env_or_empty("CORTEX_PETS_WINDOW");
        if (program.empty())
            program = CORTEX_PETS_WINDOW_PATH;
        if (::access(program.c_str(), X_OK) != 0) {
            std::fprintf(stderr, "cortex-pets: window program not found: %s\n", program.c_str());
            window_unavailable = true;
            return;
        }
        posix_spawnattr_t attr;
        posix_spawnattr_init(&attr);
        sigset_t defaults;
        sigemptyset(&defaults);
        sigaddset(&defaults, SIGTERM);
        sigaddset(&defaults, SIGINT);
        sigaddset(&defaults, SIGCHLD);
        sigaddset(&defaults, SIGPIPE);
        sigset_t empty_mask;
        sigemptyset(&empty_mask);
        posix_spawnattr_setsigdefault(&attr, &defaults);
        posix_spawnattr_setsigmask(&attr, &empty_mask);
        posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK);
        char* argv_array[] = {const_cast<char*>(program.c_str()), nullptr};
        pid_t pid = -1;
        int rc;
        if (program.find('/') == std::string::npos) {
            rc = posix_spawnp(&pid, program.c_str(), nullptr, &attr, argv_array, environ);
        } else {
            rc = posix_spawn(&pid, program.c_str(), nullptr, &attr, argv_array, environ);
        }
        posix_spawnattr_destroy(&attr);
        if (rc != 0) {
            std::fprintf(stderr, "cortex-pets: cannot start window program: %s\n", program.c_str());
            window_unavailable = true;
            return;
        }
        window_pid = pid;
        window_stopping = false;
        window_restart_pending = false;
        window_started_at = now;
    };

    auto reap_children = [&](double now) {
        int status = 0;
        while (true) {
            pid_t pid = waitpid(-1, &status, WNOHANG);
            if (pid <= 0) {
                if (pid < 0 && errno == EINTR)
                    continue;
                break;
            }
            if (pid != window_pid)
                continue;
            bool intentional = window_stopping;
            double ran = now - window_started_at;
            window_pid = -1;
            window_stopping = false;
            window_started_at = 0;
            if (intentional) {
                window_restart_pending = false;
                window_restart_at = 0;
                window_retry_delay = 0;
            } else if (window_wanted()) {
                if (ran >= 60.0)
                    window_retry_delay = 1.0;
                else
                    window_retry_delay = window_retry_delay <= 0 ? 1.0 : std::min(window_retry_delay * 2.0, 60.0);
                window_restart_at = now + window_retry_delay;
                window_restart_pending = true;
            } else {
                window_retry_delay = 0;
                window_restart_pending = false;
                window_restart_at = 0;
            }
        }
    };

    auto update_window = [&](double now) {
        bool wanted = window_wanted();
        if (wanted) {
            if (window_pid < 0) {
                if (window_unavailable)
                    return;
                if (window_restart_pending && now < window_restart_at)
                    return;
                start_window(now);
            }
        } else {
            window_restart_pending = false;
            window_restart_at = 0;
            window_retry_delay = 0;
            if (window_pid >= 0 && !window_stopping) {
                ::kill(window_pid, SIGTERM);
                window_stopping = true;
            }
        }
    };

    auto process_client_lines = [&](Client& client) {
        while (!client.dead) {
            std::size_t newline = client.input.find('\n');
            if (newline == std::string::npos) {
                if (client.input.size() > kMaxLine)
                    client.dead = true;
                break;
            }
            if (newline > kMaxLine) {
                client.dead = true;
                break;
            }
            std::string line = client.input.substr(0, newline);
            client.input.erase(0, newline + 1);
            if (line.empty())
                continue;
            nlohmann::json message = pets::parse_json_safe(line);
            if (!message.is_object())
                continue;
            double now = now_seconds();
            if (message.contains("command") && message["command"].is_string()) {
                std::string command = message["command"].get<std::string>();
                if (command == "subscribe") {
                    client.subscribed = true;
                    queue_line(client, pets::dump_safe(tracker.snapshot()));
                } else if (command == "status") {
                    queue_line(client, pets::dump_safe(tracker.snapshot()));
                } else if (command == "show" || command == "hide") {
                    std::string pet;
                    bool valid = true;
                    if (message.contains("pet")) {
                        if (!message["pet"].is_string())
                            valid = false;
                        else {
                            pet = message["pet"].get<std::string>();
                            if (!pet.empty() && pet != "claude" && pet != "cmd")
                                valid = false;
                        }
                    }
                    if (!valid)
                        continue;
                    if (command == "show")
                        tracker.show(pet);
                    else
                        tracker.hide(pet);
                    sync_changes(now);
                    queue_line(client, R"({"ok":true})");
                } else if (command == "minimize") {
                    if (!message.contains("pet") || !message["pet"].is_string())
                        continue;
                    std::string pet = message["pet"].get<std::string>();
                    if (pet != "claude" && pet != "cmd")
                        continue;
                    tracker.minimize(pet);
                    sync_changes(now);
                    queue_line(client, R"({"ok":true})");
                } else if (command == "size") {
                    if (!message.contains("size") || !message["size"].is_number_integer())
                        continue;
                    const auto& raw_size = message["size"];
                    int size = 0;
                    if (raw_size == 50)
                        size = 50;
                    else if (raw_size == 75)
                        size = 75;
                    else if (raw_size == 100)
                        size = 100;
                    else
                        continue;
                    std::string pet;
                    if (message.contains("pet")) {
                        if (!message["pet"].is_string())
                            continue;
                        pet = message["pet"].get<std::string>();
                        if (!pet.empty() && pet != "claude" && pet != "cmd")
                            continue;
                    }
                    tracker.set_size(pet, size);
                    sync_changes(now);
                    queue_line(client, R"({"ok":true})");
                }
            } else if (message.contains("source") && message["source"].is_string() && message.contains("event") &&
                       message["event"].is_string()) {
                tracker.handle_event(message, now);
                sync_changes(now);
            }
        }
    };

    auto read_client = [&](Client& client) {
        if (client.dead)
            return;
        bool eof = false;
        bool failed = false;
        char buffer[8192];
        while (true) {
            ssize_t got = ::recv(client.fd, buffer, sizeof(buffer), MSG_DONTWAIT);
            if (got > 0) {
                client.input.append(buffer, static_cast<std::size_t>(got));
                if (client.input.size() > kMaxLine + 1 && client.input.find('\n') == std::string::npos) {
                    client.dead = true;
                    return;
                }
                continue;
            }
            if (got == 0) {
                eof = true;
                break;
            }
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;
            failed = true;
            break;
        }
        process_client_lines(client);
        if (eof || failed)
            client.dead = true;
    };

    auto write_client = [&](Client& client) {
        if (client.dead)
            return;
        while (client.offset < client.output.size()) {
            ssize_t sent = ::send(client.fd, client.output.data() + client.offset, client.output.size() - client.offset,
                                  MSG_DONTWAIT | MSG_NOSIGNAL);
            if (sent > 0) {
                client.offset += static_cast<std::size_t>(sent);
                continue;
            }
            if (sent < 0 && errno == EINTR)
                continue;
            if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
                break;
            client.dead = true;
            return;
        }
        if (client.offset >= client.output.size()) {
            client.output.clear();
            client.offset = 0;
        } else if (client.offset > 65536) {
            client.output.erase(0, client.offset);
            client.offset = 0;
        }
    };

    auto drain_signals = [&]() {
        while (true) {
            signalfd_siginfo info;
            ssize_t got = ::read(signal_fd, &info, sizeof(info));
            if (got != static_cast<ssize_t>(sizeof(info)))
                break;
            if (info.ssi_signo == SIGTERM || info.ssi_signo == SIGINT)
                stop = true;
        }
    };

    while (!stop) {
        double now = now_seconds();
        if (tracker.needs_tick() && tracker.next_tick_at() <= now) {
            tracker.tick(now);
            sync_changes(now);
        }
        reap_children(now);
        update_window(now);
        close_dead_clients();

        double deadline = std::numeric_limits<double>::infinity();
        if (tracker.needs_tick())
            deadline = std::min(deadline, tracker.next_tick_at());
        if (window_wanted() && window_pid < 0 && window_restart_pending) {
            deadline = std::min(deadline, window_restart_at);
        }
        int timeout_ms = -1;
        if (std::isfinite(deadline)) {
            double delta = (deadline - now_seconds()) * 1000.0;
            timeout_ms = delta <= 0 ? 0 : static_cast<int>(std::ceil(delta));
        }

        std::vector<pollfd> fds;
        fds.reserve(clients.size() + 2);
        fds.push_back(pollfd{signal_fd, POLLIN, 0});
        fds.push_back(pollfd{listen_fd, POLLIN, 0});
        std::size_t polled_clients = clients.size();
        for (std::size_t i = 0; i < polled_clients; ++i) {
            short events = POLLIN;
            if (pending_bytes(clients[i]) > 0)
                events |= POLLOUT;
            fds.push_back(pollfd{clients[i].fd, events, 0});
        }
        int ready = ::poll(fds.data(), fds.size(), timeout_ms);
        if (ready < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (ready == 0)
            continue;
        if (fds[0].revents & POLLIN)
            drain_signals();
        for (std::size_t i = 0; i < polled_clients; ++i) {
            short revents = fds[2 + i].revents;
            if (revents == 0)
                continue;
            Client& client = clients[i];
            if (client.dead)
                continue;
            if (revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL))
                read_client(client);
            if (!client.dead && (revents & POLLOUT))
                write_client(client);
        }
        if (fds[1].revents & POLLIN) {
            while (true) {
                int fd = accept4(listen_fd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
                if (fd < 0) {
                    if (errno == EINTR)
                        continue;
                    break;
                }
                Client client;
                client.fd = fd;
                clients.push_back(std::move(client));
            }
        }
        close_dead_clients();
    }

    for (Client& client : clients) {
        if (client.fd >= 0)
            ::close(client.fd);
    }
    clients.clear();
    ::close(listen_fd);
    ::close(signal_fd);
    ::unlink(sock_path.c_str());
    if (window_pid >= 0) {
        ::kill(window_pid, SIGTERM);
        int status = 0;
        bool reaped = false;
        for (int i = 0; i < 100; ++i) {
            pid_t result = waitpid(window_pid, &status, WNOHANG);
            if (result == window_pid || (result < 0 && errno == ECHILD)) {
                reaped = true;
                break;
            }
            struct timespec pause {
                0, 10 * 1000 * 1000
            };
            nanosleep(&pause, nullptr);
        }
        if (!reaped) {
            ::kill(window_pid, SIGKILL);
            while (waitpid(window_pid, &status, 0) < 0 && errno == EINTR) {
            }
        }
        window_pid = -1;
    }
    if (tracker.take_state_changed())
        pets::save_state(pets::state_file(), tracker.persisted());
    return 0;
}

}
