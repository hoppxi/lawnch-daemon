#pragma once

#include "../ipc/json.hpp"

#include <string>
#include <vector>

namespace Lawnch::Cli {

enum class OutputMode { Human, JsonCompact, JsonPretty };

struct CliInvocation {
  bool exit_early = false;
  int exit_code = 0;
  std::string socket_path;
  OutputMode output_mode = OutputMode::Human;
  bool subscribe = false;
  std::string cmd;
  std::vector<std::string> formatter_args;
  Ipc::Json::Value request;
};

CliInvocation parse_cli(int argc, char **argv, bool print_on_error = true);

Ipc::Json::Value build_request(const std::string &cmd,
                               const std::vector<std::string> &args);

} // namespace Lawnch::Cli
