#pragma once

#include "config.hpp"

#include <lawnch/lawnch.h>
#include <string>
#include <vector>

namespace Lawnch::Daemon {

class TerminalRunner {
public:
  static std::string detect_terminal();

  static bool spawn_exec(const LawnchAction &action, const LaunchPolicy &policy,
                         std::string &out_error);
};

} // namespace Lawnch::Daemon
