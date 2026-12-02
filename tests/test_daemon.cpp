#include "cli/commands.hpp"
#include "daemon/config.hpp"
#include "daemon/router.hpp"
#include "ipc/json.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;

int main() {
  // JSON round-trip and depth protection
  {
    auto obj = Lawnch::Ipc::Json::Value::object();
    obj.set("cmd", "query");
    auto mods = Lawnch::Ipc::Json::Value::array();
    mods.push("app");
    mods.push("bin");
    obj.set("modules", std::move(mods));
    auto parsed = Lawnch::Ipc::Json::parse(obj.dump(false));
    assert(parsed.get_string("cmd") == "query");
    auto list = parsed.find("modules")->as_string_list();
    assert(list.size() == 2 && list[0] == "app" && list[1] == "bin");

    std::string deep(200, '[');
    deep.append(200, ']');
    bool threw = false;
    try {
      Lawnch::Ipc::Json::parse(deep);
    } catch (const std::runtime_error &) {
      threw = true;
    }
    assert(threw);
  }

  // routing precedence
  {
    Lawnch::Daemon::RoutingPolicy policy;
    policy.default_modules = {"app"};
    policy.triggers = {
        {":calc", "calculator"}, {"=", "calculator"}, {":a", "app"}};

    auto r1 = Lawnch::Daemon::resolve_query_route("emoji", {}, "= 2 + 2", true,
                                                  policy);
    assert(r1.modules.size() == 1 && r1.modules[0] == "emoji");
    assert(r1.effective_term == "= 2 + 2");

    auto r2 = Lawnch::Daemon::resolve_query_route("", {}, "=2+2", true, policy);
    assert(r2.modules.size() == 1 && r2.modules[0] == "calculator");
    assert(r2.effective_term == "2+2");
    assert(r2.matched_trigger == "=");

    auto r3 = Lawnch::Daemon::resolve_query_route("", {}, ":calc 1 + 1", true,
                                                  policy);
    assert(r3.modules.size() == 1 && r3.modules[0] == "calculator");
    assert(r3.effective_term == "1 + 1");

    // Word trigger must not match ":application" without whitespace boundary
    auto r4 = Lawnch::Daemon::resolve_query_route("", {}, ":application", true,
                                                  policy);
    assert(r4.modules.size() == 1 && r4.modules[0] == "app");
    assert(r4.effective_term == ":application");
    assert(r4.matched_trigger.empty());
  }

  // cli command builder
  {
    auto req = Lawnch::Cli::build_request(
        "query", {"-m", "app", "--module", "bin", "fire", "fox"});
    assert(req.get_string("cmd") == "query");
    assert(req.get_string("term") == "fire fox");
    assert(req.find("modules")->as_string_list().size() == 2);

    auto inst = Lawnch::Cli::build_request(
        "module-install",
        {"--overwrite", "--load-after", "/tmp/liblawnch-app.so"});
    assert(inst.get_string("so_path") == "/tmp/liblawnch-app.so");
    assert(inst.get_bool("overwrite"));
    assert(inst.get_bool("load_after"));
    assert(!inst.get_bool("strict_metadata"));

    const char *argv_arr[] = {"lawnchctl", "--pretty", "modules", "--enabled"};
    auto inv = Lawnch::Cli::parse_cli(4, const_cast<char **>(argv_arr), false);
    assert(!inv.exit_early);
    assert(inv.output_mode == Lawnch::Cli::OutputMode::JsonPretty);
    assert(inv.cmd == "modules");
    assert(inv.formatter_args.size() == 1 &&
           inv.formatter_args[0] == "--enabled");
  }

  // toml bootstrap parsing
  {
    auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    fs::path tmp = fs::temp_directory_path() /
                   ("lawnchd-test-" + std::to_string(now) + ".toml");
    {
      std::ofstream f(tmp);
      f << "[general]\n"
        << "client-id = \"custom-daemon\"\n"
        << "module-dirs = [\"/tmp/m1\", \"/tmp/m2\"]\n"
        << "resolve-icons = false\n";
    }
    Lawnch::Daemon::DaemonOptions opts;
    assert(
        Lawnch::Daemon::apply_toml_bootstrap(tmp.string(), opts, false, false));
    assert(opts.client_id == "custom-daemon");
    assert(opts.module_dirs.size() == 2);
    assert(!opts.resolve_icons);
    fs::remove(tmp);
  }

  std::cout << "All lawnch-daemon tests passed!\n";
  return 0;
}
