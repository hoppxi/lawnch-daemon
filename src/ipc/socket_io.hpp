#pragma once

#include <string>

namespace Lawnch::Ipc {

std::string default_socket_path();
bool write_all(int fd, const std::string &data);
bool write_line(int fd, const std::string &line);
bool read_line(int fd, std::string &carry, std::string &out_line);

} // namespace Lawnch::Ipc
