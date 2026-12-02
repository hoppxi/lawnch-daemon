#include "dispatcher.hpp"
#include "router.hpp"
#include "terminal.hpp"

#include <memory>
#include <utility>
#include <vector>

namespace Lawnch::Daemon {

using JsonVal = Ipc::Json::Value;

namespace {

struct ModuleInfoSetGuard {
  LawnchModuleInfoSet set{nullptr, 0};
  ~ModuleInfoSetGuard() { lawnch_module_info_free(&set); }
};

struct PinSetGuard {
  LawnchPinSet set{nullptr, 0};
  ~PinSetGuard() { lawnch_pins_free(&set); }
};

struct ActivationGuard {
  LawnchActivationResult act{LAWNCH_ACTIVATE_DONE,
                             nullptr,
                             {false, nullptr, nullptr, nullptr},
                             nullptr};
  ~ActivationGuard() { lawnch_activation_result_free(&act); }
};

struct InstallReportGuard {
  LawnchInstallReport rep{};
  ~InstallReportGuard() { lawnch_install_report_free(&rep); }
};

struct CStrGuard {
  char *ptr = nullptr;
  ~CStrGuard() { lawnch_free_string(ptr); }
};

JsonVal make_ok() {
  JsonVal v = JsonVal::object();
  v.set("ok", true);
  return v;
}

JsonVal make_error(const std::string &msg, LawnchStatus status = LAWNCH_OK) {
  JsonVal v = JsonVal::object();
  v.set("ok", false);
  v.set("error", msg);
  if (status != LAWNCH_OK) {
    v.set("status", lawnch_status_string(status));
    v.set("status_code", static_cast<int>(status));
  }
  return v;
}

JsonVal status_error(LawnchStatus st, const std::string &fallback) {
  const char *err = lawnch_last_error();
  return make_error(err && *err ? std::string(err) : fallback, st);
}

const char *action_kind_str(LawnchActionKind kind) {
  switch (kind) {
  case LAWNCH_ACTION_NONE:
    return "none";
  case LAWNCH_ACTION_EXEC:
    return "exec";
  case LAWNCH_ACTION_SHELL:
    return "shell";
  case LAWNCH_ACTION_CALLBACK:
    return "callback";
  case LAWNCH_ACTION_CUSTOM:
    return "custom";
  }
  return "none";
}

const char *activate_outcome_str(LawnchActivateOutcome outcome) {
  switch (outcome) {
  case LAWNCH_ACTIVATE_DONE:
    return "done";
  case LAWNCH_ACTIVATE_KEEP_OPEN:
    return "keep_open";
  case LAWNCH_ACTIVATE_REQUERY:
    return "requery";
  case LAWNCH_ACTIVATE_SUBMENU:
    return "submenu";
  case LAWNCH_ACTIVATE_ERROR:
    return "error";
  }
  return "done";
}

const char *install_outcome_str(LawnchInstallOutcome outcome) {
  switch (outcome) {
  case LAWNCH_INSTALL_NONE:
    return "none";
  case LAWNCH_INSTALL_INSTALLED:
    return "installed";
  case LAWNCH_INSTALL_UPDATED:
    return "updated";
  case LAWNCH_INSTALL_DOWNGRADED:
    return "downgraded";
  }
  return "none";
}

JsonVal serialize_submenu(const LawnchSubmenuRef &sub) {
  if (!sub.valid)
    return JsonVal(nullptr);
  JsonVal obj = JsonVal::object();
  obj.set("valid", true);
  obj.set("module_id", sub.module_id ? sub.module_id : "");
  obj.set("submenu_kind", sub.submenu_kind ? sub.submenu_kind : "");
  obj.set("token", sub.token ? sub.token : "");
  return obj;
}

JsonVal serialize_action(const LawnchAction &act) {
  JsonVal obj = JsonVal::object();
  obj.set("kind", action_kind_str(act.kind));
  if (act.kind == LAWNCH_ACTION_EXEC) {
    JsonVal argv = JsonVal::array();
    if (act.argv) {
      for (size_t i = 0; i < act.argc; ++i) {
        if (act.argv[i])
          argv.push(act.argv[i]);
      }
    }
    obj.set("argv", std::move(argv));
    obj.set("working_dir",
            act.working_dir ? JsonVal(act.working_dir) : JsonVal(nullptr));
    obj.set("in_terminal", act.in_terminal);
    obj.set("replace_process", act.replace_process);
  } else if (act.kind == LAWNCH_ACTION_SHELL) {
    obj.set("shell_command", act.shell_command ? act.shell_command : "");
  } else if (act.kind == LAWNCH_ACTION_CALLBACK) {
    obj.set("action_token", act.action_token ? act.action_token : "");
  } else if (act.kind == LAWNCH_ACTION_CUSTOM) {
    obj.set("custom_kind", act.custom_kind ? act.custom_kind : "");
    obj.set("custom_payload", act.custom_payload ? act.custom_payload : "");
  }
  return obj;
}

JsonVal serialize_results(const LawnchResultSet &rs, uint64_t query_id) {
  JsonVal arr = JsonVal::array();
  for (size_t i = 0; i < rs.count; ++i) {
    const auto &r = rs.items[i];
    JsonVal obj = JsonVal::object();
    obj.set("result_token", std::to_string(query_id) + ":" + std::to_string(i));
    obj.set("module_id", r.module_id ? r.module_id : "");
    obj.set("item_id", r.item_id ? r.item_id : "");
    obj.set("name", r.name ? r.name : "");
    obj.set("comment", r.comment ? r.comment : "");
    obj.set("icon", r.icon ? r.icon : "");
    obj.set("icon_path", r.icon_path ? JsonVal(r.icon_path) : JsonVal(nullptr));
    obj.set("category", r.category ? r.category : "");
    obj.set("preview_image",
            r.preview_image ? JsonVal(r.preview_image) : JsonVal(nullptr));
    obj.set("score", r.score);
    obj.set("track_history", r.track_history);
    obj.set("is_pinned", r.is_pinned);
    obj.set("action", serialize_action(r.action));
    obj.set("submenu", serialize_submenu(r.submenu));
    arr.push(std::move(obj));
  }
  return arr;
}

JsonVal serialize_module(const LawnchModuleInfo &m) {
  JsonVal obj = JsonVal::object();
  obj.set("id", m.id ? m.id : "");
  obj.set("name", m.name ? m.name : "");
  obj.set("description", m.description ? m.description : "");
  obj.set("version", m.version ? m.version : "");
  obj.set("author", m.author ? m.author : "");
  obj.set("url", m.url ? m.url : "");
  obj.set("so_path", m.so_path ? m.so_path : "");
  obj.set("api_version", m.api_version);
  obj.set("enabled", m.enabled);
  obj.set("loaded", m.loaded);
  obj.set("abi_compatible", m.abi_compatible);
  return obj;
}

JsonVal serialize_activation(const LawnchActivationResult &act) {
  JsonVal resp = make_ok();
  resp.set("outcome", activate_outcome_str(act.outcome));
  resp.set("new_query",
           act.new_query ? JsonVal(act.new_query) : JsonVal(nullptr));
  resp.set("submenu", serialize_submenu(act.submenu));
  resp.set("message", act.message ? JsonVal(act.message) : JsonVal(nullptr));
  return resp;
}

} // namespace

Dispatcher::Dispatcher(LawnchContext *ctx, DaemonOptions opts,
                       RuntimeConfig &runtime, std::string active_config_path,
                       EventSink event_sink)
    : ctx_(ctx), opts_(std::move(opts)), runtime_(runtime),
      active_config_path_(std::move(active_config_path)),
      event_sink_(std::move(event_sink)) {}

DispatchResult Dispatcher::handle_query(const JsonVal &req) {
  DispatchResult res;
  std::string term = req.get_string("term");
  std::string explicit_mod = req.get_string("module");
  std::vector<std::string> explicit_mods;
  if (const JsonVal *arr = req.find("modules"); arr && arr->is_array()) {
    explicit_mods = arr->as_string_list();
  }
  bool expand_triggers = req.get_bool("expand_triggers", true);

  QueryRoute route = resolve_query_route(explicit_mod, explicit_mods, term,
                                         expand_triggers, runtime_.routing);

  LawnchResultSet raw_rs{nullptr, 0};
  LawnchStatus st = LAWNCH_OK;

  if (route.modules.empty()) {
    st = lawnch_query(ctx_, nullptr, route.effective_term.c_str(), &raw_rs);
  } else if (route.modules.size() == 1) {
    st = lawnch_query(ctx_, route.modules.front().c_str(),
                      route.effective_term.c_str(), &raw_rs);
  } else {
    std::vector<const char *> ptrs;
    ptrs.reserve(route.modules.size());
    for (const auto &id : route.modules)
      ptrs.push_back(id.c_str());
    st = lawnch_query_many(ctx_, ptrs.data(), ptrs.size(),
                           route.effective_term.c_str(), &raw_rs);
  }

  auto snapshot = std::make_shared<ResultSnapshot>(raw_rs);
  if (st != LAWNCH_OK) {
    res.response = status_error(st, "Query failed");
    return res;
  }

  uint64_t qid = cache_.store(snapshot);
  res.response = make_ok();
  res.response.set("query_id", qid);
  res.response.set("query", route.effective_term);
  if (!route.matched_trigger.empty()) {
    res.response.set("matched_trigger", route.matched_trigger);
  }
  JsonVal mods_arr = JsonVal::array();
  for (const auto &id : route.modules)
    mods_arr.push(id);
  res.response.set("modules", std::move(mods_arr));
  res.response.set("results", serialize_results(snapshot->raw(), qid));
  return res;
}

DispatchResult Dispatcher::handle_query_submenu(const JsonVal &req) {
  DispatchResult res;
  std::string module_id = req.get_string("module_id");
  std::string submenu_kind = req.get_string("submenu_kind");
  std::string token = req.get_string("token");
  std::string term = req.get_string("term");

  if (module_id.empty() || token.empty()) {
    res.response = make_error("Requires 'module_id' and 'token' fields",
                              LAWNCH_ERR_INVALID_ARG);
    return res;
  }

  LawnchSubmenuRef ref{};
  ref.valid = true;
  ref.module_id = module_id.c_str();
  ref.submenu_kind = submenu_kind.empty() ? nullptr : submenu_kind.c_str();
  ref.token = token.c_str();

  LawnchResultSet raw_rs{nullptr, 0};
  LawnchStatus st = lawnch_query_submenu(ctx_, &ref, term.c_str(), &raw_rs);
  auto snapshot = std::make_shared<ResultSnapshot>(raw_rs);
  if (st != LAWNCH_OK) {
    res.response = status_error(st, "Submenu query failed");
    return res;
  }

  uint64_t qid = cache_.store(snapshot);
  res.response = make_ok();
  res.response.set("query_id", qid);
  res.response.set("module_id", module_id);
  res.response.set("submenu_kind", submenu_kind);
  res.response.set("token", token);
  res.response.set("query", term);
  res.response.set("results", serialize_results(snapshot->raw(), qid));
  return res;
}

DispatchResult Dispatcher::handle_activate(const JsonVal &req) {
  DispatchResult res;
  std::shared_ptr<ResultSnapshot> keep_alive;
  const LawnchResult *target = nullptr;

  std::string tok = req.get_string("result_token");
  if (!tok.empty()) {
    target = cache_.lookup(tok, keep_alive);
  } else if (req.find("query_id") && req.find("index")) {
    uint64_t qid = static_cast<uint64_t>(req.get_int("query_id", 0));
    size_t idx = static_cast<size_t>(req.get_int("index", 0));
    target = cache_.lookup(qid, idx, keep_alive);
  }

  if (!target) {
    res.response = make_error(
        "Result token expired or unknown (re-query or use activate-id)",
        LAWNCH_ERR_INVALID_ARG);
    return res;
  }

  bool record_history = req.get_bool("record_history", false);

  if (target->action.kind == LAWNCH_ACTION_CUSTOM) {
    res.response = make_ok();
    res.response.set("outcome", "custom");
    res.response.set("action", serialize_action(target->action));
    if (record_history && target->module_id && target->item_id) {
      lawnch_record_usage(ctx_, target->module_id, target->item_id);
    }
    return res;
  }

  if (target->action.kind == LAWNCH_ACTION_EXEC &&
      (target->action.in_terminal || !runtime_.launch.wrapper.empty())) {
    std::string err;
    if (!TerminalRunner::spawn_exec(target->action, runtime_.launch, err)) {
      res.response = make_error(err, LAWNCH_ERR_EXEC_FAILED);
      return res;
    }
    if (record_history && target->module_id && target->item_id) {
      lawnch_record_usage(ctx_, target->module_id, target->item_id);
    }
    res.response = make_ok();
    res.response.set("outcome", "done");
    res.response.set("new_query", JsonVal(nullptr));
    res.response.set("submenu", JsonVal(nullptr));
    res.response.set("message", JsonVal(nullptr));
    return res;
  }

  ActivationGuard act;
  LawnchStatus st = lawnch_activate(ctx_, target, &act.act);
  if (st != LAWNCH_OK) {
    res.response = status_error(st, "Activation failed");
    return res;
  }

  if (record_history && target->module_id && target->item_id) {
    lawnch_record_usage(ctx_, target->module_id, target->item_id);
  }

  res.response = serialize_activation(act.act);
  return res;
}

DispatchResult Dispatcher::handle_activate_id(const JsonVal &req) {
  DispatchResult res;
  std::string module_id = req.get_string("module_id");
  std::string item_id = req.get_string("item_id");
  std::string action_token = req.get_string("action_token");

  if (module_id.empty() || item_id.empty()) {
    res.response = make_error("Requires 'module_id' and 'item_id' fields",
                              LAWNCH_ERR_INVALID_ARG);
    return res;
  }

  ActivationGuard act;
  LawnchStatus st = lawnch_activate_id(ctx_, module_id.c_str(), item_id.c_str(),
                                       action_token.c_str(), &act.act);
  if (st != LAWNCH_OK) {
    res.response = status_error(st, "Activation failed");
    return res;
  }

  if (req.get_bool("record_history", false)) {
    lawnch_record_usage(ctx_, module_id.c_str(), item_id.c_str());
  }

  res.response = serialize_activation(act.act);
  return res;
}

DispatchResult Dispatcher::handle_module_install(const JsonVal &req) {
  DispatchResult res;
  std::string so_path = req.get_string("so_path");
  if (so_path.empty())
    so_path = req.get_string("path");
  if (so_path.empty())
    so_path = req.get_string("source");
  if (so_path.empty()) {
    res.response =
        make_error("Missing 'so_path' field", LAWNCH_ERR_INVALID_ARG);
    return res;
  }

  std::string install_dir = req.get_string("install_dir");
  uint32_t flags = LAWNCH_INSTALL_DEFAULT;
  if (req.get_bool("overwrite", false))
    flags |= LAWNCH_INSTALL_OVERWRITE;
  if (req.get_bool("no_link_verify", false))
    flags |= LAWNCH_INSTALL_NO_LINK_VERIFY;
  if (req.get_bool("load_after", false))
    flags |= LAWNCH_INSTALL_LOAD_AFTER;
  if (req.get_bool("rollback_on_fail", false))
    flags |= LAWNCH_INSTALL_ROLLBACK_ON_FAIL;
  if (req.get_bool("strict_metadata", false))
    flags |= LAWNCH_INSTALL_STRICT_METADATA;

  cache_.clear();
  InstallReportGuard rep;
  LawnchStatus st = lawnch_module_install(
      ctx_, so_path.c_str(),
      install_dir.empty() ? nullptr : install_dir.c_str(), flags, &rep.rep);
  if (st != LAWNCH_OK) {
    res.response = status_error(st, "Module installation failed");
    return res;
  }

  res.response = make_ok();
  res.response.set("outcome", install_outcome_str(rep.rep.outcome));
  res.response.set("module_id", rep.rep.module_id ? rep.rep.module_id : "");
  res.response.set("installed_path",
                   rep.rep.installed_path ? rep.rep.installed_path : "");
  res.response.set("previous_version", rep.rep.previous_version
                                           ? JsonVal(rep.rep.previous_version)
                                           : JsonVal(nullptr));
  res.response.set("new_version",
                   rep.rep.new_version ? rep.rep.new_version : "");
  res.response.set("metadata_changed", rep.rep.metadata_changed);
  res.response.set("restart_required", rep.rep.restart_required);
  res.response.set("warning", rep.rep.warning ? JsonVal(rep.rep.warning)
                                              : JsonVal(nullptr));

  if (event_sink_) {
    JsonVal ev = JsonVal::object();
    ev.set("module_id", rep.rep.module_id ? rep.rep.module_id : "");
    ev.set("outcome", install_outcome_str(rep.rep.outcome));
    ev.set("version", rep.rep.new_version ? rep.rep.new_version : "");
    event_sink_("module_installed", std::move(ev));
  }
  return res;
}

DispatchResult Dispatcher::handle_module_uninstall(const JsonVal &req) {
  DispatchResult res;
  std::string module_id = req.get_string("id");
  if (module_id.empty())
    module_id = req.get_string("module_id");
  if (module_id.empty()) {
    res.response = make_error("Missing 'id' field", LAWNCH_ERR_INVALID_ARG);
    return res;
  }

  std::string install_dir = req.get_string("install_dir");
  bool purge_state = req.get_bool("purge_state", false);

  cache_.clear();
  LawnchStatus st = lawnch_module_uninstall(
      ctx_, module_id.c_str(),
      install_dir.empty() ? nullptr : install_dir.c_str(), purge_state);
  if (st != LAWNCH_OK) {
    res.response = status_error(st, "Module uninstall failed");
    return res;
  }

  res.response = make_ok();
  res.response.set("id", module_id);
  res.response.set("purge_state", purge_state);

  if (event_sink_) {
    JsonVal ev = JsonVal::object();
    ev.set("module_id", module_id);
    ev.set("purge_state", purge_state);
    event_sink_("module_uninstalled", std::move(ev));
  }
  return res;
}

DispatchResult Dispatcher::dispatch(const JsonVal &req) {
  DispatchResult res;
  if (!req.is_object()) {
    res.response = make_error("Request must be a JSON object");
    return res;
  }

  std::string cmd = req.get_string("cmd");
  if (cmd.empty()) {
    res.response = make_error("Missing 'cmd' field");
    return res;
  }

  if (cmd == "ping") {
    res.response = make_ok();
    res.response.set("pong", true);
    res.response.set("version", lawnch_version_string());
    res.response.set("module_api_version", lawnch_module_api_version());
    res.response.set("client_id", opts_.client_id);
    return res;
  }

  if (cmd == "version") {
    res.response = make_ok();
    res.response.set("version", lawnch_version_string());
    res.response.set("module_api_version", lawnch_module_api_version());
    return res;
  }

  if (cmd == "kill") {
    res.stop_daemon = true;
    res.response = make_ok();
    res.response.set("stopping", true);
    return res;
  }

  if (cmd == "subscribe") {
    res.subscribe_client = true;
    res.response = make_ok();
    res.response.set("subscribed", true);
    return res;
  }

  if (!ctx_) {
    res.response = make_error("Backend context is not initialized");
    return res;
  }

  if (cmd == "query")
    return handle_query(req);
  if (cmd == "query-submenu")
    return handle_query_submenu(req);
  if (cmd == "activate")
    return handle_activate(req);
  if (cmd == "activate-id")
    return handle_activate_id(req);
  if (cmd == "module-install")
    return handle_module_install(req);
  if (cmd == "module-uninstall")
    return handle_module_uninstall(req);

  if (cmd == "record-usage") {
    std::string mod = req.get_string("module_id");
    std::string item = req.get_string("item_id");
    if (mod.empty() || item.empty()) {
      res.response = make_error("Requires 'module_id' and 'item_id' fields",
                                LAWNCH_ERR_INVALID_ARG);
      return res;
    }
    LawnchStatus st = lawnch_record_usage(ctx_, mod.c_str(), item.c_str());
    res.response = st == LAWNCH_OK ? make_ok()
                                   : status_error(st, "Failed to record usage");
    return res;
  }

  if (cmd == "history-clear") {
    LawnchStatus st = lawnch_history_clear(ctx_);
    res.response = st == LAWNCH_OK
                       ? make_ok()
                       : status_error(st, "Failed to clear history");
    return res;
  }

  if (cmd == "pin") {
    std::string mod = req.get_string("module_id");
    std::string item = req.get_string("item_id");
    if (mod.empty() || item.empty()) {
      res.response = make_error("Requires 'module_id' and 'item_id' fields",
                                LAWNCH_ERR_INVALID_ARG);
      return res;
    }
    std::string name = req.get_string("name");
    std::string icon = req.get_string("icon");
    std::string detail = req.get_string("detail");
    LawnchStatus st = lawnch_pin(ctx_, mod.c_str(), item.c_str(), name.c_str(),
                                 icon.c_str(), detail.c_str());
    res.response =
        st == LAWNCH_OK ? make_ok() : status_error(st, "Failed to pin item");
    return res;
  }

  if (cmd == "unpin") {
    std::string mod = req.get_string("module_id");
    std::string item = req.get_string("item_id");
    if (mod.empty() || item.empty()) {
      res.response = make_error("Requires 'module_id' and 'item_id' fields",
                                LAWNCH_ERR_INVALID_ARG);
      return res;
    }
    LawnchStatus st = lawnch_unpin(ctx_, mod.c_str(), item.c_str());
    res.response =
        st == LAWNCH_OK ? make_ok() : status_error(st, "Failed to unpin item");
    return res;
  }

  if (cmd == "is-pinned") {
    std::string mod = req.get_string("module_id");
    std::string item = req.get_string("item_id");
    if (mod.empty() || item.empty()) {
      res.response = make_error("Requires 'module_id' and 'item_id' fields",
                                LAWNCH_ERR_INVALID_ARG);
      return res;
    }
    res.response = make_ok();
    res.response.set("pinned",
                     lawnch_is_pinned(ctx_, mod.c_str(), item.c_str()));
    return res;
  }

  if (cmd == "pins") {
    PinSetGuard set;
    LawnchStatus st = lawnch_get_pins(ctx_, &set.set);
    if (st != LAWNCH_OK) {
      res.response = status_error(st, "Failed to get pins");
      return res;
    }
    JsonVal arr = JsonVal::array();
    for (size_t i = 0; i < set.set.count; ++i) {
      const auto &p = set.set.items[i];
      JsonVal obj = JsonVal::object();
      obj.set("module_id", p.module_id ? p.module_id : "");
      obj.set("item_id", p.item_id ? p.item_id : "");
      obj.set("name", p.name ? p.name : "");
      obj.set("icon", p.icon ? p.icon : "");
      obj.set("detail", p.detail ? p.detail : "");
      obj.set("position", p.position);
      obj.set("pinned_at", p.pinned_at);
      arr.push(std::move(obj));
    }
    res.response = make_ok();
    res.response.set("pins", std::move(arr));
    return res;
  }

  if (cmd == "resolve-icon") {
    std::string icon = req.get_string("icon");
    if (icon.empty()) {
      res.response = make_error("Missing 'icon' field", LAWNCH_ERR_INVALID_ARG);
      return res;
    }
    CStrGuard path{lawnch_resolve_icon(ctx_, icon.c_str())};
    res.response = make_ok();
    res.response.set("icon", icon);
    res.response.set("path", path.ptr ? JsonVal(path.ptr) : JsonVal(nullptr));
    return res;
  }

  if (cmd == "modules") {
    ModuleInfoSetGuard set;
    LawnchStatus st = lawnch_get_modules(ctx_, &set.set);
    if (st != LAWNCH_OK) {
      res.response = status_error(st, "Failed to list modules");
      return res;
    }
    JsonVal arr = JsonVal::array();
    for (size_t i = 0; i < set.set.count; ++i)
      arr.push(serialize_module(set.set.items[i]));
    res.response = make_ok();
    res.response.set("modules", std::move(arr));
    return res;
  }

  if (cmd == "module-info") {
    std::string id = req.get_string("id");
    if (id.empty()) {
      res.response = make_error("Missing 'id' field", LAWNCH_ERR_INVALID_ARG);
      return res;
    }
    ModuleInfoSetGuard set;
    LawnchStatus st = lawnch_get_modules(ctx_, &set.set);
    if (st != LAWNCH_OK) {
      res.response = status_error(st, "Failed to query modules");
      return res;
    }
    for (size_t i = 0; i < set.set.count; ++i) {
      const auto &m = set.set.items[i];
      if (m.id && id == m.id) {
        res.response = make_ok();
        res.response.set("module", serialize_module(m));
        return res;
      }
    }
    res.response = make_error("Module '" + id + "' not found",
                              LAWNCH_ERR_MODULE_NOT_FOUND);
    return res;
  }

  if (cmd == "module-enable" || cmd == "module-disable") {
    std::string id = req.get_string("id");
    if (id.empty()) {
      res.response = make_error("Missing 'id' field", LAWNCH_ERR_INVALID_ARG);
      return res;
    }
    if (cmd == "module-disable")
      cache_.clear();
    LawnchStatus st = (cmd == "module-enable")
                          ? lawnch_module_enable(ctx_, id.c_str())
                          : lawnch_module_disable(ctx_, id.c_str());
    if (st != LAWNCH_OK) {
      res.response = status_error(st, "Failed to change module state");
      return res;
    }
    res.response = make_ok();
    res.response.set("id", id);
    res.response.set("enabled", lawnch_module_is_enabled(ctx_, id.c_str()));
    return res;
  }

  if (cmd == "module-set-config") {
    std::string id = req.get_string("id");
    std::string key = req.get_string("key");
    const JsonVal *val = req.find("value");
    if (id.empty() || key.empty() || !val || !val->is_string()) {
      res.response =
          make_error("Requires string fields 'id', 'key', and 'value'",
                     LAWNCH_ERR_INVALID_ARG);
      return res;
    }
    LawnchStatus st = lawnch_module_set_config(ctx_, id.c_str(), key.c_str(),
                                               val->as_string().c_str());
    res.response =
        st == LAWNCH_OK ? make_ok() : status_error(st, "Failed to set config");
    return res;
  }

  if (cmd == "module-get-config") {
    std::string id = req.get_string("id");
    std::string key = req.get_string("key");
    if (id.empty() || key.empty()) {
      res.response =
          make_error("Missing 'id' or 'key' field", LAWNCH_ERR_INVALID_ARG);
      return res;
    }
    CStrGuard val{lawnch_module_get_config(ctx_, id.c_str(), key.c_str())};
    res.response = make_ok();
    res.response.set("value", val.ptr ? JsonVal(val.ptr) : JsonVal(nullptr));
    return res;
  }

  if (cmd == "reload-modules") {
    cache_.clear();
    LawnchStatus st = lawnch_reload_modules(ctx_);
    if (st != LAWNCH_OK) {
      res.response = status_error(st, "Failed to reload modules");
      return res;
    }
    res.response = make_ok();
    if (event_sink_) {
      event_sink_("modules_reloaded", JsonVal::object());
    }
    return res;
  }

  if (cmd == "reload-config") {
    std::string path = req.get_string("path", active_config_path_);
    if (path.empty()) {
      res.response = make_error("No configuration file path available",
                                LAWNCH_ERR_INVALID_ARG);
      return res;
    }
    if (!load_toml_runtime(ctx_, path, opts_, runtime_, true)) {
      res.response =
          make_error("Failed to reload config: " + path, LAWNCH_ERR_IO);
      return res;
    }
    res.response = make_ok();
    res.response.set("path", path);
    if (event_sink_) {
      JsonVal ev = JsonVal::object();
      ev.set("path", path);
      event_sink_("config_reloaded", std::move(ev));
    }
    return res;
  }

  res.response = make_error("Unknown command: " + cmd, LAWNCH_ERR_INVALID_ARG);
  return res;
}

} // namespace Lawnch::Daemon
