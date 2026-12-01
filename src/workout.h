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

enum class Mode { Climb, Rolling, Intervals, Random, SweetSpot, Pyramid, OverUnders, ThirtyThirty, Tempo, Sprints, Endurance, Recovery, RampTest, Custom };
const char* modeName(Mode m);

// One timed part of a workout read from a file (workout_file.h): a steady
// power, or a ramp from one power to another.
struct WorkoutStep {
  float seconds = 0;
  float startPct = 0, endPct = 0;  // % of FTP (or W, if `watts`); 0: none given; below 0: flat out
  bool watts = false;              // .erg files give watts, not shares of FTP
  std::string label;               // shown on the HUD; empty: named from the power
};

struct WorkoutSpec {
  Mode mode = Mode::Climb;
  int minutes = 45;  // planned length; it carries on after (not intervals)
  int reps = 5, workMin = 4, restMin = 3;  // intervals; random: hilly and easy stretches
  float effortPct = 105;                   // intervals: effort power, % of FTP (over-unders: the overs)
  float underPct = 95;                     // over-unders: the unders, % of FTP
  int setReps = 10;                        // 30/30s: efforts in each set (reps = sets)
  int rampStart = 100, rampStep = 20;      // ramp test: the first step's W, and W more each minute
  float effortGrade = 7;                   // intervals: ramps from this to 1.5% steeper
  float minGrade = -4, maxGrade = 9;       // random: the range; climb: its ramps
  float hillGrade = 6.5f;                  // rolling: steepest hill
  int warmMin = 4, coolMin = 6;            // warm-up (not climb); cool-down (intervals)
  int difficulty = 100;                    // % of each uphill the trainer makes you feel
  int intensity = 100;                     // sessions with targets: each effort's power, % of the recipe
  int control = 0;                         // how the trainer is used: TrainerMode (control.h)
  int resistance = 30;                     // TrainerMode::Resistance: %, 0 to 100
  bool sameRoute = false;                  // ride `seed` again rather than a new one
  int bike = 0;                            // 0 road, 1 mountain bike (Bike)
  int scenery = 0;                         // 0 mixed, 1.. one biome (see biome.h)
  int obstacles = 2;                       // mountain bike: 0 none, 1 gentle, 2 full (obstacle.h)
  float ftp = 230, mass = 82;              // rider and bike, kg
  unsigned seed = 1;
  // Mode::Custom: the workout file picked, by file name, and what it holds
  // (read again from the file each time, so not kept in profiles.json).
  // A named route (route.h), by its id: the ride is that route as made,
  // then a free ride on from its finish. Only the Routes card's.
  std::string route;
  std::string file, title;
  std::vector<WorkoutStep> steps;
};

// The range of WorkoutSpec::intensity, % of the recipe's target powers.
constexpr int kMinIntensity = 70, kMaxIntensity = 130;
// What to call a ride: its kind, or a workout file's own name.
std::string rideName(const WorkoutSpec& s);
// The grade a custom workout's part rides on in hills mode: steeper the
// harder the target, from a slight descent for recoveries to a proper
// climb for VO2 efforts, so the road looks like the effort it asks for.
float gradeForTarget(float pct);
// A name for a part of a workout from its power, for files that don't say.
const char* targetLabel(float pct);

// Whether a kind of ride gives target powers, which ERG can hold.
inline bool hasTargets(Mode m) { return m == Mode::Intervals || m >= Mode::SweetSpot; }
// Whether a ride has efforts for WorkoutSpec::intensity to scale: the
// sessions with targets, less the sprints (flat out), the easy rides and
// the ramp test (which runs to the rider's limit).
inline bool hasIntensity(Mode m) {
  return hasTargets(m) && m != Mode::Sprints && m != Mode::Endurance && m != Mode::Recovery && m != Mode::RampTest;
}

// The starting settings for each kind of ride, as the game has always made them.
inline WorkoutSpec defaultSpec(Mode m) {
  WorkoutSpec s;
  s.mode = m;
  switch (m) {
    case Mode::Climb: s.minGrade = 5, s.maxGrade = 10.5f; break;
    case Mode::Intervals: s.warmMin = 8; break;
    case Mode::Random: s.workMin = 4, s.restMin = 2; break;
    // The structured sessions, from the usual coaching recipes (see the
    // README's workout table for where each comes from).
    case Mode::SweetSpot: s.reps = 3, s.workMin = 10, s.restMin = 5, s.effortPct = 90, s.effortGrade = 4; break;
    case Mode::Pyramid: s.workMin = 5, s.effortPct = 90, s.effortGrade = 4; break;
    case Mode::OverUnders: s.reps = 3, s.workMin = 12, s.restMin = 5, s.effortPct = 105, s.effortGrade = 5; break;
    case Mode::ThirtyThirty: s.reps = 3, s.restMin = 5, s.effortPct = 120, s.effortGrade = 7; break;
    case Mode::Tempo: s.reps = 1, s.workMin = 30, s.restMin = 5, s.effortPct = 82, s.effortGrade = 2.5f; break;
    case Mode::Sprints: s.reps = 8, s.restMin = 3; break;
    default: break;
  }
  if (m >= Mode::SweetSpot) s.warmMin = 10, s.coolMin = 5;
  // The easy rides: endurance (Coggan level 2, 56 to 75% of FTP) and active
  // recovery (level 1, under 55%). One long steady block on gentle road;
  // a recovery ride is easy from the first pedal stroke, so no warm-up.
  if (m == Mode::Endurance) s.reps = 1, s.workMin = 60, s.effortPct = 65, s.effortGrade = 1, s.warmMin = 5, s.coolMin = 5;
  if (m == Mode::Recovery) s.reps = 1, s.workMin = 30, s.effortPct = 50, s.effortGrade = 0, s.warmMin = 0, s.coolMin = 0;
  // The ramp test warms up for 5 minutes, and is best ridden in ERG, which
  // holds each step whatever the gear.
  if (m == Mode::RampTest) s.warmMin = 5, s.control = 1;
  return s;
}

// How many one-minute steps a ramp test's plan has.
int rampSteps(const WorkoutSpec& s);

class WorkoutStream {
 public:
  explicit WorkoutStream(const WorkoutSpec& spec);
  // The next stage: about `target` metres of road, cut at segment ends
  // where it can be.
  std::vector<Segment> nextStage(float target = 4000);
  bool planDone() const { return planIndex_ >= plan_.size(); }
  const WorkoutSpec& spec() const { return spec_; }
  float plannedMinutes() const { return planned_; }  // at the paces the plan assumes

 private:
  WorkoutSpec spec_;
  std::mt19937 rng_;
  std::vector<Segment> plan_;
  size_t planIndex_ = 0;
  float planned_ = 0;
  Segment carry_;  // the rest of a segment cut at a stage end
  bool hasCarry_ = false;
  int phase_ = 0;
  float pushed_ = 0;  // random: minutes into the current hilly stretch
  struct {
    Segment seg;
    bool valid = false;
  } queued_;  // random: the flat half of an easy stretch
  Segment next();
  Segment generate(bool rolling);
  float lengthFor(float minutes, float watts, float grade) const;
  float speed(float watts, float grade) const;  // steadySpeed on this spec's bike
};

// The grade on which `watts` holds `speed` m/s: what makes an over feel
// harder than an under while the road runs on at the same pace.
float gradeFor(float watts, float speed, float mass, float crr = 0.005f, float cda = 0.32f);

// Speed (m/s) a rider holds at a steady power on a grade.
// crr and cda default to a road bike on tarmac.
float steadySpeed(float watts, float gradePct, float mass, float crr = 0.005f, float cda = 0.32f);
