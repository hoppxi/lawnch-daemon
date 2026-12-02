#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <lawnch/lawnch.h>
#include <memory>
#include <string>

namespace Lawnch::Daemon {

class ResultSnapshot {
public:
  explicit ResultSnapshot(LawnchResultSet raw) noexcept : raw_(raw) {}
  ~ResultSnapshot() { lawnch_results_free(&raw_); }

  ResultSnapshot(const ResultSnapshot &) = delete;
  ResultSnapshot &operator=(const ResultSnapshot &) = delete;

  const LawnchResultSet &raw() const noexcept { return raw_; }

private:
  LawnchResultSet raw_{nullptr, 0};
};

class ResultCache {
public:
  uint64_t store(std::shared_ptr<ResultSnapshot> snapshot);
  const LawnchResult *lookup(const std::string &token,
                             std::shared_ptr<ResultSnapshot> &keep_alive) const;
  const LawnchResult *lookup(uint64_t query_id, size_t index,
                             std::shared_ptr<ResultSnapshot> &keep_alive) const;
  void clear();

private:
  struct Entry {
    uint64_t query_id = 0;
    std::shared_ptr<ResultSnapshot> snapshot;
  };

  uint64_t next_id_ = 1;
  std::deque<Entry> entries_;
  static constexpr size_t kMaxSnapshots = 8;
};

} // namespace Lawnch::Daemon
