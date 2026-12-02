#include "router.hpp"

#include <cctype>

namespace Lawnch::Daemon {

namespace {

bool is_word_trigger(const std::string &t) {
  for (unsigned char c : t) {
    if (std::isalnum(c))
      return true;
  }
  return false;
}

bool match_prefix(const std::string &term, const std::string &trig,
                  std::string &out_rest) {
  if (term.size() < trig.size() || term.compare(0, trig.size(), trig) != 0)
    return false;

  if (term.size() == trig.size()) {
    out_rest.clear();
    return true;
  }

  char next = term[trig.size()];
  if (is_word_trigger(trig) &&
      !std::isspace(static_cast<unsigned char>(next))) {
    return false;
  }

  size_t pos = trig.size();
  while (pos < term.size() &&
         std::isspace(static_cast<unsigned char>(term[pos]))) {
    ++pos;
  }
  out_rest = term.substr(pos);
  return true;
}

} // namespace

QueryRoute resolve_query_route(const std::string &explicit_module,
                               const std::vector<std::string> &explicit_modules,
                               const std::string &raw_term, bool match_triggers,
                               const RoutingPolicy &policy) {
  QueryRoute route;
  route.effective_term = raw_term;

  if (!explicit_module.empty()) {
    route.modules.push_back(explicit_module);
    return route;
  }

  if (!explicit_modules.empty()) {
    route.modules = explicit_modules;
    return route;
  }

  if (match_triggers) {
    for (const auto &[trig, mod_id] : policy.triggers) {
      std::string rest;
      if (match_prefix(raw_term, trig, rest)) {
        route.modules.push_back(mod_id);
        route.effective_term = std::move(rest);
        route.matched_trigger = trig;
        return route;
      }
    }
  }

  if (!policy.forced_modules.empty()) {
    route.modules = policy.forced_modules;
    return route;
  }

  if (!policy.default_modules.empty()) {
    route.modules = policy.default_modules;
    return route;
  }

  return route;
}

} // namespace Lawnch::Daemon
