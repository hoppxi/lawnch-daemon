#pragma once

#include "config.hpp"

#include <lawnch/lawnch.h>
#include <memory>
#include <string>

namespace Lawnch::Daemon {

class Server;

class Application {
public:
  int run(int argc, char **argv);

private:
  bool parse_args(int argc, char **argv, int &exit_code);
  void setup_logging() const;
  void create_context();

  DaemonOptions opts_;
  RuntimeConfig runtime_;
  std::string resolved_config_path_;
  bool cli_client_id_set_ = false;
  bool cli_socket_set_ = false;

  std::unique_ptr<LawnchContext, decltype(&lawnch_destroy)> ctx_{
      nullptr, &lawnch_destroy};
  Server *active_server_ = nullptr;
};

} // namespace Lawnch::Daemon
