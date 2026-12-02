#include "socket_client.hpp"
#include "../ipc/socket_io.hpp"

#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <utility>

namespace Lawnch::Cli {

namespace {

struct FdGuard {
  int fd = -1;
  ~FdGuard() {
    if (fd >= 0)
      ::close(fd);
  }
};

} // namespace

SocketClient::SocketClient(std::string socket_path)
    : socket_path_(socket_path.empty() ? Ipc::default_socket_path()
                                       : std::move(socket_path)) {}

int SocketClient::connect_socket() const {
  int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) {
    throw std::runtime_error("Failed to create socket: " +
                             std::string(std::strerror(errno)));
  }

  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  if (socket_path_.size() >= sizeof(addr.sun_path)) {
    ::close(fd);
    throw std::runtime_error("Socket path too long: " + socket_path_);
  }
  std::strncpy(addr.sun_path, socket_path_.c_str(), sizeof(addr.sun_path) - 1);

  if (::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
    int err = errno;
    ::close(fd);
    throw std::runtime_error("Cannot connect to lawnchd at '" + socket_path_ +
                             "': " + std::strerror(err));
  }
  return fd;
}

Ipc::Json::Value SocketClient::request(const Ipc::Json::Value &req) const {
  FdGuard guard{connect_socket()};
  if (!Ipc::write_line(guard.fd, req.dump(false))) {
    throw std::runtime_error("Failed to send request to lawnchd");
  }

  std::string carry;
  std::string line;
  if (!Ipc::read_line(guard.fd, carry, line)) {
    throw std::runtime_error("lawnchd closed connection without responding");
  }

  return Ipc::Json::parse(line);
}

void SocketClient::subscribe(
    const std::function<void(const Ipc::Json::Value &)> &on_event) const {
  FdGuard guard{connect_socket()};

  Ipc::Json::Value sub = Ipc::Json::Value::object();
  sub.set("cmd", "subscribe");
  if (!Ipc::write_line(guard.fd, sub.dump(false))) {
    throw std::runtime_error("Failed to send subscribe request to lawnchd");
  }

  std::string carry;
  std::string ack_line;
  if (!Ipc::read_line(guard.fd, carry, ack_line)) {
    throw std::runtime_error("lawnchd closed connection during subscribe");
  }
  Ipc::Json::Value ack = Ipc::Json::parse(ack_line);
  if (!ack.get_bool("ok", false)) {
    throw std::runtime_error(ack.get_string("error", "Subscribe rejected"));
  }

  std::string event_line;
  while (Ipc::read_line(guard.fd, carry, event_line)) {
    if (event_line.empty())
      continue;
    on_event(Ipc::Json::parse(event_line));
  }
}

} // namespace Lawnch::Cli
