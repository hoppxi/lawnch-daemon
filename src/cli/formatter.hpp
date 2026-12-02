#pragma once

#include "../ipc/json.hpp"
#include "commands.hpp"

#include <string>
#include <vector>

namespace Lawnch::Cli {

void print_response(const std::string &cmd, const Ipc::Json::Value &resp,
                    OutputMode mode, const std::vector<std::string> &args);

void print_event(const Ipc::Json::Value &ev, OutputMode mode);

} // namespace Lawnch::Cli
