#include "application.hpp"

int main(int argc, char **argv) {
  return Lawnch::Cli::Application{}.run(argc, argv);
}
