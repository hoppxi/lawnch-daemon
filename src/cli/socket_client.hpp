#pragma once

#include "../ipc/json.hpp"

#include <functional>
#include <string>

namespace Lawnch::Cli {

class SocketClient {
public:
  explicit SocketClient(std::string socket_path = "");

  Ipc::Json::Value request(const Ipc::Json::Value &req) const;
  void subscribe(
      const std::function<void(const Ipc::Json::Value &)> &on_event) const;

private:
  int connect_socket() const;

  std::string socket_path_;
};

} // namespace Lawnch::Cli
