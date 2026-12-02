#pragma once

#include "../ipc/json.hpp"
#include "config.hpp"
#include "result_cache.hpp"

#include <functional>
#include <lawnch/lawnch.h>
#include <string>

namespace Lawnch::Daemon {

struct DispatchResult {
  Ipc::Json::Value response;
  bool subscribe_client = false;
  bool stop_daemon = false;
};

using EventSink = std::function<void(const std::string &event_name,
                                     Ipc::Json::Value payload)>;

class Dispatcher {
public:
  Dispatcher(LawnchContext *ctx, DaemonOptions opts, RuntimeConfig &runtime,
             std::string active_config_path, EventSink event_sink = {});

  DispatchResult dispatch(const Ipc::Json::Value &req);
  void clear_cache() { cache_.clear(); }

private:
  DispatchResult handle_query(const Ipc::Json::Value &req);
  DispatchResult handle_query_submenu(const Ipc::Json::Value &req);
  DispatchResult handle_activate(const Ipc::Json::Value &req);
  DispatchResult handle_activate_id(const Ipc::Json::Value &req);
  DispatchResult handle_module_install(const Ipc::Json::Value &req);
  DispatchResult handle_module_uninstall(const Ipc::Json::Value &req);

  LawnchContext *ctx_ = nullptr;
  DaemonOptions opts_;
  RuntimeConfig &runtime_;
  std::string active_config_path_;
  EventSink event_sink_;
  ResultCache cache_;
};

} // namespace Lawnch::Daemon
