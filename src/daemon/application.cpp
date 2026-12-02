#include "application.hpp"
#include "dispatcher.hpp"
#include "logger.hpp"
#include "server.hpp"

#include <CLI/CLI.hpp>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;

namespace Lawnch::Daemon {

namespace {

#ifndef LAWNCH_DAEMON_VERSION
#define LAWNCH_DAEMON_VERSION "0.1.0-alpha"
#endif

std::string version_string() {
  return std::string("lawnchd v") + LAWNCH_DAEMON_VERSION + " (liblawnch v" +
         lawnch_version_string() + ", module ABI v" +
         std::to_string(lawnch_module_api_version()) + ")";
}

} // namespace

bool Application::parse_args(int argc, char **argv, int &exit_code) {
  exit_code = 0;

  CLI::App app{"Headless background IPC daemon wrapping liblawnch over a UNIX "
               "socket",
               "lawnchd"};
  app.set_version_flag("-v,--version", version_string(),
                       "Show version information");
  app.footer("Defaults:\n"
             "  Config   $XDG_CONFIG_HOME/lawnchd/config.toml\n"
             "  Socket   $XDG_RUNTIME_DIR/lawnchd.sock\n"
             "  Modules  $LAWNCH_MODULE_PATH\n\n"
             "Examples:\n"
             "  lawnchd --print-logs --verbose\n"
             "  lawnchd -c /etc/lawnchd/config.toml -s /tmp/lawnch.sock\n");

  app.add_option("-c,--config", opts_.config_path,
                 "TOML configuration file override")
      ->type_name("PATH")
      ->group("Configuration");
  app.add_option("-m,--merge-config", opts_.merge_config_path,
                 "Additional TOML configuration file merged over primary")
      ->type_name("PATH")
      ->group("Configuration");

  auto *sock_opt = app.add_option("-s,--socket", opts_.socket_path,
                                  "UNIX domain socket path")
                       ->type_name("PATH")
                       ->group("IPC & Identity");
  auto *cid_opt = app.add_option("--client-id", opts_.client_id,
                                 "Storage client namespace (default: lawnchd)")
                      ->type_name("ID")
                      ->group("IPC & Identity");

  app.add_option("--state-dir", opts_.state_dir,
                 "State DB base directory override")
      ->type_name("PATH")
      ->group("Storage");
  app.add_option("--cache-dir", opts_.cache_dir,
                 "Cache DB base directory override")
      ->type_name("PATH")
      ->group("Storage");
  app.add_option("--state-db", opts_.state_db_path,
                 "Explicit State SQLite DB path override")
      ->type_name("PATH")
      ->group("Storage");
  app.add_option("--cache-db", opts_.cache_db_path,
                 "Explicit Cache SQLite DB path override")
      ->type_name("PATH")
      ->group("Storage");

  app.add_option("--module-dir", opts_.module_dirs,
                 "Module search directory (repeatable)")
      ->type_name("PATH")
      ->group("Modules");

  bool no_icons = false;
  app.add_flag("--no-icons", no_icons, "Disable icon path resolution")
      ->group("Behavior");

  app.add_flag("--verbose", opts_.verbose, "Enable verbose debug logging")
      ->group("Logging");
  app.add_flag("-l,--print-logs", opts_.print_logs,
               "Mirror logs to stderr instead of log file")
      ->group("Logging");

  try {
    app.parse(argc, argv);
  } catch (const CLI::CallForHelp &e) {
    exit_code = app.exit(e);
    return false;
  } catch (const CLI::CallForVersion &e) {
    exit_code = app.exit(e);
    return false;
  } catch (const CLI::ParseError &e) {
    exit_code = app.exit(e);
    return false;
  }

  cli_socket_set_ = sock_opt->count() > 0;
  cli_client_id_set_ = cid_opt->count() > 0;
  if (no_icons) {
    opts_.resolve_icons = false;
    opts_.resolve_icons_overridden = true;
  }

  return true;
}

void Application::setup_logging() const {
  std::string log_path;
  if (!opts_.print_logs) {
    char *raw_cache = lawnch_get_cache_home();
    fs::path cache_home = raw_cache ? fs::path(raw_cache) : fs::path("/tmp");
    lawnch_free_string(raw_cache);

    fs::path dir = cache_home / "lawnchd";
    std::error_code ec;
    fs::create_directories(dir, ec);
    log_path = (dir / (opts_.client_id + ".log")).string();
  }
  Logger::init(log_path, opts_.verbose, opts_.print_logs);
}

void Application::create_context() {
  LawnchConfig lcfg;
  lawnch_config_defaults(&lcfg);

  lcfg.client_id = opts_.client_id.c_str();
  if (!opts_.state_dir.empty())
    lcfg.state_dir = opts_.state_dir.c_str();
  if (!opts_.cache_dir.empty())
    lcfg.cache_dir = opts_.cache_dir.c_str();
  if (!opts_.state_db_path.empty())
    lcfg.state_db_path = opts_.state_db_path.c_str();
  if (!opts_.cache_db_path.empty())
    lcfg.cache_db_path = opts_.cache_db_path.c_str();

  std::vector<const char *> c_mod_dirs;
  if (!opts_.module_dirs.empty()) {
    c_mod_dirs.reserve(opts_.module_dirs.size() + 1);
    for (const auto &d : opts_.module_dirs)
      c_mod_dirs.push_back(d.c_str());
    c_mod_dirs.push_back(nullptr);
    lcfg.module_dirs = c_mod_dirs.data();
  }

  lcfg.resolve_icons = opts_.resolve_icons;
  lcfg.log_userdata = nullptr;
  lcfg.log_cb = [](void *, LawnchLogLevel lvl, const char *logger,
                   const char *msg) {
    Logger::log(logger ? logger : "liblawnch", Logger::from_lawnch_level(lvl),
                msg ? msg : "");
  };

  LawnchContext *raw = nullptr;
  LawnchStatus st = lawnch_create_ex(&lcfg, &raw);
  if (st != LAWNCH_OK || !raw) {
    const char *err = lawnch_last_error();
    throw std::runtime_error(err && *err ? err : lawnch_status_string(st));
  }
  ctx_.reset(raw);
}

int Application::run(int argc, char **argv) {
  try {
    int early_exit = 0;
    if (!parse_args(argc, argv, early_exit)) {
      return early_exit;
    }

    resolved_config_path_ = resolve_default_config_path(opts_.config_path);
    std::error_code ec;
    if (!resolved_config_path_.empty() &&
        fs::exists(resolved_config_path_, ec)) {
      apply_toml_bootstrap(resolved_config_path_, opts_, cli_client_id_set_,
                           cli_socket_set_);
    }
    if (!opts_.merge_config_path.empty() &&
        fs::exists(opts_.merge_config_path, ec)) {
      apply_toml_bootstrap(opts_.merge_config_path, opts_, cli_client_id_set_,
                           cli_socket_set_);
    }

    setup_logging();
    create_context();

    if (!resolved_config_path_.empty() &&
        fs::exists(resolved_config_path_, ec)) {
      load_toml_runtime(ctx_.get(), resolved_config_path_, opts_, runtime_,
                        false);
    }
    if (!opts_.merge_config_path.empty() &&
        fs::exists(opts_.merge_config_path, ec)) {
      load_toml_runtime(ctx_.get(), opts_.merge_config_path, opts_, runtime_,
                        false);
    }

    Dispatcher dispatcher(
        ctx_.get(), opts_, runtime_, resolved_config_path_,
        [this](const std::string &name, Ipc::Json::Value data) {
          if (active_server_) {
            active_server_->push_event(name, std::move(data));
          }
        });

    Server server(opts_.socket_path, dispatcher);
    active_server_ = &server;
    Logger::set_sink([this](Logger::LogLevel lvl, std::string_view logger,
                            std::string_view msg) {
      if (!active_server_)
        return;
      Ipc::Json::Value ev = Ipc::Json::Value::object();
      ev.set("level", Logger::level_slug(lvl));
      ev.set("logger", std::string(logger));
      ev.set("message", std::string(msg));
      active_server_->push_event("log", std::move(ev));
    });
    server.run();
    Logger::set_sink(nullptr);
    active_server_ = nullptr;
    dispatcher.clear_cache();
    ctx_.reset();
    return 0;
  } catch (const std::exception &e) {
    Logger::set_sink(nullptr);
    active_server_ = nullptr;
    Logger::log("Daemon", Logger::LogLevel::CRITICAL, e.what());
    if (!opts_.print_logs) {
      std::cerr << "Error: " << e.what() << "\n";
    }
    return 1;
  }
}

} // namespace Lawnch::Daemon
