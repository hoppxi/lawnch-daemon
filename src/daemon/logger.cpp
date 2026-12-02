#include "logger.hpp"

#include <atomic>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <utility>

namespace Lawnch::Daemon::Logger {

namespace {

constexpr int WIDTH_LEVEL = 8;
constexpr int WIDTH_NAME = 15;

class LogEngine {
public:
  static LogEngine &instance() {
    static LogEngine eng;
    return eng;
  }

  LogEngine(const LogEngine &) = delete;
  LogEngine &operator=(const LogEngine &) = delete;

  void configure(const std::string &path, bool verbose, bool print_logs) {
    std::lock_guard<std::mutex> lock(mutex_);
    verbose_.store(verbose, std::memory_order_relaxed);
    print_logs_.store(print_logs, std::memory_order_relaxed);

    if (file_.is_open()) {
      file_.close();
    }
    if (print_logs || path.empty()) {
      return;
    }

    file_.open(path, std::ios::out | std::ios::app);
    if (!file_.is_open()) {
      std::cerr << "[Logger] Failed to open log file: " << path << '\n';
    }
  }

  void set_sink(LogSink sink) {
    std::lock_guard<std::mutex> lock(mutex_);
    sink_ = std::move(sink);
  }

  void write(std::string_view logger_name, LogLevel level,
             std::string_view message) {
    if (!verbose_.load(std::memory_order_relaxed) && level == LogLevel::DEBUG) {
      return;
    }

    auto now = std::chrono::system_clock::now();
    auto time_t_now = std::chrono::system_clock::to_time_t(now);

    LogSink sink_copy;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      std::tm tm_now{};
      localtime_r(&time_t_now, &tm_now);

      const bool use_stderr =
          print_logs_.load(std::memory_order_relaxed) || !file_.is_open();
      std::ostream &out = use_stderr ? std::cerr : file_;

      out << '[' << std::put_time(&tm_now, "%Y-%m-%d %H:%M:%S") << "] ["
          << std::right << std::setw(WIDTH_LEVEL) << level_str(level) << "] ["
          << std::right << std::setw(WIDTH_NAME) << logger_name << "] "
          << message << '\n';
      if (use_stderr) {
        out.flush();
      }
      sink_copy = sink_;
    }

    if (sink_copy) {
      sink_copy(level, logger_name, message);
    }
  }

private:
  LogEngine() = default;
  ~LogEngine() {
    if (file_.is_open()) {
      file_.close();
    }
  }

  std::ofstream file_;
  std::mutex mutex_;
  std::atomic<bool> verbose_{false};
  std::atomic<bool> print_logs_{false};
  LogSink sink_;
};

} // namespace

void init(const std::string &file_path, bool verbose, bool print_logs) {
  LogEngine::instance().configure(file_path, verbose, print_logs);
  lawnch_set_logging(file_path.empty() ? nullptr : file_path.c_str(), verbose,
                     print_logs);
}

void set_sink(LogSink sink) { LogEngine::instance().set_sink(std::move(sink)); }

void log(std::string_view logger_name, LogLevel level,
         std::string_view message) {
  LogEngine::instance().write(logger_name, level, message);
}

LogLevel from_lawnch_level(LawnchLogLevel level) {
  switch (level) {
  case LAWNCH_LOG_CRITICAL:
    return LogLevel::CRITICAL;
  case LAWNCH_LOG_ERROR:
    return LogLevel::ERROR;
  case LAWNCH_LOG_WARNING:
    return LogLevel::WARNING;
  case LAWNCH_LOG_INFO:
    return LogLevel::INFO;
  case LAWNCH_LOG_DEBUG:
    return LogLevel::DEBUG;
  }
  return LogLevel::INFO;
}

const char *level_str(LogLevel level) {
  switch (level) {
  case LogLevel::CRITICAL:
    return "CRITICAL";
  case LogLevel::ERROR:
    return "ERROR";
  case LogLevel::WARNING:
    return "WARNING";
  case LogLevel::INFO:
    return "INFO";
  case LogLevel::DEBUG:
    return "DEBUG";
  }
  return "UNKNOWN";
}

const char *level_slug(LogLevel level) {
  switch (level) {
  case LogLevel::CRITICAL:
    return "critical";
  case LogLevel::ERROR:
    return "error";
  case LogLevel::WARNING:
    return "warning";
  case LogLevel::INFO:
    return "info";
  case LogLevel::DEBUG:
    return "debug";
  }
  return "info";
}

} // namespace Lawnch::Daemon::Logger
