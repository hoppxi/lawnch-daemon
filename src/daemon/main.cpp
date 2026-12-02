#include "application.hpp"

int main(int argc, char **argv) {
  return Lawnch::Daemon::Application{}.run(argc, argv);
}
