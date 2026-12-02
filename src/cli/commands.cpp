#include "commands.hpp"

#include <CLI/CLI.hpp>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace Lawnch::Cli {

namespace {

#ifndef LAWNCH_DAEMON_VERSION
#define LAWNCH_DAEMON_VERSION "0.1.0-alpha"
#endif

using JsonVal = Ipc::Json::Value;

std::string join_args(const std::vector<std::string> &args, size_t start = 0) {
  std::string out;
  for (size_t i = start; i < args.size(); ++i) {
    if (i > start)
      out += ' ';
    out += args[i];
  }
  return out;
}

void add_simple_cmd(CLI::App &app, CliInvocation &inv, const char *name,
                    const char *desc, const char *group) {
  auto *sub = app.add_subcommand(name, desc);
  sub->group(group);
  sub->fallthrough();
  sub->callback([&inv, name]() {
    inv.cmd = name;
    inv.request = JsonVal::object();
    inv.request.set("cmd", name);
  });
}

void add_module_id_cmd(CLI::App &app, CliInvocation &inv, const char *name,
                       const char *desc) {
  auto id = std::make_shared<std::string>();
  auto *sub = app.add_subcommand(name, desc);
  sub->group("Modules");
  sub->fallthrough();
  sub->add_option("module_id", *id, "Module identifier")->required();
  sub->callback([&inv, name, id]() {
    inv.cmd = name;
    inv.request = JsonVal::object();
    inv.request.set("cmd", name);
    inv.request.set("id", *id);
  });
}

void add_pair_item_cmd(CLI::App &app, CliInvocation &inv, const char *name,
                       const char *desc, const char *group) {
  struct Opts {
    std::string module_id;
    std::string item_id;
  };
  auto opts = std::make_shared<Opts>();
  auto *sub = app.add_subcommand(name, desc);
  sub->group(group);
  sub->fallthrough();
  sub->add_option("module_id", opts->module_id, "Module ID")->required();
  sub->add_option("item_id", opts->item_id, "Item ID")->required();
  sub->callback([&inv, name, opts]() {
    inv.cmd = name;
    inv.request = JsonVal::object();
    inv.request.set("cmd", name);
    inv.request.set("module_id", opts->module_id);
    inv.request.set("item_id", opts->item_id);
  });
}

void register_ctl_cli(CLI::App &app, CliInvocation &inv, bool &json_compact,
                      bool &json_pretty) {
  app.set_version_flag("-v,--version",
                       std::string("lawnchctl v") + LAWNCH_DAEMON_VERSION,
                       "Show version information");
  app.set_help_all_flag("--help-all", "Expand help for all subcommands");
  app.footer(
      "Examples:\n"
      "  lawnchctl ping\n"
      "  lawnchctl query -m app firefox\n"
      "  lawnchctl --json query \"2 + 2\"\n"
      "  lawnchctl activate 1:0 --record-history\n"
      "  lawnchctl module-install --load-after /path/to/liblawnch-app.so\n"
      "  lawnchctl subscribe\n");

  app.add_option(
         "-s,--socket", inv.socket_path,
         "Daemon UNIX socket path (default: $XDG_RUNTIME_DIR/lawnchd.sock)")
      ->type_name("PATH")
      ->group("Global Options");
  app.add_flag("-j,--json", json_compact,
               "Output compact single-line JSON responses")
      ->group("Global Options");
  app.add_flag("-p,--pretty", json_pretty,
               "Output pretty-printed JSON responses")
      ->group("Global Options");

  // --- Daemon Control ---
  add_simple_cmd(app, inv, "ping", "Check daemon health and version",
                 "Daemon Control");
  add_simple_cmd(app, inv, "version", "Show daemon liblawnch & ABI version",
                 "Daemon Control");
  add_simple_cmd(app, inv, "reload-modules",
                 "Rescan and reload liblawnch modules", "Daemon Control");
  add_simple_cmd(app, inv, "kill", "Stop the running lawnchd daemon",
                 "Daemon Control");

  {
    auto path = std::make_shared<std::string>();
    auto *sub =
        app.add_subcommand("reload-config", "Reload daemon TOML configuration");
    sub->group("Daemon Control");
    sub->fallthrough();
    sub->add_option("path", *path, "Optional config file override");
    sub->callback([&inv, path]() {
      inv.cmd = "reload-config";
      inv.request = JsonVal::object();
      inv.request.set("cmd", "reload-config");
      if (!path->empty())
        inv.request.set("path", *path);
    });
  }

  {
    auto *sub =
        app.add_subcommand("subscribe", "Stream live daemon and log events");
    sub->group("Daemon Control");
    sub->fallthrough();
    sub->callback([&inv]() {
      inv.cmd = "subscribe";
      inv.subscribe = true;
      inv.request = JsonVal::object();
      inv.request.set("cmd", "subscribe");
    });
  }

  {
    auto raw_parts = std::make_shared<std::vector<std::string>>();
    auto *sub =
        app.add_subcommand("raw", "Send a raw JSON request over the socket");
    sub->group("Daemon Control");
    sub->fallthrough();
    sub->add_option("payload", *raw_parts, "Raw JSON object payload")
        ->required()
        ->expected(-1);
    sub->callback([&inv, raw_parts]() {
      inv.cmd = "raw";
      inv.request = Ipc::Json::parse(join_args(*raw_parts));
    });
  }

  {
    struct QueryOpts {
      std::vector<std::string> modules;
      bool no_triggers = false;
      std::vector<std::string> terms;
    };
    auto opts = std::make_shared<QueryOpts>();
    auto *sub = app.add_subcommand("query", "Query loaded modules");
    sub->group("Query");
    sub->fallthrough();
    sub->add_option("-m,--module", opts->modules,
                    "Restrict query to module ID (repeatable)")
        ->type_name("ID");
    sub->add_flag("--no-triggers", opts->no_triggers,
                  "Disable configured [routing.triggers] prefix matching");
    sub->add_option("term", opts->terms, "Search query string")->expected(-1);
    sub->callback([&inv, opts]() {
      inv.cmd = "query";
      inv.request = JsonVal::object();
      inv.request.set("cmd", "query");
      if (opts->modules.size() == 1) {
        inv.request.set("module", opts->modules.front());
      } else if (!opts->modules.empty()) {
        JsonVal arr = JsonVal::array();
        for (const auto &m : opts->modules)
          arr.push(m);
        inv.request.set("modules", std::move(arr));
      }
      inv.request.set("term", join_args(opts->terms));
      inv.request.set("expand_triggers", !opts->no_triggers);
    });
  }

  {
    struct SubOpts {
      std::string kind;
      std::string module_id;
      std::string token;
      std::vector<std::string> terms;
    };
    auto opts = std::make_shared<SubOpts>();
    auto *sub =
        app.add_subcommand("query-submenu", "Expand a result item submenu");
    sub->group("Query");
    sub->fallthrough();
    sub->add_option("--kind", opts->kind, "Submenu kind metadata")
        ->type_name("KIND");
    sub->add_option("module_id", opts->module_id, "Module ID")->required();
    sub->add_option("token", opts->token, "Submenu token")->required();
    sub->add_option("term", opts->terms, "Optional filter term inside submenu")
        ->expected(-1);
    sub->callback([&inv, opts]() {
      inv.cmd = "query-submenu";
      inv.request = JsonVal::object();
      inv.request.set("cmd", "query-submenu");
      inv.request.set("module_id", opts->module_id);
      inv.request.set("submenu_kind", opts->kind);
      inv.request.set("token", opts->token);
      inv.request.set("term", join_args(opts->terms));
    });
  }

  {
    struct ActOpts {
      bool record_history = false;
      std::string token;
    };
    auto opts = std::make_shared<ActOpts>();
    auto *sub =
        app.add_subcommand("activate", "Activate a cached result token");
    sub->group("Query");
    sub->fallthrough();
    sub->add_flag("--record-history", opts->record_history,
                  "Record activation in usage history");
    sub->add_option("result_token", opts->token,
                    "Token returned by query (<query_id>:<index>)")
        ->required();
    sub->callback([&inv, opts]() {
      inv.cmd = "activate";
      inv.request = JsonVal::object();
      inv.request.set("cmd", "activate");
      inv.request.set("result_token", opts->token);
      inv.request.set("record_history", opts->record_history);
    });
  }

  {
    struct ActIdOpts {
      bool record_history = false;
      std::string module_id;
      std::string item_id;
      std::string action_token;
    };
    auto opts = std::make_shared<ActIdOpts>();
    auto *sub =
        app.add_subcommand("activate-id", "Activate an item directly by ID");
    sub->group("Query");
    sub->fallthrough();
    sub->add_flag("--record-history", opts->record_history,
                  "Record activation in usage history");
    sub->add_option("module_id", opts->module_id, "Module ID")->required();
    sub->add_option("item_id", opts->item_id, "Item ID")->required();
    sub->add_option("action_token", opts->action_token,
                    "Optional action token");
    sub->callback([&inv, opts]() {
      inv.cmd = "activate-id";
      inv.request = JsonVal::object();
      inv.request.set("cmd", "activate-id");
      inv.request.set("module_id", opts->module_id);
      inv.request.set("item_id", opts->item_id);
      if (!opts->action_token.empty())
        inv.request.set("action_token", opts->action_token);
      inv.request.set("record_history", opts->record_history);
    });
  }

  {
    auto icon = std::make_shared<std::string>();
    auto *sub = app.add_subcommand("resolve-icon",
                                   "Resolve icon name or path via daemon");
    sub->group("Query");
    sub->fallthrough();
    sub->add_option("icon", *icon, "Icon name or path")->required();
    sub->callback([&inv, icon]() {
      inv.cmd = "resolve-icon";
      inv.request = JsonVal::object();
      inv.request.set("cmd", "resolve-icon");
      inv.request.set("icon", *icon);
    });
  }

  // --- History & Pins ---
  add_pair_item_cmd(app, inv, "record-usage", "Record usage in history DB",
                    "History & Pins");
  add_simple_cmd(app, inv, "history-clear", "Clear all usage history",
                 "History & Pins");
  add_simple_cmd(app, inv, "pins", "List pinned items", "History & Pins");
  add_pair_item_cmd(app, inv, "unpin", "Unpin an item", "History & Pins");
  add_pair_item_cmd(app, inv, "is-pinned", "Check whether an item is pinned",
                    "History & Pins");

  {
    struct PinOpts {
      std::string module_id;
      std::string item_id;
      std::string name;
      std::string icon;
      std::string detail;
    };
    auto opts = std::make_shared<PinOpts>();
    auto *sub = app.add_subcommand("pin", "Pin an item");
    sub->group("History & Pins");
    sub->fallthrough();
    sub->add_option("module_id", opts->module_id, "Module ID")->required();
    sub->add_option("item_id", opts->item_id, "Item ID")->required();
    sub->add_option("name", opts->name, "Optional display name");
    sub->add_option("icon", opts->icon, "Optional icon name/path");
    sub->add_option("detail", opts->detail, "Optional detail string");
    sub->callback([&inv, opts]() {
      inv.cmd = "pin";
      inv.request = JsonVal::object();
      inv.request.set("cmd", "pin");
      inv.request.set("module_id", opts->module_id);
      inv.request.set("item_id", opts->item_id);
      if (!opts->name.empty())
        inv.request.set("name", opts->name);
      if (!opts->icon.empty())
        inv.request.set("icon", opts->icon);
      if (!opts->detail.empty())
        inv.request.set("detail", opts->detail);
    });
  }

  // --- Modules ---
  {
    struct ModListOpts {
      bool enabled = false;
      bool disabled = false;
      bool loaded = false;
    };
    auto opts = std::make_shared<ModListOpts>();
    auto *sub = app.add_subcommand("modules", "List discovered modules");
    sub->group("Modules");
    sub->fallthrough();
    sub->add_flag("--enabled", opts->enabled, "Only list enabled modules");
    sub->add_flag("--disabled", opts->disabled, "Only list disabled modules");
    sub->add_flag("--loaded", opts->loaded, "Only list loaded modules");
    sub->callback([&inv, opts]() {
      inv.cmd = "modules";
      inv.request = JsonVal::object();
      inv.request.set("cmd", "modules");
      if (opts->enabled)
        inv.formatter_args.push_back("--enabled");
      if (opts->disabled)
        inv.formatter_args.push_back("--disabled");
      if (opts->loaded)
        inv.formatter_args.push_back("--loaded");
    });
  }

  add_module_id_cmd(app, inv, "module-info", "Show detailed module metadata");
  add_module_id_cmd(app, inv, "module-enable", "Enable a module");
  add_module_id_cmd(app, inv, "module-disable", "Disable & unload a module");

  {
    struct SetCfgOpts {
      std::string id;
      std::string key;
      std::vector<std::string> values;
    };
    auto opts = std::make_shared<SetCfgOpts>();
    auto *sub =
        app.add_subcommand("module-set-config", "Set a module config key");
    sub->group("Modules");
    sub->fallthrough();
    sub->add_option("module_id", opts->id, "Module ID")->required();
    sub->add_option("key", opts->key, "Config key")->required();
    sub->add_option("value", opts->values, "Config value")
        ->required()
        ->expected(-1);
    sub->callback([&inv, opts]() {
      inv.cmd = "module-set-config";
      inv.request = JsonVal::object();
      inv.request.set("cmd", "module-set-config");
      inv.request.set("id", opts->id);
      inv.request.set("key", opts->key);
      inv.request.set("value", join_args(opts->values));
    });
  }

  {
    struct GetCfgOpts {
      std::string id;
      std::string key;
    };
    auto opts = std::make_shared<GetCfgOpts>();
    auto *sub =
        app.add_subcommand("module-get-config", "Get a module config key");
    sub->group("Modules");
    sub->fallthrough();
    sub->add_option("module_id", opts->id, "Module ID")->required();
    sub->add_option("key", opts->key, "Config key")->required();
    sub->callback([&inv, opts]() {
      inv.cmd = "module-get-config";
      inv.request = JsonVal::object();
      inv.request.set("cmd", "module-get-config");
      inv.request.set("id", opts->id);
      inv.request.set("key", opts->key);
    });
  }

  {
    struct InstOpts {
      std::string so_path;
      std::string install_dir;
      bool overwrite = false;
      bool no_link_verify = false;
      bool load_after = false;
      bool rollback_on_fail = false;
      bool strict_metadata = false;
    };
    auto opts = std::make_shared<InstOpts>();
    auto *sub = app.add_subcommand("module-install",
                                   "Verify and install a compiled .so module");
    sub->group("Modules");
    sub->fallthrough();
    sub->add_option("so_path", opts->so_path, "Path to module .so file")
        ->required();
    sub->add_option("--install-dir", opts->install_dir,
                    "Target directory override")
        ->type_name("DIR");
    sub->add_flag("--overwrite", opts->overwrite,
                  "Overwrite if same version exists");
    sub->add_flag("--no-link-verify", opts->no_link_verify,
                  "Skip isolated dlopen verification");
    sub->add_flag("--load-after", opts->load_after,
                  "Verify module init() after installation");
    sub->add_flag("--rollback-on-fail", opts->rollback_on_fail,
                  "Revert file if --load-after fails");
    sub->add_flag("--strict-metadata", opts->strict_metadata,
                  "Reject non-version metadata changes");
    sub->callback([&inv, opts]() {
      inv.cmd = "module-install";
      inv.request = JsonVal::object();
      inv.request.set("cmd", "module-install");
      inv.request.set("so_path", opts->so_path);
      if (!opts->install_dir.empty())
        inv.request.set("install_dir", opts->install_dir);
      inv.request.set("overwrite", opts->overwrite);
      inv.request.set("no_link_verify", opts->no_link_verify);
      inv.request.set("load_after", opts->load_after);
      inv.request.set("rollback_on_fail", opts->rollback_on_fail);
      inv.request.set("strict_metadata", opts->strict_metadata);
    });
  }

  {
    struct UninstOpts {
      std::string id;
      std::string install_dir;
      bool purge_state = false;
    };
    auto opts = std::make_shared<UninstOpts>();
    auto *sub =
        app.add_subcommand("module-uninstall", "Uninstall a module library");
    sub->group("Modules");
    sub->fallthrough();
    sub->add_option("module_id", opts->id, "Module ID")->required();
    sub->add_option("--install-dir", opts->install_dir,
                    "Install directory override")
        ->type_name("DIR");
    sub->add_flag("--purge-state", opts->purge_state,
                  "Purge persisted SQLite state for this module");
    sub->callback([&inv, opts]() {
      inv.cmd = "module-uninstall";
      inv.request = JsonVal::object();
      inv.request.set("cmd", "module-uninstall");
      inv.request.set("id", opts->id);
      if (!opts->install_dir.empty())
        inv.request.set("install_dir", opts->install_dir);
      inv.request.set("purge_state", opts->purge_state);
    });
  }

  auto *help_cmd = app.add_subcommand("help", "Show this help message");
  help_cmd->group("Daemon Control");
  help_cmd->callback([&app, &inv]() {
    std::cout << app.help() << std::endl;
    inv.exit_early = true;
    inv.exit_code = 0;
  });
}

} // namespace

