#include "calibrate.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

void Calibration::to(Step s, double t, const std::string& note) {
  step_ = s;
  since_ = t;
  held_ = 0;
  progress_ = 0;
  note_ = note;
}

bool Calibration::update(const Input& in) {
  using P = ftms::SpinDown::Phase;
  const float dt = last_ < 0 ? 0 : float(std::clamp(in.t - last_, 0.0, 1.0));
  last_ = in.t;
  speed_ = in.speedKmh;
  const double in_step = in.t - since_;
  if (step_ == Step::Done || step_ == Step::Failed) return false;
  if (step_ != Step::Waiting && !in.live) {
    to(Step::Failed, in.t, "The trainer disconnected.");
    return false;
  }
  switch (step_) {
    case Step::Waiting:
      if (in.live) {
        to(Step::Asking, in.t);
        return true;
      }
      return false;
    case Step::Asking:
      if (in.spin.phase == P::SpeedUp) {
        guided_ = false;
        target_ = in.spin.lowKmh > 0 ? in.spin.lowKmh : kTargetKmh;
        to(Step::SpeedUp, in.t);
      } else if (in.spin.phase == P::Unsupported || in.spin.phase == P::Failed || in_step > kAskTimeout) {
        // No spin-down of its own: the guided coast instead.
        guided_ = true;
        target_ = kTargetKmh;
        to(ridden_ >= kRideFirst ? Step::SpeedUp : Step::Ride, in.t);
      }
      if (in.watts > 30) ridden_ += dt;
      return false;
    default: break;
  }

  if (!guided_) {
    // The trainer runs it; this only follows along.
    if (in.spin.phase == P::Done) to(Step::Done, in.t);
    else if (in.spin.phase == P::Failed)
      to(Step::Failed, in.t, in.spin.why.empty() ? "The trainer said it didn't work." : "The trainer said: " + in.spin.why + ".");
    else if (in.spin.phase == P::Coast && step_ != Step::Coast) to(Step::Coast, in.t);
    else if (in.spin.phase == P::Idle) to(Step::Failed, in.t, "The spin-down was stopped.");
    else if (in_step > (step_ == Step::Coast ? kCoastMax : kSpinTimeout))
      to(Step::Failed, in.t, "The trainer didn't finish. Try again after a 10 minute warm-up.");
    if (step_ == Step::SpeedUp && in.speedKmh >= 0) progress_ = std::clamp(in.speedKmh / target_, 0.0f, 1.0f);
    return false;
  }

  // Guided.
  switch (step_) {
    case Step::Ride:
      if (in.watts > 30) ridden_ += dt;
      progress_ = std::min(1.0f, ridden_ / kRideFirst);
      if (ridden_ >= kRideFirst) to(Step::SpeedUp, in.t);
      break;
    case Step::SpeedUp:
      if (in.speedKmh < 0) {
        to(Step::Failed, in.t, "The trainer doesn't send its speed, so the game can't time a coast.");
        break;
      }
      held_ = in.speedKmh >= target_ ? held_ + dt : 0;
      progress_ = in.speedKmh >= target_ ? std::min(1.0f, held_ / kHold) : 0;
      if (held_ >= kHold) to(Step::Coast, in.t);
      break;
    case Step::Coast:
      if (in.watts > kPedalWatts && in_step > 2) {
        to(Step::SpeedUp, in.t, "That was pedalling. Speed up again, then keep your feet still.");
        break;
      }
      if (in.speedKmh >= 0 && in.speedKmh < kStoppedKmh) to(Step::Done, in.t);
      else if (in_step > kCoastMax) to(Step::Done, in.t);
      break;
    default: break;
  }
  return false;
}

std::string Calibration::title() const {
  switch (step_) {
    case Step::Waiting: return "Looking for the trainer";
    case Step::Asking: return "Asking the trainer";
    case Step::Ride: return "Ride steadily for a minute";
    case Step::SpeedUp: return "Speed up";
    case Step::Coast: return "Stop pedalling";
    case Step::Done: return "Calibrated";
    case Step::Failed: return "Calibration didn't finish";
  }
  return "";
}

std::string Calibration::detail() const {
  char buf[200];
  switch (step_) {
    case Step::Waiting: return "Turn the trainer on and pedal to wake it.";
    case Step::Asking: return "Keep pedalling gently.";
    case Step::Ride:
      std::snprintf(buf, sizeof buf, "A warm trainer calibrates better. %d s to go.", int(std::ceil(kRideFirst * (1 - progress_))));
      return buf;
    case Step::SpeedUp:
      if (!note_.empty()) return note_;
      std::snprintf(buf, sizeof buf, guided_ ? "Get above %.0f km/h and hold it for a few seconds." : "Get above %.0f km/h. The trainer will say when to stop.",
                    target_);
      return buf;
    case Step::Coast: return "Feet still, and let the wheel coast down to a stop.";
    case Step::Done:
      return guided_ ? "Coast done. A Zwift Hub (firmware 4.0.1 or later) calibrates itself on a coast like this."
                     : "The trainer timed its spin-down and saved the result.";
    case Step::Failed: return note_;
  }
  return "";
}
