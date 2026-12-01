#pragma once
// The command line (see main.cpp for what each option does).
#include <string>

struct Args {
  std::string shot, mode = "climb", view = "follow", bike = "road", obstacles = "full", biome = "mixed", lod = "auto";
  std::string route;   // --route ID: a named route (courses/ID.json), with --stage N to start on its Nth stage
  int stage = 1;
  std::string camera;  // --camera: the profile's if not given
  float secs = 0, zoom = 1, bench = 0, at = -1;
  bool benchTour = false;  // --bench tour: the benchmark's tour of the heavy places (benchmark.h)
  int difficulty = 100;
  std::string trainerMode = "hills";  // --trainer-mode hills|erg|resistance
  std::string shading;                // --shading flat|smooth: the land's, over the setting
  unsigned seed = 0;
  int w = 0, h = 0;
  std::string quality;  // --quality: the saved one if not given (Medium for --shot)
  int msaa = -1;        // --msaa N: antialiasing samples over the quality's (0 off); -1 the quality's
  bool windowed = false, noUpdate = false, fps = false, fake = false, noSound = false, ghost = false;
  int screen = 0;  // which menu screen a --view menu shot shows
  std::string model;   // --view models: which models (all of them if empty)
  float yaw = 25, pitch = 24;
};

Args parseArgs(int argc, char** argv);
