// Workouts as road. A workout is a stream of segments (length, grade): a
// big climb, rolling hills, intervals turned into steep ramps with easy
// stretches between, or a random mix. Time-based parts become distances
// through the rider's expected speed at a given power. When the plan runs
// out the road keeps going as a free ride.
#pragma once
#include <random>
#include <string>
#include <vector>

#include "course.h"

enum class Mode { Climb, Rolling, Intervals, Random };
const char* modeName(Mode m);

struct WorkoutSpec {
  Mode mode = Mode::Climb;
  int minutes = 45;  // planned length; it carries on after
  int reps = 5, workMin = 4, restMin = 3;  // intervals
  float minGrade = -4, maxGrade = 9;       // random
  float ftp = 230, mass = 82;              // rider and bike, kg
  unsigned seed = 1;
};

class WorkoutStream {
 public:
  explicit WorkoutStream(const WorkoutSpec& spec);
  // The next stage: about `target` metres of road, cut at segment ends
  // where it can be.
  std::vector<Segment> nextStage(float target = 4000);
  bool planDone() const { return planIndex_ >= plan_.size(); }
  const WorkoutSpec& spec() const { return spec_; }

 private:
  WorkoutSpec spec_;
  std::mt19937 rng_;
  std::vector<Segment> plan_;
  size_t planIndex_ = 0;
  Segment carry_;  // the rest of a segment cut at a stage end
  bool hasCarry_ = false;
  int phase_ = 0, sinceRest_ = 0;
  Segment next();
  Segment generate(bool rolling);
  float lengthFor(float minutes, float watts, float grade) const;
};

// Speed (m/s) a rider holds at a steady power on a grade.
float steadySpeed(float watts, float gradePct, float mass);
