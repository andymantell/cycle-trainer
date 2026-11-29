// Workouts from files, for the ride screen's "My workouts" card:
//   .zwo  Zwift's XML workouts (also what whatsonzwift.com and ZWOFactory
//         give): Warmup, Cooldown, Ramp, SteadyState, IntervalsT,
//         FreeRide and MaxEffort, powers as shares of FTP
//   .mrc  the old CompuTrainer text format, minutes against % of FTP
//   .erg  the same, minutes against watts (TrainerRoad, Golden Cheetah and
//         intervals.icu all export these). Watts are ridden as written,
//         whatever the rider's FTP.
// Files go in ~/.config/cycle-trainer/workouts; a few come with the game
// in its own workouts folder.
#pragma once
#include <string>
#include <vector>

#include "workout.h"

struct WorkoutFile {
  std::string path, name, description;
  std::vector<WorkoutStep> steps;
  float minutes() const;
};

// Each fills `out` (but not its path) and returns true, or says why not in `err`.
bool parseZwo(const std::string& text, WorkoutFile* out, std::string* err);
// `percent`: whether the data is % of FTP when the header doesn't say
// (true for .mrc, false for .erg).
bool parseErg(const std::string& text, bool percent, WorkoutFile* out, std::string* err);
// By the file's extension; the name falls back to the file's.
bool loadWorkoutFile(const std::string& path, WorkoutFile* out, std::string* err);

struct WorkoutList {
  std::vector<WorkoutFile> files;   // by name
  std::vector<std::string> broken;  // "file: why", for files that wouldn't read
};
// Every workout file in these folders (not their subfolders).
WorkoutList findWorkouts(const std::vector<std::string>& dirs);
// Where riders put their own: the profiles' folder, then /workouts.
std::string userWorkoutsDir();