CliInvocation parse_cli(int argc, char **argv, bool print_on_error) {
  CliInvocation inv;
  bool json_compact = false;
  bool json_pretty = false;

  CLI::App app{"CLI client for talking to a running lawnchd daemon",
               "lawnchctl"};
  register_ctl_cli(app, inv, json_compact, json_pretty);

  try {
    app.parse(argc, argv);
  } catch (const CLI::CallForHelp &e) {
    inv.exit_early = true;
    inv.exit_code = print_on_error ? app.exit(e) : 0;
    return inv;
  } catch (const CLI::CallForAllHelp &e) {
    inv.exit_early = true;
    inv.exit_code = print_on_error ? app.exit(e) : 0;
    return inv;
  } catch (const CLI::CallForVersion &e) {
    inv.exit_early = true;
    inv.exit_code = print_on_error ? app.exit(e) : 0;
    return inv;
  } catch (const CLI::ParseError &e) {
    if (!print_on_error) {
      throw std::runtime_error(e.what());
    }
    inv.exit_early = true;
    inv.exit_code = app.exit(e);
    return inv;
  }

  if (json_pretty)
    inv.output_mode = OutputMode::JsonPretty;
  else if (json_compact)
    inv.output_mode = OutputMode::JsonCompact;

  if (!inv.exit_early && inv.cmd.empty()) {
    std::cout << app.help() << std::endl;
    inv.exit_early = true;
    inv.exit_code = 0;
  }

  return inv;
}

JsonVal build_request(const std::string &cmd,
                      const std::vector<std::string> &args) {
  std::vector<std::string> storage;
  storage.reserve(args.size() + 2);
  storage.emplace_back("lawnchctl");
  storage.push_back(cmd);
  storage.insert(storage.end(), args.begin(), args.end());

  std::vector<char *> argv;
  argv.reserve(storage.size());
  for (auto &s : storage)
    argv.push_back(s.data());

  CliInvocation inv =
      parse_cli(static_cast<int>(argv.size()), argv.data(), false);
  return inv.request;
}

} // namespace Lawnch::Cli
