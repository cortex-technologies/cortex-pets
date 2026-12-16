#pragma once
#include <optional>
#include <string>

namespace pets {

int connect_unix_socket(const std::string& path, int timeout_ms);
bool socket_send_line(int fd, const std::string& line, int timeout_ms);
std::optional<std::string> socket_read_line(int fd, int timeout_ms, std::size_t max_bytes = 1024 * 1024);
void socket_close(int fd);

} // namespace pets
