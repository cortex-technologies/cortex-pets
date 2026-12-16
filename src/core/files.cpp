#include "core/files.hpp"

#include <cerrno>
#include <cstdint>
#include <fstream>
#include <sstream>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace pets {

namespace {

bool write_all(int fd, const std::string& content) {
    std::size_t offset = 0;
    while (offset < content.size()) {
        ssize_t written = ::write(fd, content.data() + offset, content.size() - offset);
        if (written < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        offset += static_cast<std::size_t>(written);
    }
    return true;
}

}

std::optional<std::string> read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

bool write_file_atomic(const std::filesystem::path& path, const std::string& content, mode_t mode) {
    std::error_code ec;
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec)
            return false;
    }
    static std::uint64_t counter = 0;
    ++counter;
    std::filesystem::path temp = path;
    temp += ".tmp." + std::to_string(static_cast<long>(::getpid())) + "." + std::to_string(counter);
    int fd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode);
    if (fd < 0)
        return false;
    bool ok = write_all(fd, content);
    if (ok)
        ok = ::fchmod(fd, mode) == 0;
    if (ok)
        ok = ::fsync(fd) == 0;
    if (::close(fd) != 0)
        ok = false;
    if (!ok) {
        ::unlink(temp.c_str());
        return false;
    }
    if (::rename(temp.c_str(), path.c_str()) != 0) {
        ::unlink(temp.c_str());
        return false;
    }
    return true;
}

}
