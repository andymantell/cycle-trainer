# Cycle trainer: a hill-climb game for a smart trainer, in C++ with raylib.
#
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build build
#   ./build/trainer
#
# raylib 5.5 and nlohmann/json are fetched by CMake. Linux needs the X11 and
# GL development headers for raylib (libx11-dev libxrandr-dev libxinerama-dev
# libxcursor-dev libxi-dev libgl1-mesa-dev) and libcurl (libcurl4-openssl-dev).
cmake_minimum_required(VERSION 3.20)
project(cycle_trainer LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)
FetchContent_Declare(raylib GIT_REPOSITORY https://github.com/raysan5/raylib.git GIT_TAG 5.5 GIT_SHALLOW TRUE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
# OpenGL 3.3 core: the Intel HD 4000 the game is for runs it under Mesa.
set(OPENGL_VERSION "3.3" CACHE STRING "" FORCE)
FetchContent_MakeAvailable(raylib)

FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
FetchContent_MakeAvailable(json)

add_executable(trainer
  src/main.cpp
  src/course.cpp
  src/road.cpp
  src/terrain.cpp
  src/scenery.cpp
  src/meshes.cpp
  src/rider.cpp
  src/renderer.cpp
  src/hud.cpp
  src/ride.cpp
  src/workout.cpp
  src/stage.cpp
  src/biome.cpp
  src/profile.cpp
  src/strava.cpp
  src/strava_login.cpp
  src/menu.cpp
  third_party/qrcodegen/qrcodegen.cpp)
find_package(CURL REQUIRED)
find_package(Threads REQUIRED)
target_include_directories(trainer PRIVATE src third_party/qrcodegen)
target_link_libraries(trainer PRIVATE raylib nlohmann_json::nlohmann_json CURL::libcurl Threads::Threads)
target_compile_definitions(trainer PRIVATE TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(trainer PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()

# Tests: ctest --test-dir build
enable_testing()
add_executable(strava_login_test test/strava_login_test.cpp src/strava_login.cpp src/profile.cpp)
target_include_directories(strava_login_test PRIVATE src)
target_link_libraries(strava_login_test PRIVATE raylib nlohmann_json::nlohmann_json CURL::libcurl Threads::Threads)
target_compile_definitions(strava_login_test PRIVATE TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}" TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME strava_login COMMAND strava_login_test)

add_executable(workout_test test/workout_test.cpp src/workout.cpp src/course.cpp src/ride.cpp src/profile.cpp)
target_include_directories(workout_test PRIVATE src)
target_link_libraries(workout_test PRIVATE raylib nlohmann_json::nlohmann_json)
target_compile_definitions(workout_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME workout COMMAND workout_test)

add_executable(world_test test/world_test.cpp src/biome.cpp src/workout.cpp src/course.cpp src/road.cpp src/terrain.cpp src/meshes.cpp src/profile.cpp)
target_include_directories(world_test PRIVATE src)
target_link_libraries(world_test PRIVATE raylib nlohmann_json::nlohmann_json Threads::Threads)
target_compile_definitions(world_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}" TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME world COMMAND world_test)
