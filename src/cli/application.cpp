#include "application.hpp"
#include "commands.hpp"
#include "formatter.hpp"
#include "socket_client.hpp"

#include <iostream>
#include <stdexcept>

namespace Lawnch::Cli {

int Application::run(int argc, char **argv) {
  try {
    CliInvocation inv = parse_cli(argc, argv);
    if (inv.exit_early)
      return inv.exit_code;

    SocketClient client(inv.socket_path);
    if (inv.subscribe) {
      client.subscribe([mode = inv.output_mode](const Ipc::Json::Value &ev) {
        print_event(ev, mode);
      });
      return 0;
    }

    Ipc::Json::Value resp = client.request(inv.request);
    print_response(inv.cmd, resp, inv.output_mode, inv.formatter_args);
    return resp.get_bool("ok", false) ? 0 : 1;
  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
  }
}

} // namespace Lawnch::Cli
