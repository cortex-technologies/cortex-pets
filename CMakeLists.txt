cmake_minimum_required(VERSION 3.20)
project(cortex-pets VERSION 0.2.1 LANGUAGES CXX)

include(GNUInstallDirs)
include(CTest)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_compile_options(-Wall -Wextra -Wpedantic)

find_package(nlohmann_json 3.2.0 REQUIRED)
find_package(Qt6 6.4 COMPONENTS Widgets DBus QUIET)
if(NOT Qt6_FOUND OR NOT Qt6Widgets_FOUND OR NOT Qt6DBus_FOUND)
    message(FATAL_ERROR "Qt 6.4 or newer with Widgets and DBus is required to build cortex-pets-window")
endif()

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/version.hpp.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/cortex_pets_version.hpp"
    @ONLY
)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/mods/cortex-pets.ts" CORTEX_PETS_MOD_CONTENT)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/mods/cortex-pets.ts")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/mod_data.cpp.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/mod_data.cpp"
    @ONLY
)

add_library(
    pets_core
    STATIC
    src/core/paths.cpp
    src/core/files.cpp
    src/core/process.cpp
    src/core/text.cpp
    src/core/session.cpp
    src/core/claude_transcript.cpp
    src/core/tracker.cpp
    src/core/store.cpp
    src/core/setup.cpp
    src/core/socket.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/generated/mod_data.cpp"
)
target_include_directories(pets_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(pets_core PUBLIC nlohmann_json::nlohmann_json)

add_subdirectory(src/scene)
add_subdirectory(src/view)

add_executable(
    cortex-pets
    src/cli/main.cpp
    src/cli/notify.cpp
    src/cli/daemon.cpp
    src/cli/service.cpp
    src/cli/setup_cmd.cpp
)
target_link_libraries(cortex-pets PRIVATE pets_core)

install(TARGETS cortex-pets RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/window/CMakeLists.txt")
    add_subdirectory(src/window)
endif()

add_subdirectory(packaging)

option(CORTEX_PETS_RECORDER "Build the GIF recorder" OFF)
if(CORTEX_PETS_RECORDER)
    add_subdirectory(tools/record)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
