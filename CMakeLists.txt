# Cycle trainer: a hill-climb game for a smart trainer, in C++ with raylib.
#
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build build
#   ./build/trainer
#
# raylib 5.5 and nlohmann/json are fetched by CMake. Linux needs the X11 and
# GL development headers for raylib (libx11-dev libxrandr-dev libxinerama-dev
# libxcursor-dev libxi-dev libgl1-mesa-dev), libcurl (libcurl4-openssl-dev),
# and GLib's GIO for talking to BlueZ over D-Bus (libglib2.0-dev).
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

# The release workflow sets this from the tag (v1.2.3); the game shows it and
# compares it with GitHub's latest release to update itself.
set(TRAINER_VERSION "dev" CACHE STRING "Version this build reports")

FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(json)

add_executable(trainer
  src/main.cpp
  src/args.cpp
  src/game.cpp src/game_frame.cpp src/game_camera.cpp src/game_screens.cpp
  src/stage_draw.cpp
  src/course.cpp
  src/road.cpp
  src/terrain.cpp src/landform.cpp
  src/scenery.cpp
  src/meshes.cpp
  src/rider.cpp
  src/renderer.cpp
  src/hud.cpp
  src/guidance.cpp
  src/frame_stats.cpp
  src/temps.cpp
  src/gpu_timer.cpp
  src/msaa.cpp
  src/ride.cpp
  src/control.cpp
  src/workout.cpp
  src/workout_file.cpp
  src/calibrate.cpp
  src/stage.cpp src/obstacle.cpp
  src/sheet.cpp
  src/view.cpp
  src/camera.cpp
  src/biome.cpp
  src/profile.cpp
  src/strava.cpp
  src/strava_login.cpp
  src/menu.cpp
  src/ride_log.cpp
  src/ride_keep.cpp
  src/suggest.cpp
  src/ftp.cpp
  src/training.cpp
  src/rewards.cpp
  src/bests.cpp
  src/ghost.cpp
  src/results.cpp
  src/fit.cpp
  src/strava_queue.cpp
  src/paths.cpp
  src/updater.cpp
  src/ftms.cpp
  src/heart_rate.cpp
  src/ble_bluez.cpp
  src/ble_tool.cpp
  src/synth.cpp
  src/sound.cpp
  src/sound_settings.cpp
  src/graphics.cpp
  src/benchmark.cpp src/game_bench.cpp
  third_party/qrcodegen/qrcodegen.cpp)
