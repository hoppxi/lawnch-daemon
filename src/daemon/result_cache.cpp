#include "result_cache.hpp"

#include <cstdlib>

namespace Lawnch::Daemon {

uint64_t ResultCache::store(std::shared_ptr<ResultSnapshot> snapshot) {
  uint64_t id = next_id_++;
  if (entries_.size() >= kMaxSnapshots) {
    entries_.pop_front();
  }
  entries_.push_back({id, std::move(snapshot)});
  return id;
}

const LawnchResult *
ResultCache::lookup(const std::string &token,
                    std::shared_ptr<ResultSnapshot> &keep_alive) const {
  size_t colon = token.find(':');
  if (colon == std::string::npos || colon == 0 || colon + 1 >= token.size())
    return nullptr;

  char *end1 = nullptr;
  char *end2 = nullptr;
  uint64_t qid = std::strtoull(token.substr(0, colon).c_str(), &end1, 10);
  size_t idx = std::strtoull(token.substr(colon + 1).c_str(), &end2, 10);
  if (!end1 || *end1 != '\0' || !end2 || *end2 != '\0')
    return nullptr;

  return lookup(qid, idx, keep_alive);
}

const LawnchResult *
ResultCache::lookup(uint64_t query_id, size_t index,
                    std::shared_ptr<ResultSnapshot> &keep_alive) const {
  for (const auto &entry : entries_) {
    if (entry.query_id == query_id && entry.snapshot) {
      const auto &rs = entry.snapshot->raw();
      if (index < rs.count) {
        keep_alive = entry.snapshot;
        return &rs.items[index];
      }
      return nullptr;
    }
  }
  return nullptr;
}

void ResultCache::clear() { entries_.clear(); }

} // namespace Lawnch::Daemon
