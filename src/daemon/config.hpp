#pragma once

#include <lawnch/lawnch.h>

#include <string>
#include <utility>
#include <vector>

namespace Lawnch::Daemon {

struct LaunchPolicy {
  std::string terminal = "auto";
  std::string terminal_flag = "-e";
  std::vector<std::string> wrapper;
};

struct RoutingPolicy {
  std::vector<std::string> default_modules;
  std::vector<std::string> forced_modules;
  // Sorted longest-trigger-first at load time.
  std::vector<std::pair<std::string, std::string>> triggers;
};

struct DaemonOptions {
  std::string config_path;
  std::string merge_config_path;
  std::string socket_path;
  std::string client_id = "lawnchd";
  std::string state_dir;
  std::string cache_dir;
  std::string state_db_path;
  std::string cache_db_path;
  std::vector<std::string> module_dirs;

  bool resolve_icons = true;
  bool resolve_icons_overridden = false;
  bool verbose = false;
  bool print_logs = false;
};

struct RuntimeConfig {
  LaunchPolicy launch;
  RoutingPolicy routing;
  bool enable_history = true;
  int history_max_size = 100;
  bool enable_pins = true;
  int results_limit = 50;
};

std::string resolve_default_config_path(const std::string &explicit_path);

bool apply_toml_bootstrap(const std::string &path, DaemonOptions &opts,
                          bool cli_client_id_set, bool cli_socket_set);

bool load_toml_runtime(LawnchContext *ctx, const std::string &path,
                       const DaemonOptions &opts, RuntimeConfig &runtime,
                       bool reset);

} // namespace Lawnch::Daemon
