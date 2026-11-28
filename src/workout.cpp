#include "workout.h"

#include <algorithm>
#include <cmath>

const char* modeName(Mode m) {
  switch (m) {
    case Mode::Climb: return "Big climb";
    case Mode::Rolling: return "Rolling hills";
    case Mode::Intervals: return "Intervals";
    case Mode::Random: return "Random";
  }
  return "";
}

float steadySpeed(float watts, float gradePct, float mass) {
  const float G = 9.81f, crr = 0.005f, cda = 0.32f, rho = 1.1f;
  float th = std::atan(gradePct / 100.0f);
  auto need = [&](float v) { return v * (mass * G * (std::sin(th) + crr * std::cos(th)) + 0.5f * rho * cda * v * v); };
  float lo = 0.5f, hi = 25.0f;  // bisection: need() rises with speed above the climbing range
  for (int i = 0; i < 40; i++) {
    float mid = (lo + hi) / 2;
    (need(mid) > watts ? hi : lo) = mid;
  }
  return lo;
}

float WorkoutStream::lengthFor(float minutes, float watts, float grade) const {
  return steadySpeed(watts, grade, spec_.mass) * minutes * 60.0f;
}

WorkoutStream::WorkoutStream(const WorkoutSpec& spec) : spec_(spec), rng_(spec.seed) {
  std::uniform_real_distribution<float> u(0, 1);
  auto pick = [&](float a, float b) { return a + (b - a) * u(rng_); };
  const float ftp = spec.ftp;
  float planned = 0;  // minutes
  auto add = [&](float len, float g, const std::string& label, bool effort = false) {
    plan_.push_back({len, g, label, effort});
    planned += len / std::max(0.5f, steadySpeed(ftp * (effort ? 1.0f : 0.75f), g, spec_.mass)) / 60.0f;
  };

  switch (spec.mode) {
    case Mode::Climb: {
      // An approach along the valley, the climb in ramps that vary, a
      // summit, then a long descent and easy rolling road.
      add(pick(900, 1600), pick(0.5f, 2.0f), "Approach");
      add(pick(300, 600), pick(3.0f, 4.5f), "Approach");
      float climbMin = spec.minutes * 0.65f, t = 0;
      while (t < climbMin) {
        float g = pick(5.0f, 10.5f);
        if (u(rng_) < 0.18f) g = pick(3.0f, 4.5f);  // a brief easing
        float len = pick(250, 700);
        add(len, g, "The climb", true);
        t += len / steadySpeed(ftp * 0.88f, g, spec_.mass) / 60.0f;
      }
      add(pick(1800, 2600), -pick(5.0f, 7.0f), "Descent");
      break;
    }
    case Mode::Intervals: {
      add(lengthFor(4, ftp * 0.6f, 1), 1.0f, "Warm-up");
      add(lengthFor(4, ftp * 0.7f, 3), 3.0f, "Warm-up");
      for (int r = 1; r <= spec.reps; r++) {
        float g = pick(6.0f, 8.5f);
        add(lengthFor(float(spec.workMin), ftp * 1.05f, g), g,
            "Effort " + std::to_string(r) + " of " + std::to_string(spec.reps), true);
        if (r < spec.reps) {
          // Over the top, down the far side, then flat to the next one.
          add(lengthFor(spec.restMin * 0.5f, ftp * 0.4f, -3), -3.0f, "Recover");
          add(lengthFor(spec.restMin * 0.5f, ftp * 0.55f, 0.5f), 0.5f, "Recover");
        }
      }
      add(lengthFor(6, ftp * 0.5f, -1), -1.0f, "Cool-down");
      break;
    }
    case Mode::Rolling:
    case Mode::Random:
      add(lengthFor(4, ftp * 0.6f, 1), 1.0f, "Warm-up");
      while (planned < spec.minutes) {
        Segment g = generate(spec.mode == Mode::Rolling);
        add(g.length, g.grade, g.label, g.effort);
      }
      break;
  }
}

Segment WorkoutStream::next() {
  if (planIndex_ < plan_.size()) return plan_[planIndex_++];
  // Past the plan: a free ride on rolling road (or more random road).
  Segment s = generate(spec_.mode != Mode::Random);
  s.label = "Free ride";
  s.effort = false;
  return s;
}

Segment WorkoutStream::generate(bool rolling) {
  std::uniform_real_distribution<float> u(0, 1);
  auto pick = [&](float a, float b) { return a + (b - a) * u(rng_); };
  if (rolling) {
    // Up, over, down, along: a hill in four parts, in turn.
    phase_ = (phase_ + 1) % 4;
    switch (phase_) {
      case 0: return {pick(300, 1100), pick(2.0f, 6.5f), "Rolling", false};
      case 1: return {pick(100, 300), pick(0.0f, 1.5f), "Rolling", false};
      case 2: return {pick(300, 900), -pick(1.0f, 5.0f), "Rolling", false};
      default: return {pick(200, 700), pick(-0.5f, 1.5f), "Rolling", false};
    }
  }
  // Random: grades across the range, with a rest after every few.
  if (++sinceRest_ > 2 + int(u(rng_) * 3)) {
    sinceRest_ = 0;
    return {pick(300, 800), u(rng_) < 0.5f ? pick(-4.0f, -1.5f) : pick(0.0f, 1.0f), "Rest", false};
  }
  float g = pick(spec_.minGrade, spec_.maxGrade);
  return {pick(200, 900), g, g > 5 ? "Steep" : "Mixed", g > 5};
}

std::vector<Segment> WorkoutStream::nextStage(float target) {
  std::vector<Segment> out;
  float len = 0;
  auto take = [&]() {
    Segment s = hasCarry_ ? carry_ : next();
    hasCarry_ = false;
    return s;
  };
  auto putBack = [&](const Segment& s) {
    carry_ = s;
    hasCarry_ = true;
  };
  while (len < target) {
    Segment s = take();
    // A climb gets a stage to itself, foot to top and a little way over,
    // so its summit and the land round it are all on one diorama.
    if (s.effort && spec_.mode == Mode::Climb) {
      if (!out.empty()) {
        putBack(s);
        break;
      }
      while (s.effort) {
        out.push_back(s);
        len += s.length;
        s = take();
      }
      Segment over = s;
      over.length = std::min(s.length, 400.0f);
      out.push_back(over);
      if (s.length > over.length + 50) {
        s.length -= over.length;
        putBack(s);
      }
      break;
    }
    if (len + s.length > target + 600 && s.length > 900) {
      // Too long to fit: cut it, keeping the rest for the next stage.
      Segment rest = s;
      s.length = std::max(300.0f, target - len);
      rest.length -= s.length;
      if (rest.length > 50) putBack(rest);
    }
    out.push_back(s);
    len += s.length;
  }
  return out;
}
