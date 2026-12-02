#include "formatter.hpp"

#include <iostream>
#include <string>

namespace Lawnch::Cli {

namespace {

void print_results_human(const Ipc::Json::Value &resp) {
  const auto *results = resp.find("results");
  if (!results || !results->is_array() || results->items().empty()) {
    std::cout << "No results.\n";
    return;
  }

  for (const auto &r : results->items()) {
    std::string tok = r.get_string("result_token");
    std::string mod = r.get_string("module_id");
    std::string item = r.get_string("item_id");
    std::string name = r.get_string("name");
    std::string comment = r.get_string("comment");
    bool pinned = r.get_bool("is_pinned");
    const auto *sub = r.find("submenu");
    bool has_sub = sub && sub->is_object() && sub->get_bool("valid");

    std::cout << (pinned ? "* " : "  ") << "[" << tok << "] " << name;
    if (has_sub)
      std::cout << " [>]";
    if (!comment.empty())
      std::cout << " — " << comment;
    std::cout << "\t(" << mod << ":" << item << ")\n";
  }
}

void print_modules_human(const Ipc::Json::Value &resp,
                         const std::vector<std::string> &args) {
  bool only_enabled = false;
  bool only_disabled = false;
  bool only_loaded = false;
  for (const auto &a : args) {
    if (a == "--enabled")
      only_enabled = true;
    else if (a == "--disabled")
      only_disabled = true;
    else if (a == "--loaded")
      only_loaded = true;
  }

  const auto *mods = resp.find("modules");
  if (!mods || !mods->is_array() || mods->items().empty()) {
    std::cout << "No modules discovered.\n";
    return;
  }

  for (const auto &m : mods->items()) {
    bool enabled = m.get_bool("enabled");
    bool loaded = m.get_bool("loaded");
    bool compat = m.get_bool("abi_compatible", true);

    if (only_enabled && !enabled)
      continue;
    if (only_disabled && enabled)
      continue;
    if (only_loaded && !loaded)
      continue;

    std::cout << "  " << (enabled ? "[enabled] " : "[disabled]")
              << (loaded ? " [loaded] " : "          ") << m.get_string("id");
    std::string ver = m.get_string("version");
    if (!ver.empty())
      std::cout << " v" << ver;
    if (!compat)
      std::cout << " (ABI mismatch)";
    std::string desc = m.get_string("description");
    if (!desc.empty())
      std::cout << " — " << desc;
    std::cout << "\n";
  }
}

void print_pins_human(const Ipc::Json::Value &resp) {
  const auto *pins = resp.find("pins");
  if (!pins || !pins->is_array() || pins->items().empty()) {
    std::cout << "No pinned items.\n";
    return;
  }
  for (const auto &p : pins->items()) {
    std::cout << "  " << p.get_int("position") << ". "
              << p.get_string("module_id") << ":" << p.get_string("item_id");
    std::string name = p.get_string("name");
    if (!name.empty())
      std::cout << " (" << name << ")";
    std::cout << "\n";
  }
}

} // namespace

void print_response(const std::string &cmd, const Ipc::Json::Value &resp,
                    OutputMode mode, const std::vector<std::string> &args) {
  if (mode == OutputMode::JsonCompact) {
    std::cout << resp.dump(false) << "\n";
    return;
  }
  if (mode == OutputMode::JsonPretty) {
    std::cout << resp.dump(true) << "\n";
    return;
  }

  if (!resp.get_bool("ok", false)) {
    std::cerr << "Error: " << resp.get_string("error", "Request failed")
              << "\n";
    return;
  }

  if (cmd == "query" || cmd == "query-submenu") {
    print_results_human(resp);
  } else if (cmd == "modules") {
    print_modules_human(resp, args);
  } else if (cmd == "pins") {
    print_pins_human(resp);
  } else if (cmd == "ping") {
    std::cout << "pong (client_id=" << resp.get_string("client_id")
              << ", liblawnch v" << resp.get_string("version")
              << ", module ABI v" << resp.get_int("module_api_version")
              << ")\n";
  } else if (cmd == "version") {
    std::cout << "liblawnch v" << resp.get_string("version") << " (module ABI v"
              << resp.get_int("module_api_version") << ")\n";
  } else if (cmd == "activate" || cmd == "activate-id") {
    std::string outcome = resp.get_string("outcome", "done");
    std::cout << "outcome: " << outcome;
    std::string msg = resp.get_string("message");
    if (!msg.empty())
      std::cout << " — " << msg;
    std::string nq = resp.get_string("new_query");
    if (!nq.empty())
      std::cout << " (requery: " << nq << ")";
    if (const auto *sub = resp.find("submenu"); sub && sub->is_object()) {
      std::cout << " (submenu " << sub->get_string("module_id") << ":"
                << sub->get_string("submenu_kind") << ":"
                << sub->get_string("token") << ")";
    }
    std::cout << "\n";
  } else if (cmd == "is-pinned") {
    std::cout << (resp.get_bool("pinned") ? "pinned" : "not pinned") << "\n";
  } else if (cmd == "resolve-icon") {
    const auto *p = resp.find("path");
    if (p && p->is_string() && !p->as_string().empty())
      std::cout << p->as_string() << "\n";
  } else if (cmd == "module-get-config") {
    const auto *v = resp.find("value");
    if (v && v->is_string())
      std::cout << v->as_string() << "\n";
  } else if (cmd == "module-enable" || cmd == "module-disable") {
    std::cout << resp.get_string("id") << ": "
              << (resp.get_bool("enabled") ? "enabled" : "disabled") << "\n";
  } else if (cmd == "module-install") {
    std::cout << resp.get_string("outcome") << " '"
              << resp.get_string("module_id") << "' v"
              << resp.get_string("new_version") << " -> "
              << resp.get_string("installed_path") << "\n";
    if (std::string warn = resp.get_string("warning"); !warn.empty()) {
      std::cout << "Warning: " << warn << "\n";
    }
  } else if (cmd == "module-uninstall") {
    std::cout << "Module '" << resp.get_string("id") << "' uninstalled.\n";
  } else if (cmd == "module-info") {
    const auto *m = resp.find("module");
    if (m && m->is_object()) {
      auto field = [m](const char *key) -> std::string {
        std::string v = m->get_string(key);
        return v.empty() ? "-" : v;
      };
      std::cout << "ID:          " << field("id") << "\n"
                << "Name:        " << field("name") << "\n"
                << "Status:      "
                << (m->get_bool("enabled") ? "enabled" : "disabled")
                << (m->get_bool("loaded") ? ", loaded" : ", unloaded") << "\n"
                << "Version:     " << field("version") << "\n"
                << "Author:      " << field("author") << "\n"
                << "Description: " << field("description") << "\n"
                << "URL:         " << field("url") << "\n"
                << "API Version: " << m->get_int("api_version")
                << (m->get_bool("abi_compatible", true) ? " (compatible)"
                                                        : " (incompatible)")
                << "\n"
                << "Library:     " << field("so_path") << "\n";
    }
  } else if (cmd == "kill") {
    std::cout << "lawnchd stopping.\n";
  } else if (cmd == "raw") {
    std::cout << resp.dump(true) << "\n";
  } else {
    std::cout << "OK\n";
  }
}

void print_event(const Ipc::Json::Value &ev, OutputMode mode) {
  if (mode == OutputMode::JsonCompact) {
    std::cout << ev.dump(false) << std::endl;
  } else if (mode == OutputMode::JsonPretty) {
    std::cout << ev.dump(true) << std::endl;
  } else {
    std::string name = ev.get_string("event", "event");
    const auto *data = ev.find("data");
    std::cout << "[" << name << "] "
              << (data ? data->dump(false) : std::string("{}")) << std::endl;
  }
}

} // namespace Lawnch::Cli
