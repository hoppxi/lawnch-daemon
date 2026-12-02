#include "terminal.hpp"

#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace Lawnch::Daemon {

namespace {

bool binary_in_path(const std::string &name) {
  if (name.find('/') != std::string::npos) {
    return ::access(name.c_str(), X_OK) == 0;
  }
  const char *path_env = std::getenv("PATH");
  if (!path_env)
    return false;

  std::stringstream ss(path_env);
  std::string dir;
  while (std::getline(ss, dir, ':')) {
    if (dir.empty())
      continue;
    fs::path candidate = fs::path(dir) / name;
    if (::access(candidate.c_str(), X_OK) == 0)
      return true;
  }
  return false;
}

bool spawn_detached(const std::vector<std::string> &argv,
                    const std::string &working_dir) {
  if (argv.empty())
    return false;

  pid_t pid = ::fork();
  if (pid < 0)
    return false;

  if (pid == 0) {
    ::setsid();
    pid_t pid2 = ::fork();
    if (pid2 < 0)
      ::_exit(1);
    if (pid2 > 0)
      ::_exit(0);

    if (!working_dir.empty()) {
      if (::chdir(working_dir.c_str()) != 0) {
        // Best-effort cwd change; keep running even if missing.
      }
    }

    std::vector<char *> c_args;
    c_args.reserve(argv.size() + 1);
    for (const auto &s : argv)
      c_args.push_back(const_cast<char *>(s.c_str()));
    c_args.push_back(nullptr);

    ::execvp(c_args[0], c_args.data());
    ::_exit(127);
  }

  int status = 0;
  ::waitpid(pid, &status, 0);
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

} // namespace

std::string TerminalRunner::detect_terminal() {
  if (const char *env = std::getenv("TERMINAL"); env && *env) {
    if (binary_in_path(env))
      return env;
  }

  const char *candidates[] = {"foot",    "alacritty",      "kitty",
                              "wezterm", "ghostty",        "gnome-terminal",
                              "konsole", "xfce4-terminal", "xterm"};
  for (const char *t : candidates) {
    if (binary_in_path(t))
      return t;
  }
  return "xterm";
}

bool TerminalRunner::spawn_exec(const LawnchAction &action,
                                const LaunchPolicy &policy,
                                std::string &out_error) {
  out_error.clear();
  if (!action.argv || action.argc == 0) {
    out_error = "LAWNCH_ACTION_EXEC requires non-empty argv";
    return false;
  }

  std::vector<std::string> final_argv;
  if (!policy.wrapper.empty() && !action.in_terminal) {
    final_argv.insert(final_argv.end(), policy.wrapper.begin(),
                      policy.wrapper.end());
  }

  if (action.in_terminal) {
    std::string term = (policy.terminal.empty() || policy.terminal == "auto")
                           ? detect_terminal()
                           : policy.terminal;
    final_argv.push_back(std::move(term));
    if (!policy.terminal_flag.empty()) {
      final_argv.push_back(policy.terminal_flag);
    }
  }

  for (size_t i = 0; i < action.argc; ++i) {
    if (action.argv[i]) {
      final_argv.emplace_back(action.argv[i]);
    }
  }

  if (final_argv.empty()) {
    out_error = "Resolved argv is empty";
    return false;
  }

  std::string cwd = action.working_dir ? action.working_dir : "";
  if (!spawn_detached(final_argv, cwd)) {
    out_error = "Failed to spawn process";
    return false;
  }
  return true;
}

} // namespace Lawnch::Daemon
