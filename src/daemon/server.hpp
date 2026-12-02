#pragma once

#include "../ipc/json.hpp"
#include "dispatcher.hpp"

#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace Lawnch::Daemon {

class Server {
public:
  Server(std::string socket_path, Dispatcher &dispatcher);
  ~Server();

  Server(const Server &) = delete;
  Server &operator=(const Server &) = delete;

  void run();
  void request_stop();
  void push_event(const std::string &event_name, Ipc::Json::Value payload);

  const std::string &socket_path() const noexcept { return socket_path_; }

private:
  struct ClientConn {
    int fd = -1;
    bool subscribed = false;
    std::string read_buf;
  };

  struct QueuedEvent {
    std::string name;
    Ipc::Json::Value payload;
  };

  void setup_socket();
  void setup_signals();
  void accept_clients();
  bool handle_client_readable(size_t index);
  bool process_line(ClientConn &client, const std::string &line);
  void close_client(size_t index);
  void flush_events();

  std::string socket_path_;
  std::string lock_path_;
  Dispatcher &dispatcher_;

  int lock_fd_ = -1;
  int listen_fd_ = -1;
  int wakeup_fd_ = -1;
  int signal_fds_[2] = {-1, -1};
  bool running_ = true;

  std::vector<ClientConn> clients_;
  std::mutex event_mutex_;
  std::deque<QueuedEvent> pending_events_;
};

} // namespace Lawnch::Daemon
