#include "socket_io.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <sys/socket.h>
#include <unistd.h>

namespace Lawnch::Ipc {

std::string default_socket_path() {
  const char *runtime = std::getenv("XDG_RUNTIME_DIR");
  std::string base = (runtime && *runtime) ? runtime : "/tmp";
  return base + "/lawnchd.sock";
}

bool write_all(int fd, const std::string &data) {
  size_t sent = 0;
  int again_retries = 0;
  constexpr int kMaxAgainRetries = 500;
  while (sent < data.size()) {
    ssize_t n =
        ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
    if (n > 0) {
      sent += static_cast<size_t>(n);
      again_retries = 0;
    } else if (n < 0 && errno == EINTR) {
      continue;
    } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      if (++again_retries > kMaxAgainRetries)
        return false;
      ::usleep(100);
      continue;
    } else {
      return false;
    }
  }
  return true;
}

bool write_line(int fd, const std::string &line) {
  return write_all(fd, line + "\n");
}

bool read_line(int fd, std::string &carry, std::string &out_line) {
  while (true) {
    size_t nl = carry.find('\n');
    if (nl != std::string::npos) {
      out_line = carry.substr(0, nl);
      if (!out_line.empty() && out_line.back() == '\r')
        out_line.pop_back();
      carry.erase(0, nl + 1);
      return true;
    }

    char buf[4096];
    ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
    if (n > 0) {
      carry.append(buf, static_cast<size_t>(n));
    } else if (n == 0) {
      if (!carry.empty()) {
        out_line = std::move(carry);
        carry.clear();
        return true;
      }
      return false;
    } else {
      if (errno == EINTR)
        continue;
      throw std::runtime_error("Socket read failed: " +
                               std::string(std::strerror(errno)));
    }
  }
}

} // namespace Lawnch::Ipc
