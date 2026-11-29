// What the HUD tells the rider mid-workout, worked out without a window so
// the tests can check it: power smoothed over three seconds, the power
// zone that falls in, how long is left of this part of the workout and
// what comes next, when to nudge the cadence up in ERG, and when to drink.
#pragma once
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "course.h"

// Power averaged over the last three seconds of riding, as most head units
// show it: steady enough to ride to, quick enough to see an effort start.
class PowerAverage {
 public:
  explicit PowerAverage(float window = 3) : window_(window) {}
  void add(float watts, float dt);
  float value() const;  // 0 before any riding
  void reset() { samples_.clear(), sum_ = span_ = 0; }

 private:
  float window_;
  std::deque<std::pair<float, float>> samples_;  // watts, seconds
  float sum_ = 0, span_ = 0;                     // watt-seconds, seconds
};

// Power zones as a share of FTP, in the usual seven (Coggan's levels, as
// TrainingPeaks gives them): 1 recovery to 7 sprint. 0 with no FTP.
int powerZone(float watts, float ftp);
// "Threshold"; for riders under 14 plain words instead ("Hard").
const char* zoneName(int zone, bool young);

// The part of the workout the rider is on: consecutive segments with the
// same label (both halves of a recovery are one), carried on into the
// next stage when it's to hand.
struct StepInfo {
  bool valid = false;
  float left = 0;      // seconds to its end, at the paces below
  float progress = 0;  // 0..1, by distance on the stages given (see StepTimer)
  bool hasNext = false;
  std::string nextLabel;
  float nextTarget = 0;  // % of FTP; 0 none, -1 flat out
  float nextSecs = 0;
};

// How fast the rider is expected to go, for turning road into time: each
// segment at its target power (or the power now, where there's no target),
// except the last ten seconds or so of this one, at the speed they're doing.
struct Pace {
  float speed = 0;   // m/s now
  float watts = 0;   // the rider's power now (3 s)
  float ftp = 0;
  float mass = 82, crr = 0.005f, cda = 0.32f;
  float difficulty = 1;  // the share of each uphill felt
};

// `courses`: the stage being ridden, then (if built) the one after; null
// entries are skipped. `s`: distance along the first.
StepInfo stepAt(const std::vector<const Course*>& courses, float s, const Pace& p);

// How long the rider has been on the current part, by the clock, so a part
// that began on the stage before still shows its true progress.
struct StepTimer {
  std::string label;
  bool effort = false, started = false;
  float start = 0;
  // Seconds into the part `seg` is in, at ride time `t`.
  float elapsed(const Segment& seg, float t);
  // 0..1: time ridden over time ridden plus time left.
  static float progress(float elapsed, float left) { return elapsed + left > 0 ? elapsed / (elapsed + left) : 0; }
};

// Time left as "4:05" or "1:02:30", rounded up so it reaches 0:00 as the
// part ends.
std::string countdownText(float secs);

// ERG holds the power whatever the cadence, so a rider who lets it drop
// ends up grinding a big force (and, on some trainers, stalls). Shows once
// the cadence has stayed low for a few seconds; clears once it's back up.
struct CadenceHint {
  static constexpr float kLow = 75, kGood = 80, kAfter = 4, kClear = 2;
  bool showing = false;
  float low = 0, ok = 0;  // seconds below kLow, at or above kGood
  // `active`: in ERG with the trainer holding a power, pedalling.
  bool update(float rpm, bool active, float dt);
};

// A reminder to drink every quarter of an hour, held back during an effort
// (unless the effort runs on long past the reminder).
struct DrinkPrompt {
  static constexpr float kEvery = 15 * 60, kHoldMax = 5 * 60;
  float last = 0;  // ride time of the last reminder, s
  // True once when a reminder is due.
  bool update(float rideTime, bool inEffort);
};
