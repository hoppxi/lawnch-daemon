#pragma once

#include "config.hpp"

#include <string>
#include <vector>

namespace Lawnch::Daemon {

struct QueryRoute {
  std::vector<std::string> modules; // empty = all enabled modules
  std::string effective_term;
  std::string matched_trigger;
};

QueryRoute resolve_query_route(const std::string &explicit_module,
                               const std::vector<std::string> &explicit_modules,
                               const std::string &raw_term, bool match_triggers,
                               const RoutingPolicy &policy);

} // namespace Lawnch::Daemon
