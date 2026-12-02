#include "config.hpp"
#include "logger.hpp"

#include <algorithm>
#include <filesystem>
#include <sstream>
#include <toml++/toml.hpp>

namespace fs = std::filesystem;

namespace Lawnch::Daemon {

namespace {

const toml::table *get_table(const toml::table &root, std::string_view path) {
  auto node = root.at_path(path);
  return (node && node.is_table()) ? node.as_table() : nullptr;
}

std::vector<std::string> read_string_array(const toml::node *node) {
  std::vector<std::string> out;
  if (!node)
    return out;
  if (auto s = node->as_string()) {
    if (!s->get().empty())
      out.push_back(s->get());
    return out;
  }
  if (auto arr = node->as_array()) {
    for (const auto &el : *arr) {
      if (auto s = el.as_string(); s && !s->get().empty()) {
        out.push_back(s->get());
      }
    }
  }
  return out;
}

std::vector<std::string> split_ws(const std::string &s) {
  std::istringstream ss(s);
  std::vector<std::string> out;
  std::string tok;
  while (ss >> tok)
    out.push_back(std::move(tok));
  return out;
}

void apply_c_str_list(LawnchContext *ctx,
                      void (*setter)(LawnchContext *, const char *const *),
                      const std::vector<std::string> &items) {
  if (items.empty()) {
    setter(ctx, nullptr);
    return;
  }
  std::vector<const char *> ptrs;
  ptrs.reserve(items.size() + 1);
  for (const auto &s : items)
    ptrs.push_back(s.c_str());
  ptrs.push_back(nullptr);
  setter(ctx, ptrs.data());
}

void apply_modules_section(LawnchContext *ctx, const toml::table &root) {
  const toml::table *mods = get_table(root, "module");
  if (!mods)
    return;

  for (const auto &[key, val] : *mods) {
    std::string mod_id(key.str());
    const toml::table *mt = val.as_table();
    if (!mt)
      continue;

    for (const auto &[mk, mv] : *mt) {
      std::string mk_str(mk.str());
      if (mk_str == "enable")
        continue;

      if (auto s = mv.as_string()) {
        lawnch_module_set_config(ctx, mod_id.c_str(), mk_str.c_str(),
                                 s->get().c_str());
      } else if (auto i = mv.as_integer()) {
        std::string v = std::to_string(i->get());
        lawnch_module_set_config(ctx, mod_id.c_str(), mk_str.c_str(),
                                 v.c_str());
      } else if (auto f = mv.as_floating_point()) {
        std::string v = std::to_string(f->get());
        lawnch_module_set_config(ctx, mod_id.c_str(), mk_str.c_str(),
                                 v.c_str());
      } else if (auto b = mv.as_boolean()) {
        lawnch_module_set_config(ctx, mod_id.c_str(), mk_str.c_str(),
                                 b->get() ? "true" : "false");
      } else if (auto arr = mv.as_array()) {
        std::string joined;
        for (size_t idx = 0; idx < arr->size(); ++idx) {
          if (idx > 0)
            joined += ", ";
          if (auto sv = (*arr)[idx].as_string())
            joined += sv->get();
        }
        lawnch_module_set_config(ctx, mod_id.c_str(), mk_str.c_str(),
                                 joined.c_str());
      }
    }

    if (auto b = (*mt)["enable"].as_boolean()) {
      if (b->get()) {
        lawnch_module_enable(ctx, mod_id.c_str());
      } else {
        lawnch_module_disable(ctx, mod_id.c_str());
      }
    }
  }
}

void apply_routing_section(const toml::table &root, RoutingPolicy &routing) {
  const toml::table *rt = get_table(root, "routing");
  if (!rt)
    return;

  if (rt->contains("default-modules")) {
    routing.default_modules =
        read_string_array((*rt)["default-modules"].node());
  }
  if (rt->contains("forced-modules")) {
    routing.forced_modules = read_string_array((*rt)["forced-modules"].node());
  }

  if (const toml::table *trigs = get_table(*rt, "triggers")) {
    routing.triggers.clear();
    for (const auto &[k, v] : *trigs) {
      std::string trig(k.str());
      if (auto mod = v.as_string();
          mod && !trig.empty() && !mod->get().empty()) {
        routing.triggers.emplace_back(std::move(trig), mod->get());
      }
    }
    std::sort(routing.triggers.begin(), routing.triggers.end(),
              [](const auto &a, const auto &b) {
                return a.first.size() > b.first.size();
              });
  }
}

void apply_launch_section(const toml::table &root, LaunchPolicy &launch) {
  const toml::table *lt = get_table(root, "launch");
  if (!lt)
    return;

  if (auto v = (*lt)["terminal"].as_string())
    launch.terminal = v->get();
  if (auto v = (*lt)["terminal-flag"].as_string())
    launch.terminal_flag = v->get();
  if (auto v = (*lt)["wrapper"].as_string()) {
    launch.wrapper = split_ws(v->get());
  } else if (auto arr = (*lt)["wrapper"].as_array()) {
    launch.wrapper = read_string_array((*lt)["wrapper"].node());
  }
}

} // namespace

std::string resolve_default_config_path(const std::string &explicit_path) {
  if (!explicit_path.empty())
    return explicit_path;

  char *raw_cfg = lawnch_get_config_home();
  fs::path cfg_home = raw_cfg ? fs::path(raw_cfg) : fs::path();
  lawnch_free_string(raw_cfg);
  if (cfg_home.empty())
    return "";

  return (cfg_home / "lawnchd" / "config.toml").string();
}

bool apply_toml_bootstrap(const std::string &path, DaemonOptions &opts,
                          bool cli_client_id_set, bool cli_socket_set) {
  if (path.empty())
    return false;

  toml::table tbl;
  try {
    tbl = toml::parse_file(path);
  } catch (const toml::parse_error &e) {
    Logger::log("Config", Logger::LogLevel::WARNING,
                "Unable to parse config '" + path +
                    "': " + std::string(e.what()));
    return false;
  }

  if (const toml::table *gen = get_table(tbl, "general")) {
    if (!cli_client_id_set) {
      if (auto v = (*gen)["client-id"].as_string(); v && !v->get().empty()) {
        opts.client_id = v->get();
      }
    }
    if (opts.state_dir.empty()) {
      if (auto v = (*gen)["state-dir"].as_string())
        opts.state_dir = v->get();
    }
    if (opts.cache_dir.empty()) {
      if (auto v = (*gen)["cache-dir"].as_string())
        opts.cache_dir = v->get();
    }
    if (opts.state_db_path.empty()) {
      if (auto v = (*gen)["state-db-path"].as_string())
        opts.state_db_path = v->get();
    }
    if (opts.cache_db_path.empty()) {
      if (auto v = (*gen)["cache-db-path"].as_string())
        opts.cache_db_path = v->get();
    }
    if (opts.module_dirs.empty() && gen->contains("module-dirs")) {
      opts.module_dirs = read_string_array((*gen)["module-dirs"].node());
    }
    if (!opts.resolve_icons_overridden) {
      if (auto b = (*gen)["resolve-icons"].as_boolean()) {
        opts.resolve_icons = b->get();
      }
    }
  }

  if (!cli_socket_set) {
    if (const toml::table *ipc = get_table(tbl, "ipc")) {
      if (auto v = (*ipc)["socket"].as_string(); v && !v->get().empty()) {
        opts.socket_path = v->get();
      }
    }
  }

  return true;
}

bool load_toml_runtime(LawnchContext *ctx, const std::string &path,
                       const DaemonOptions &opts, RuntimeConfig &runtime,
                       bool reset) {
  if (!ctx || path.empty())
    return false;

  toml::table tbl;
  try {
    tbl = toml::parse_file(path);
  } catch (const toml::parse_error &e) {
    Logger::log("Config", Logger::LogLevel::WARNING,
                "Unable to parse config '" + path +
                    "': " + std::string(e.what()));
    return false;
  }

  if (reset) {
    lawnch_reset_config(ctx);
    runtime = RuntimeConfig{};
    if (opts.resolve_icons_overridden) {
      lawnch_set_resolve_icons(ctx, opts.resolve_icons);
    }
  }

  if (const toml::table *gen = get_table(tbl, "general")) {
    if (!opts.resolve_icons_overridden) {
      if (auto b = (*gen)["resolve-icons"].as_boolean()) {
        lawnch_set_resolve_icons(ctx, b->get());
      }
    }
    if (auto v = (*gen)["locale"].as_string()) {
      lawnch_set_locale(ctx, v->get().c_str());
    }

    if (const toml::table *icon = get_table(*gen, "icon")) {
      if (auto v = (*icon)["theme"].as_string()) {
        lawnch_set_icon_theme(ctx, v->get().c_str());
      }
      if (icon->contains("dirs")) {
        apply_c_str_list(ctx, lawnch_set_icon_dirs,
                         read_string_array((*icon)["dirs"].node()));
      }
    }

    if (const toml::table *hist = get_table(*gen, "history")) {
      bool changed = false;
      if (auto v = (*hist)["enable"].as_boolean()) {
        runtime.enable_history = v->get();
        changed = true;
      }
      if (auto v = (*hist)["max-size"].as_integer()) {
        runtime.history_max_size = static_cast<int>(v->get());
        changed = true;
      }
      if (changed) {
        lawnch_set_history(ctx, runtime.enable_history,
                           runtime.history_max_size);
      }
    }

    if (const toml::table *pins = get_table(*gen, "pins")) {
      if (auto v = (*pins)["enable"].as_boolean()) {
        runtime.enable_pins = v->get();
        lawnch_set_pins_enabled(ctx, runtime.enable_pins);
      }
    }
  }

  if (const toml::table *res = get_table(tbl, "results")) {
    if (auto v = (*res)["limit"].as_integer()) {
      runtime.results_limit = static_cast<int>(v->get());
      lawnch_set_results_limit(ctx, runtime.results_limit);
    }
  } else if (const toml::table *wres = get_table(tbl, "widget.results")) {
    if (auto v = (*wres)["limit"].as_integer()) {
      runtime.results_limit = static_cast<int>(v->get());
      lawnch_set_results_limit(ctx, runtime.results_limit);
    }
  }

  apply_launch_section(tbl, runtime.launch);
  apply_routing_section(tbl, runtime.routing);
  apply_modules_section(ctx, tbl);
  return true;
}

} // namespace Lawnch::Daemon