find_package(CURL REQUIRED)
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)
target_include_directories(trainer PRIVATE src third_party/qrcodegen)
target_link_libraries(trainer PRIVATE raylib nlohmann_json::nlohmann_json CURL::libcurl Threads::Threads PkgConfig::GIO)
target_compile_definitions(trainer PRIVATE TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
# meshes.cpp reads the models with raylib's copy of cgltf. Only that file
# gets raylib's external headers: they include a Windows-only dirent.h.
set_source_files_properties(src/meshes.cpp PROPERTIES INCLUDE_DIRECTORIES ${raylib_SOURCE_DIR}/src/external)
set_source_files_properties(src/paths.cpp PROPERTIES COMPILE_DEFINITIONS TRAINER_VERSION="${TRAINER_VERSION}")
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

add_executable(workout_test test/workout_test.cpp src/workout.cpp src/workout_file.cpp src/course.cpp src/ride.cpp src/profile.cpp)
target_include_directories(workout_test PRIVATE src)
target_link_libraries(workout_test PRIVATE raylib nlohmann_json::nlohmann_json)
target_compile_definitions(workout_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME workout COMMAND workout_test)

add_executable(workout_file_test test/workout_file_test.cpp src/workout_file.cpp src/workout.cpp src/course.cpp src/profile.cpp)
target_include_directories(workout_file_test PRIVATE src)
target_link_libraries(workout_file_test PRIVATE raylib nlohmann_json::nlohmann_json)
target_compile_definitions(workout_file_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}" SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME workout_file COMMAND workout_file_test)

# The models in assets/models, read with raylib's copy of cgltf (no window).
add_executable(guidance_test test/guidance_test.cpp src/guidance.cpp src/workout.cpp src/course.cpp src/ride.cpp)
target_include_directories(guidance_test PRIVATE src)
target_link_libraries(guidance_test PRIVATE raylib nlohmann_json::nlohmann_json)
add_test(NAME guidance COMMAND guidance_test)

# F1's frame-time panel: averages, headroom and its lines (no window).
add_executable(frame_stats_test test/frame_stats_test.cpp src/frame_stats.cpp)
target_include_directories(frame_stats_test PRIVATE src)
add_test(NAME frame_stats COMMAND frame_stats_test)

# The panel's temperatures, from a made-up hwmon tree.
add_executable(temps_test test/temps_test.cpp src/temps.cpp)
target_include_directories(temps_test PRIVATE src)
add_test(NAME temps COMMAND temps_test)

add_executable(models_test test/models_test.cpp src/meshes.cpp src/paths.cpp src/profile.cpp)
target_include_directories(models_test PRIVATE src ${raylib_SOURCE_DIR}/src/external)
target_link_libraries(models_test PRIVATE raylib nlohmann_json::nlohmann_json)
target_compile_definitions(models_test PRIVATE TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME models COMMAND models_test)
add_executable(world_test test/world_test.cpp src/biome.cpp src/workout.cpp src/course.cpp src/road.cpp src/terrain.cpp src/landform.cpp src/meshes.cpp src/paths.cpp src/profile.cpp)
target_include_directories(world_test PRIVATE src)
target_link_libraries(world_test PRIVATE raylib nlohmann_json::nlohmann_json Threads::Threads)
target_compile_definitions(world_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}" TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME world COMMAND world_test)

# Smooth terrain shading: same triangles, a normal and colour per vertex.
add_executable(shading_test test/shading_test.cpp src/biome.cpp src/workout.cpp src/course.cpp src/road.cpp src/terrain.cpp src/landform.cpp src/meshes.cpp src/paths.cpp src/profile.cpp)
target_include_directories(shading_test PRIVATE src)
target_link_libraries(shading_test PRIVATE raylib nlohmann_json::nlohmann_json Threads::Threads)
target_compile_definitions(shading_test PRIVATE TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME shading COMMAND shading_test)

# What the road passes through: balconies, gorges, ridges, woods, villages, bridges.
add_executable(landform_test test/landform_test.cpp src/landform.cpp src/biome.cpp src/course.cpp src/road.cpp src/terrain.cpp src/meshes.cpp src/paths.cpp src/profile.cpp)
target_include_directories(landform_test PRIVATE src)
target_link_libraries(landform_test PRIVATE raylib nlohmann_json::nlohmann_json Threads::Threads)
target_compile_definitions(landform_test PRIVATE TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME landform COMMAND landform_test)

# Things to ride over on a mountain bike trail: where they go, the effort, the models' shape.
add_executable(obstacle_test test/obstacle_test.cpp src/obstacle.cpp src/landform.cpp src/biome.cpp src/workout.cpp src/workout_file.cpp src/control.cpp
  src/ride.cpp src/course.cpp src/road.cpp src/meshes.cpp src/paths.cpp src/profile.cpp)
target_include_directories(obstacle_test PRIVATE src)
target_link_libraries(obstacle_test PRIVATE raylib nlohmann_json::nlohmann_json Threads::Threads)
target_compile_definitions(obstacle_test PRIVATE TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME obstacle COMMAND obstacle_test)

add_executable(upload_queue_test test/upload_queue_test.cpp)
target_include_directories(upload_queue_test PRIVATE src)
add_test(NAME upload_queue COMMAND upload_queue_test)

add_executable(updater_test test/updater_test.cpp src/updater.cpp)
target_include_directories(updater_test PRIVATE src)
target_link_libraries(updater_test PRIVATE nlohmann_json::nlohmann_json CURL::libcurl Threads::Threads)
target_compile_definitions(updater_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME updater COMMAND updater_test)

# The launcher's rollback, with stand-in game builds.
add_test(NAME launcher COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/test/launcher_test.sh ${CMAKE_CURRENT_SOURCE_DIR}/packaging/run.sh ${CMAKE_CURRENT_BINARY_DIR}/launcher_test.tmp)

# The kiosk's NVIDIA clock and temperature fallback, against a stand-in /sys.
add_test(NAME gpu_clock COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/test/gpu_clock_test.sh ${CMAKE_CURRENT_SOURCE_DIR}/packaging/gpu-clock.sh ${CMAKE_CURRENT_BINARY_DIR}/gpu_clock_test.tmp)

add_executable(ride_log_test test/ride_log_test.cpp src/ride_log.cpp src/ride.cpp src/course.cpp src/profile.cpp)
target_include_directories(ride_log_test PRIVATE src)
target_link_libraries(ride_log_test PRIVATE raylib nlohmann_json::nlohmann_json)
target_compile_definitions(ride_log_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME ride_log COMMAND ride_log_test)

add_executable(suggest_test test/suggest_test.cpp src/suggest.cpp src/training.cpp src/ride_log.cpp src/ride.cpp src/course.cpp src/profile.cpp src/workout.cpp)
target_include_directories(suggest_test PRIVATE src)
target_link_libraries(suggest_test PRIVATE raylib nlohmann_json::nlohmann_json)
add_test(NAME suggest COMMAND suggest_test)

add_executable(ftp_test test/ftp_test.cpp src/ftp.cpp src/ride_log.cpp src/workout.cpp src/ride.cpp src/course.cpp src/profile.cpp)
target_include_directories(ftp_test PRIVATE src)
target_link_libraries(ftp_test PRIVATE raylib nlohmann_json::nlohmann_json)
target_compile_definitions(ftp_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME ftp COMMAND ftp_test)

add_executable(training_test test/training_test.cpp src/training.cpp src/ride_log.cpp src/ride.cpp src/course.cpp src/profile.cpp)
target_include_directories(training_test PRIVATE src)
target_link_libraries(training_test PRIVATE raylib nlohmann_json::nlohmann_json)
target_compile_definitions(training_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME training COMMAND training_test)

add_executable(rewards_test test/rewards_test.cpp src/rewards.cpp src/training.cpp src/ride_log.cpp src/ride.cpp src/course.cpp)
target_include_directories(rewards_test PRIVATE src)
target_link_libraries(rewards_test PRIVATE raylib nlohmann_json::nlohmann_json)
add_test(NAME rewards COMMAND rewards_test)

# A ride written to disk as it goes, and picked up after a run that died.
add_executable(ride_keep_test test/ride_keep_test.cpp src/ride_keep.cpp src/ride_log.cpp src/ride.cpp src/course.cpp
               src/profile.cpp src/fit.cpp)
target_include_directories(ride_keep_test PRIVATE src)
target_link_libraries(ride_keep_test PRIVATE raylib nlohmann_json::nlohmann_json CURL::libcurl)
target_compile_definitions(ride_keep_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME ride_keep COMMAND ride_keep_test)

add_executable(bests_test test/bests_test.cpp src/bests.cpp src/ghost.cpp src/ride_log.cpp src/ride.cpp src/course.cpp src/workout.cpp src/profile.cpp)
target_include_directories(bests_test PRIVATE src)
target_link_libraries(bests_test PRIVATE raylib nlohmann_json::nlohmann_json)
target_compile_definitions(bests_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME bests COMMAND bests_test)

add_executable(strava_upload_test test/strava_upload_test.cpp src/fit.cpp src/strava.cpp src/strava_queue.cpp
               src/ride_log.cpp src/ride.cpp src/course.cpp src/profile.cpp)
target_include_directories(strava_upload_test PRIVATE src)
target_link_libraries(strava_upload_test PRIVATE raylib nlohmann_json::nlohmann_json CURL::libcurl Threads::Threads)
target_compile_definitions(strava_upload_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME strava_upload COMMAND strava_upload_test)

# The trainer's Bluetooth: FTMS against a stand-in central, then the BlueZ
# code against a stand-in BlueZ on a private D-Bus.
add_executable(ftms_test test/ftms_test.cpp src/ftms.cpp src/heart_rate.cpp)
target_include_directories(ftms_test PRIVATE src)
target_link_libraries(ftms_test PRIVATE Threads::Threads)
add_test(NAME ftms COMMAND ftms_test)

# Heart rate: the strap's protocol, a strap of its own, and the Hub passing one on.
add_executable(heart_rate_test test/heart_rate_test.cpp src/heart_rate.cpp src/ftms.cpp)
target_include_directories(heart_rate_test PRIVATE src test)
target_link_libraries(heart_rate_test PRIVATE Threads::Threads)
add_test(NAME heart_rate COMMAND heart_rate_test)

add_executable(calibrate_test test/calibrate_test.cpp src/calibrate.cpp src/ftms.cpp src/heart_rate.cpp)
target_include_directories(calibrate_test PRIVATE src test)
add_test(NAME calibrate COMMAND calibrate_test)

# What each trainer mode (hills, ERG, resistance) asks of the trainer, and
# FtmsTrainer carrying it out against the same stand-in central.
add_executable(control_test test/control_test.cpp src/control.cpp src/ftms.cpp src/heart_rate.cpp src/workout.cpp src/course.cpp src/ride.cpp src/profile.cpp)
target_include_directories(control_test PRIVATE src)
target_link_libraries(control_test PRIVATE raylib nlohmann_json::nlohmann_json Threads::Threads)
target_compile_definitions(control_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME control COMMAND control_test)

add_executable(bluez_test test/bluez_test.cpp test/fake_bluez.cpp src/ble_bluez.cpp src/ftms.cpp src/heart_rate.cpp)
target_include_directories(bluez_test PRIVATE src test)
target_link_libraries(bluez_test PRIVATE Threads::Threads PkgConfig::GIO)
add_test(NAME bluez COMMAND bluez_test)

add_executable(sound_test test/sound_test.cpp src/synth.cpp src/sound_settings.cpp)
target_include_directories(sound_test PRIVATE src)
target_link_libraries(sound_test PRIVATE nlohmann_json::nlohmann_json)
target_compile_definitions(sound_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME sound COMMAND sound_test)

# The render quality presets and graphics.json.
add_executable(graphics_test test/graphics_test.cpp src/graphics.cpp)
target_include_directories(graphics_test PRIVATE src)
target_link_libraries(graphics_test PRIVATE nlohmann_json::nlohmann_json)
target_compile_definitions(graphics_test PRIVATE TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME graphics COMMAND graphics_test)

# The command line.
add_executable(args_test test/args_test.cpp src/args.cpp)
target_include_directories(args_test PRIVATE src)
add_test(NAME args COMMAND args_test)

# How many vertices each kind of stage makes (no window needed).
add_executable(stage_stats tools/stage_stats.cpp src/stage.cpp src/obstacle.cpp src/view.cpp src/course.cpp src/road.cpp src/terrain.cpp src/landform.cpp
               src/scenery.cpp src/meshes.cpp src/biome.cpp src/workout.cpp src/paths.cpp src/profile.cpp)
target_include_directories(stage_stats PRIVATE src)
target_link_libraries(stage_stats PRIVATE raylib nlohmann_json::nlohmann_json Threads::Threads)
target_compile_definitions(stage_stats PRIVATE TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")

# Level of detail and the per-stage GPU budget, on real stages (no window).
add_executable(lod_test test/lod_test.cpp src/graphics.cpp src/stage.cpp src/obstacle.cpp src/view.cpp src/camera.cpp src/course.cpp src/road.cpp src/terrain.cpp src/landform.cpp
               src/scenery.cpp src/meshes.cpp src/biome.cpp src/workout.cpp src/paths.cpp src/profile.cpp)
target_include_directories(lod_test PRIVATE src)
target_link_libraries(lod_test PRIVATE raylib nlohmann_json::nlohmann_json Threads::Threads)
target_compile_definitions(lod_test PRIVATE TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME lod COMMAND lod_test)

# The later biomes: the land each makes and what stands on it (no window).
add_executable(biomes_test test/biomes_test.cpp src/stage.cpp src/obstacle.cpp src/view.cpp src/camera.cpp src/course.cpp src/road.cpp src/terrain.cpp src/landform.cpp
               src/scenery.cpp src/meshes.cpp src/biome.cpp src/workout.cpp src/paths.cpp src/profile.cpp)
target_include_directories(biomes_test PRIVATE src)
target_link_libraries(biomes_test PRIVATE raylib nlohmann_json::nlohmann_json Threads::Threads)
target_compile_definitions(biomes_test PRIVATE TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME biomes COMMAND biomes_test)

# The benchmark tour: its sums, and that each leg's stage has what it's there to show (no window).
add_executable(benchmark_test test/benchmark_test.cpp src/benchmark.cpp src/stage.cpp src/obstacle.cpp src/view.cpp src/course.cpp src/road.cpp
               src/terrain.cpp src/landform.cpp src/scenery.cpp src/meshes.cpp src/biome.cpp src/workout.cpp src/paths.cpp src/profile.cpp)
target_include_directories(benchmark_test PRIVATE src)
target_link_libraries(benchmark_test PRIVATE raylib nlohmann_json::nlohmann_json Threads::Threads)
target_compile_definitions(benchmark_test PRIVATE TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME benchmark COMMAND benchmark_test)

# A mountain bike's singletrack: narrow, winding, the woods right up to it (no window).
add_executable(singletrack_test test/singletrack_test.cpp src/stage.cpp src/obstacle.cpp src/view.cpp src/camera.cpp src/course.cpp src/road.cpp src/terrain.cpp
               src/landform.cpp src/scenery.cpp src/meshes.cpp src/biome.cpp src/workout.cpp src/paths.cpp src/profile.cpp)
target_include_directories(singletrack_test PRIVATE src)
target_link_libraries(singletrack_test PRIVATE raylib nlohmann_json::nlohmann_json Threads::Threads)
target_compile_definitions(singletrack_test PRIVATE TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME singletrack COMMAND singletrack_test)

# The chase and first-person cameras on a real road (no window).
add_executable(camera_test test/camera_test.cpp src/camera.cpp src/stage.cpp src/obstacle.cpp src/view.cpp src/course.cpp src/road.cpp
               src/terrain.cpp src/landform.cpp src/scenery.cpp src/meshes.cpp src/biome.cpp src/workout.cpp src/paths.cpp src/profile.cpp)
target_include_directories(camera_test PRIVATE src)
target_link_libraries(camera_test PRIVATE raylib nlohmann_json::nlohmann_json Threads::Threads)
target_compile_definitions(camera_test PRIVATE TRAINER_ROOT="${CMAKE_CURRENT_SOURCE_DIR}" TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME camera COMMAND camera_test)
