// Calibrating the trainer: a spin-down. The rider speeds the flywheel
// up, stops pedalling and lets it coast to a stop; the trainer times the
// coast to learn its own friction, which makes its power numbers right.
//
// Two ways it goes:
//   the trainer's own   FTMS Spin Down Control: the trainer sets the speed
//                       to reach, says when to stop pedalling and whether
//                       it worked (see ftms.h)
//   guided coast        for a trainer that doesn't offer that (the Zwift
//                       Hub may not): the game walks the rider through the
//                       same coast. A Hub on firmware 4.0.1 or later
//                       calibrates itself on any coast of 5 s or more from
//                       15 km/h, once it has been ridden a minute and
//                       isn't in ERG (Zwift Insider, April 2023), so the
//                       guided coast gives it exactly that.
// Calibration is only the logic; the menu draws it (Menu::calibrateScreen).
#pragma once
#include <string>

#include "ftms.h"

class Calibration {
 public:
  enum class Step { Waiting, Asking, Ride, SpeedUp, Coast, Done, Failed };
  struct Input {
    double t = 0;           // s, any clock
    bool live = false;      // the trainer is connected and sending data
    float speedKmh = -1;    // below zero: it doesn't say
    float watts = 0;
    ftms::SpinDown spin;    // the trainer's own spin-down, if asked for
  };
  // Returns true when the trainer should be asked to start its spin-down.
  bool update(const Input& in);
  Step step() const { return step_; }
  bool guided() const { return guided_; }
  float targetKmh() const { return target_; }
  float speedKmh() const { return speed_; }
  // 0..1 through the step: the minute's riding, or the hold at speed.
  float progress() const { return progress_; }
  std::string title() const;
  std::string detail() const;

  // Guided: how long to ride before the coast, the speed to reach and hold,
  // and what counts as stopped or as pedalling again.
  static constexpr float kRideFirst = 60, kTargetKmh = 32, kHold = 3, kStoppedKmh = 3, kPedalWatts = 50;
  static constexpr float kAskTimeout = 6, kSpinTimeout = 120, kCoastMax = 45;

 private:
  void to(Step s, double t, const std::string& note = "");
  Step step_ = Step::Waiting;
  bool guided_ = false;
  double since_ = 0, last_ = -1;
  float ridden_ = 0, held_ = 0, target_ = kTargetKmh, speed_ = -1, progress_ = 0;
  std::string note_;  // why it failed, or a nudge ("That was pedalling")
};
