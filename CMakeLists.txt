cmake_minimum_required(VERSION 3.17)
project(lawnch-daemon VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(GNUInstallDirs)
include(CTest)

if(NOT TARGET Lawnch::liblawnch)
  find_package(Lawnch REQUIRED)
endif()

find_package(CLI11 CONFIG REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(TOMLPLUSPLUS REQUIRED tomlplusplus)

set(LAWNCH_DAEMON_VERSION_STR "${PROJECT_VERSION}-alpha")

add_library(lawnch_ipc STATIC
  src/ipc/json.cpp
  src/ipc/socket_io.cpp
)
target_include_directories(lawnch_ipc PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)

add_executable(lawnchd
  src/daemon/application.cpp
  src/daemon/config.cpp
  src/daemon/dispatcher.cpp
  src/daemon/logger.cpp
  src/daemon/main.cpp
  src/daemon/result_cache.cpp
  src/daemon/router.cpp
  src/daemon/server.cpp
  src/daemon/terminal.cpp
)
set_target_properties(lawnchd PROPERTIES
  INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}"
  INSTALL_RPATH_USE_LINK_PATH TRUE
)
target_include_directories(lawnchd PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src/daemon
  ${TOMLPLUSPLUS_INCLUDE_DIRS}
)
target_compile_definitions(lawnchd PRIVATE
  LAWNCH_DAEMON_VERSION="${LAWNCH_DAEMON_VERSION_STR}"
)
target_link_libraries(lawnchd PRIVATE
  Lawnch::liblawnch
  CLI11::CLI11
  lawnch_ipc
)

add_executable(lawnchctl
  src/cli/application.cpp
  src/cli/commands.cpp
  src/cli/formatter.cpp
  src/cli/main.cpp
  src/cli/socket_client.cpp
)
target_include_directories(lawnchctl PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src/cli
)
target_compile_definitions(lawnchctl PRIVATE
  LAWNCH_DAEMON_VERSION="${LAWNCH_DAEMON_VERSION_STR}"
)
target_link_libraries(lawnchctl PRIVATE
  CLI11::CLI11
  lawnch_ipc
)

install(TARGETS lawnchd lawnchctl
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(BUILD_TESTING)
  add_executable(test_daemon
    tests/test_daemon.cpp
    src/daemon/config.cpp
    src/daemon/logger.cpp
    src/daemon/router.cpp
    src/cli/commands.cpp
  )
  target_include_directories(test_daemon PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${TOMLPLUSPLUS_INCLUDE_DIRS}
  )
  target_link_libraries(test_daemon PRIVATE
    Lawnch::liblawnch
    CLI11::CLI11
    lawnch_ipc
  )
  add_test(NAME lawnch_daemon_tests COMMAND test_daemon)
endif()
