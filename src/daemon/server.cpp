#include "server.hpp"
#include "../ipc/socket_io.hpp"
#include "logger.hpp"

#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <poll.h>
#include <stdexcept>
#include <sys/eventfd.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <utility>

namespace fs = std::filesystem;

namespace Lawnch::Daemon {

namespace {

constexpr size_t kMaxLineBytes = 4 * 1024 * 1024;
int g_signal_write_fd = -1;

void handle_signal(int) {
  if (g_signal_write_fd >= 0) {
    uint8_t byte = 1;
    ssize_t ignored = ::write(g_signal_write_fd, &byte, sizeof(byte));
    (void)ignored;
  }
}

} // namespace

Server::Server(std::string socket_path, Dispatcher &dispatcher)
    : socket_path_(socket_path.empty() ? Ipc::default_socket_path()
                                       : std::move(socket_path)),
      dispatcher_(dispatcher) {
  wakeup_fd_ = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
  if (wakeup_fd_ < 0) {
    throw std::runtime_error("Failed to create wakeup eventfd: " +
                             std::string(std::strerror(errno)));
  }
  setup_signals();
  setup_socket();
}

Server::~Server() {
  for (auto &c : clients_) {
    if (c.fd >= 0)
      ::close(c.fd);
  }
  clients_.clear();

  if (listen_fd_ >= 0) {
    ::close(listen_fd_);
    listen_fd_ = -1;
  }
  if (!socket_path_.empty()) {
    std::error_code ec;
    fs::remove(socket_path_, ec);
  }
  if (lock_fd_ >= 0) {
    ::close(lock_fd_);
    lock_fd_ = -1;
  }
  if (!lock_path_.empty()) {
    std::error_code ec;
    fs::remove(lock_path_, ec);
  }
  if (wakeup_fd_ >= 0) {
    ::close(wakeup_fd_);
    wakeup_fd_ = -1;
  }

  g_signal_write_fd = -1;
  if (signal_fds_[0] >= 0) {
    ::close(signal_fds_[0]);
    signal_fds_[0] = -1;
  }
  if (signal_fds_[1] >= 0) {
    ::close(signal_fds_[1]);
    signal_fds_[1] = -1;
  }
}

void Server::setup_signals() {
  std::signal(SIGPIPE, SIG_IGN);

  if (::pipe2(signal_fds_, O_NONBLOCK | O_CLOEXEC) != 0) {
    throw std::runtime_error("Failed to create signal pipe: " +
                             std::string(std::strerror(errno)));
  }

  g_signal_write_fd = signal_fds_[1];
  struct sigaction sa{};
  sa.sa_handler = handle_signal;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_RESTART;
  ::sigaction(SIGINT, &sa, nullptr);
  ::sigaction(SIGTERM, &sa, nullptr);
}

void Server::setup_socket() {
  lock_path_ = socket_path_ + ".lock";

  fs::path sock_parent = fs::path(socket_path_).parent_path();
  if (!sock_parent.empty()) {
    std::error_code ec;
    fs::create_directories(sock_parent, ec);
  }

  lock_fd_ = ::open(lock_path_.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0666);
  if (lock_fd_ < 0) {
    throw std::runtime_error("Failed to open daemon lock file '" + lock_path_ +
                             "': " + std::strerror(errno));
  }
  if (::flock(lock_fd_, LOCK_EX | LOCK_NB) != 0) {
    throw std::runtime_error("Another lawnchd instance is already running on " +
                             socket_path_);
  }

  listen_fd_ =
      ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  if (listen_fd_ < 0) {
    throw std::runtime_error("Failed to create UNIX socket: " +
                             std::string(std::strerror(errno)));
  }

  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  if (socket_path_.size() >= sizeof(addr.sun_path)) {
    throw std::runtime_error("Socket path too long: " + socket_path_);
  }
  std::strncpy(addr.sun_path, socket_path_.c_str(), sizeof(addr.sun_path) - 1);

  std::error_code ec;
  fs::remove(socket_path_, ec);

  if (::bind(listen_fd_, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) !=
      0) {
    throw std::runtime_error("Failed to bind UNIX socket '" + socket_path_ +
                             "': " + std::strerror(errno));
  }

  if (::listen(listen_fd_, 32) != 0) {
    throw std::runtime_error("Failed to listen on UNIX socket '" +
                             socket_path_ + "': " + std::strerror(errno));
  }
}

void Server::request_stop() { running_ = false; }

void Server::push_event(const std::string &event_name,
                        Ipc::Json::Value payload) {
  {
    std::lock_guard<std::mutex> lock(event_mutex_);
    if (pending_events_.size() >= 256)
      pending_events_.pop_front();
    pending_events_.push_back({event_name, std::move(payload)});
  }
  if (wakeup_fd_ >= 0) {
    uint64_t val = 1;
    ssize_t ignored = ::write(wakeup_fd_, &val, sizeof(val));
    (void)ignored;
  }
}

void Server::accept_clients() {
  while (true) {
    int cfd =
        ::accept4(listen_fd_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (cfd < 0) {
      if (errno == EAGAIN || errno == EWOULDBLOCK)
        break;
      if (errno == EINTR)
        continue;
      break;
    }
    ClientConn conn;
    conn.fd = cfd;
    clients_.push_back(std::move(conn));
  }
}

bool Server::process_line(ClientConn &client, const std::string &line) {
  if (line.empty())
    return true;

  Ipc::Json::Value resp;
  bool should_subscribe = false;
  bool should_stop = false;

  try {
    Ipc::Json::Value req = Ipc::Json::parse(line);
    DispatchResult result = dispatcher_.dispatch(req);
    resp = std::move(result.response);
    should_subscribe = result.subscribe_client;
    should_stop = result.stop_daemon;
  } catch (const std::exception &e) {
    resp = Ipc::Json::Value::object();
    resp.set("ok", false);
    resp.set("error", std::string("Invalid JSON request: ") + e.what());
  }

  if (!Ipc::write_line(client.fd, resp.dump(false))) {
    return false;
  }

  if (should_subscribe)
    client.subscribed = true;
  if (should_stop)
    running_ = false;
  return true;
}

bool Server::handle_client_readable(size_t index) {
  auto &client = clients_[index];
  char buf[4096];

  while (true) {
    ssize_t n = ::recv(client.fd, buf, sizeof(buf), 0);
    if (n > 0) {
      if (client.read_buf.size() + static_cast<size_t>(n) > kMaxLineBytes) {
        Ipc::Json::Value err = Ipc::Json::Value::object();
        err.set("ok", false);
        err.set("error", "Request exceeds maximum line length");
        Ipc::write_line(client.fd, err.dump(false));
        return false;
      }
      client.read_buf.append(buf, static_cast<size_t>(n));
    } else if (n == 0) {
      if (!client.read_buf.empty())
        process_line(client, client.read_buf);
      return false;
    } else {
      if (errno == EINTR)
        continue;
      if (errno == EAGAIN || errno == EWOULDBLOCK)
        break;
      return false;
    }
  }

  size_t pos = 0;
  while (true) {
    size_t nl = client.read_buf.find('\n', pos);
    if (nl == std::string::npos)
      break;
    std::string line = client.read_buf.substr(pos, nl - pos);
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    pos = nl + 1;
    if (!process_line(client, line))
      return false;
  }
  if (pos > 0)
    client.read_buf.erase(0, pos);
  return true;
}

void Server::close_client(size_t index) {
  if (clients_[index].fd >= 0) {
    ::close(clients_[index].fd);
  }
  clients_.erase(clients_.begin() + static_cast<std::ptrdiff_t>(index));
}

void Server::flush_events() {
  uint64_t val = 0;
  while (::read(wakeup_fd_, &val, sizeof(val)) > 0) {
  }

  std::deque<QueuedEvent> events;
  {
    std::lock_guard<std::mutex> lock(event_mutex_);
    events.swap(pending_events_);
  }

  for (auto &ev : events) {
    Ipc::Json::Value msg = Ipc::Json::Value::object();
    msg.set("event", ev.name);
    msg.set("data", std::move(ev.payload));
    std::string serialized = msg.dump(false);

    for (size_t i = 0; i < clients_.size();) {
      if (clients_[i].subscribed &&
          !Ipc::write_line(clients_[i].fd, serialized)) {
        close_client(i);
      } else {
        ++i;
      }
    }
  }
}

void Server::run() {
  Logger::log("Server", Logger::LogLevel::INFO,
              "Listening on " + socket_path_);

  while (running_) {
    std::vector<pollfd> fds;
    fds.reserve(3 + clients_.size());
    fds.push_back({signal_fds_[0], POLLIN, 0});
    fds.push_back({wakeup_fd_, POLLIN, 0});
    fds.push_back({listen_fd_, POLLIN, 0});
    for (const auto &c : clients_) {
      fds.push_back({c.fd, POLLIN, 0});
    }

    int ret = ::poll(fds.data(), fds.size(), -1);
    if (ret < 0) {
      if (errno == EINTR)
        continue;
      break;
    }

    if (fds[0].revents & POLLIN) {
      uint8_t b = 0;
      while (::read(signal_fds_[0], &b, sizeof(b)) > 0) {
      }
      running_ = false;
      break;
    }

    if (fds[1].revents & POLLIN) {
      flush_events();
    }

    if (fds[2].revents & POLLIN) {
      accept_clients();
    }

    for (size_t i = clients_.size(); i-- > 0;) {
      short re = fds[3 + i].revents;
      if (re & (POLLERR | POLLHUP | POLLNVAL)) {
        if (re & POLLIN)
          handle_client_readable(i);
        close_client(i);
      } else if (re & POLLIN) {
        if (!handle_client_readable(i))
          close_client(i);
      }
    }
  }
}

} // namespace Lawnch::Daemon
