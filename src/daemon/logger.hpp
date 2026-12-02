#pragma once

#include <functional>
#include <lawnch/lawnch.h>
#include <string>
#include <string_view>

namespace Lawnch::Daemon::Logger {

enum class LogLevel { CRITICAL, ERROR, WARNING, INFO, DEBUG };

using LogSink = std::function<void(LogLevel level, std::string_view logger_name,
                                   std::string_view message)>;

void init(const std::string &file_path, bool verbose = false,
          bool print_logs = false);

void set_sink(LogSink sink);

void log(std::string_view logger_name, LogLevel level,
         std::string_view message);

LogLevel from_lawnch_level(LawnchLogLevel level);
const char *level_str(LogLevel level);
const char *level_slug(LogLevel level);

} // namespace Lawnch::Daemon::Logger
