#include "workout.h"

#include <algorithm>
#include <cmath>

const char* modeName(Mode m) {
  switch (m) {
    case Mode::Climb: return "Big climb";
    case Mode::Rolling: return "Rolling hills";
    case Mode::Intervals: return "Intervals";
    case Mode::Random: return "Random";
    case Mode::SweetSpot: return "Sweet spot";
    case Mode::Pyramid: return "Pyramid";
    case Mode::OverUnders: return "Over-unders";
    case Mode::ThirtyThirty: return "30/30s";
    case Mode::Tempo: return "Tempo";
    case Mode::Sprints: return "Sprints";
    case Mode::Endurance: return "Endurance";
    case Mode::Recovery: return "Recovery";
    case Mode::RampTest: return "FTP ramp test";
    case Mode::Custom: return "My workouts";
  }
  return "";
}

std::string rideName(const WorkoutSpec& s) {
  if (s.mode == Mode::Custom && !s.title.empty()) return s.title;
  return modeName(s.mode);
}

float gradeForTarget(float pct) { return std::clamp(0.5f + (pct - 60) * 0.12f, -2.0f, 9.0f); }

const char* targetLabel(float pct) {
  if (pct < 60) return "Easy";
  if (pct < 76) return "Endurance";
  if (pct < 88) return "Tempo";
  if (pct < 95) return "Sweet spot";
  if (pct < 106) return "Threshold";
  return "Hard";
}

int rampSteps(const WorkoutSpec& s) {
  // On to twice FTP, and never fewer than 15 steps: past where anyone's
  // test ends, so the steps don't run out first.
  const int step = std::max(5, s.rampStep);
  return std::max(15, int(std::ceil((2 * s.ftp - float(s.rampStart)) / float(step))) + 1);
}

float steadySpeed(float watts, float gradePct, float mass, float crr, float cda) {
  const float G = 9.81f, rho = 1.1f;
  float th = std::atan(gradePct / 100.0f);
  auto need = [&](float v) { return v * (mass * G * (std::sin(th) + crr * std::cos(th)) + 0.5f * rho * cda * v * v); };
  float lo = 0.5f, hi = 25.0f;  // bisection: need() rises with speed above the climbing range
  for (int i = 0; i < 40; i++) {
    float mid = (lo + hi) / 2;
    (need(mid) > watts ? hi : lo) = mid;
  }
  return lo;
}

float gradeFor(float watts, float speed, float mass, float crr, float cda) {
  float lo = -15, hi = 25;  // steadySpeed falls as the grade rises
  for (int i = 0; i < 40; i++) {
    float mid = (lo + hi) / 2;
    (steadySpeed(watts, mid, mass, crr, cda) > speed ? lo : hi) = mid;
  }
  return (lo + hi) / 2;
}

float WorkoutStream::speed(float watts, float grade) const {
  Bike b = Bike(spec_.bike);
  return steadySpeed(watts, grade, spec_.mass, bikeCrr(b), bikeCda(b));
}

float WorkoutStream::lengthFor(float minutes, float watts, float grade) const {
  return speed(watts, grade) * minutes * 60.0f;
}

WorkoutStream::WorkoutStream(const WorkoutSpec& spec) : spec_(spec), rng_(spec.seed) {
  std::uniform_real_distribution<float> u(0, 1);
  auto pick = [&](float a, float b) { return a + (b - a) * u(rng_); };
  const float ftp = spec.ftp;
  float& planned = planned_;  // minutes
  // `watts`: the power the plan expects there, for its running time.
  auto add = [&](float len, float g, const std::string& label, bool effort = false, float watts = 0) {
    plan_.push_back({len, g, label, effort});
    if (watts <= 0) watts = ftp * (effort ? 1.0f : 0.75f);
    planned += len / std::max(0.5f, speed(watts, g)) / 60.0f;
  };
  // A timed piece ridden at `pct` of FTP on grade `g`, with that target shown.
  // The efforts scale with the intensity (what "too easy" and "too hard"
  // step); warm-ups, recoveries and cool-downs stay as the recipe has them.
  const float intensity = float(std::clamp(spec.intensity, kMinIntensity, kMaxIntensity)) / 100.0f;
  auto block = [&](float minutes, float pct, float g, const std::string& label, bool effort) {
    if (minutes <= 0) return;
    if (effort) pct *= intensity;
    float w = ftp * std::max(pct, 30.0f) / 100.0f;
    add(lengthFor(minutes, w, g), g, label, effort, w);
    plan_.back().target = pct;
  };
  // The easy rides warm up and cool down no harder than the ride itself.
  const bool easyRide = spec.mode == Mode::Endurance || spec.mode == Mode::Recovery;
  const float easyCap = easyRide ? spec.effortPct : 1000.0f;
  auto warmUp = [&]() {
    block(spec.warmMin * 0.5f, std::min(60.0f, easyCap - 10), 1, "Warm-up", false);
    block(spec.warmMin * 0.5f, std::min(70.0f, easyCap), 3, "Warm-up", false);
  };
  auto coolDown = [&]() { block(float(spec.coolMin), std::min(50.0f, easyCap - 5), -1, "Cool-down", false); };
  // Over the top, down the far side, then flat to the next one.
  auto recover = [&](float minutes, const char* label = "Recover") {
    block(minutes * 0.5f, 40, -3, label, false);
    block(minutes * 0.5f, 55, 0.5f, label, false);
  };
  auto of = [](const char* what, int i, int n) { return std::string(what) + " " + std::to_string(i) + " of " + std::to_string(n); };

  switch (spec.mode) {
    case Mode::Climb: {
      // An approach along the valley, the climb in ramps that vary, a
      // summit, then a long descent and easy rolling road.
      add(pick(900, 1600), pick(0.5f, 2.0f), "Approach");
      add(pick(300, 600), pick(3.0f, 4.5f), "Approach");
      float climbMin = spec.minutes * 0.65f, t = 0;
      const float lo = std::min(spec.minGrade, spec.maxGrade), hi = std::max(spec.minGrade, spec.maxGrade);
      while (t < climbMin) {
        float g = pick(lo, hi);
        if (u(rng_) < 0.18f) g = pick(lo * 0.6f, lo * 0.9f);  // a brief easing
        float len = pick(250, 700);
        add(len, g, "The climb", true);
        t += len / speed(ftp * 0.88f, g) / 60.0f;
      }
      add(pick(1800, 2600), -pick(5.0f, 7.0f), "Descent");
      break;
    }
    case Mode::Intervals: {
      // Every part has a target power, so ERG can hold the whole session.
      if (spec.warmMin > 0) warmUp();
      for (int r = 1; r <= spec.reps; r++) {
        float g = std::max(0.5f, pick(spec.effortGrade - 1.0f, spec.effortGrade + 1.5f));
        block(float(spec.workMin), spec.effortPct, g, of("Effort", r, spec.reps), true);
        if (r < spec.reps) recover(float(spec.restMin));
      }
      if (spec.coolMin > 0) coolDown();
      break;
    }
    case Mode::SweetSpot:
    case Mode::Tempo: {
      // Long steady blocks on a steady climb (sweet spot) or a false flat (tempo).
      warmUp();
      const char* what = spec.mode == Mode::Tempo ? "Tempo" : "Sweet spot";
      for (int r = 1; r <= spec.reps; r++) {
        block(float(spec.workMin), spec.effortPct, spec.effortGrade, spec.reps > 1 ? of(what, r, spec.reps) : what, true);
        if (r < spec.reps) recover(float(spec.restMin));
      }
      coolDown();
      break;
    }
    case Mode::Endurance:
    case Mode::Recovery: {
      // One long steady ride at a set power, on gentle road that rises and
      // falls a little round the set grade, in pieces of 3 to 8 minutes.
      // Not an effort: no red gantries, no countdowns, just the power to hold.
      const bool endurance = spec.mode == Mode::Endurance;
      const char* what = endurance ? "Endurance" : "Easy spin";
      const float swing = endurance ? 1.5f : 0.75f;
      if (spec.warmMin > 0) warmUp();
      float left = float(spec.workMin);
      while (left > 0.01f) {
        float m = std::min(left, pick(3, 8));
        if (left - m < 2) m = left;  // no scrap at the end
        float g = std::clamp(spec.effortGrade + pick(-swing, swing), -1.5f, 8.0f);
        block(m, spec.effortPct, g, what, false);
        left -= m;
      }
      if (spec.coolMin > 0) coolDown();
      break;
    }
    case Mode::Pyramid: {
      // Blocks shortening from the top length to a minute, each rest a
      // minute shorter than the block before it: 5, 4, 3, 2, 1 with 4, 3, 2, 1.
      warmUp();
      for (int m = spec.workMin; m >= 1; m--) {
        block(float(m), spec.effortPct, spec.effortGrade, std::to_string(m) + " min block", true);
        if (m > 1) recover(float(m - 1));
      }
      coolDown();
      break;
    }
    case Mode::OverUnders: {
      // Each set alternates 2 minutes under FTP and 2 minutes over it. The
      // road runs on at the unders' pace; the overs are steeper to match.
      warmUp();
      const Bike b = Bike(spec.bike);
      const float underW = ftp * spec.underPct * intensity / 100.0f, overW = ftp * spec.effortPct * intensity / 100.0f;
      const float v = speed(underW, spec.effortGrade);
      const float gOver = gradeFor(overW, v, spec.mass, bikeCrr(b), bikeCda(b));
      for (int r = 1; r <= spec.reps; r++) {
        for (float t = 0; t < spec.workMin - 0.01f; t += 2) {
          bool over = int(t / 2) % 2 == 1;
          float len = std::min(2.0f, spec.workMin - t);
          block(len, over ? spec.effortPct : spec.underPct, over ? gOver : spec.effortGrade,
                (over ? "Over" : "Under") + std::string("  \xC2\xB7  set ") + std::to_string(r), true);
        }
        if (r < spec.reps) recover(float(spec.restMin));
      }
      coolDown();
      break;
    }
    case Mode::ThirtyThirty: {
      // Sets of 30 seconds hard up a kicker, 30 seconds easy down the far
      // side; a longer recovery between sets.
      warmUp();
      for (int set = 1; set <= spec.reps; set++) {
        for (int r = 1; r <= spec.setReps; r++) {
          block(0.5f, spec.effortPct, spec.effortGrade, of("Hard", r, spec.setReps) + ", set " + std::to_string(set), true);
          block(0.5f, 50, -2, "Easy", false);
        }
        if (set < spec.reps) recover(float(spec.restMin));
      }
      coolDown();
      break;
    }
    case Mode::Sprints: {
      // Flat out for about 10 seconds on flat road, between gantries, then
      // easy riding until the next.
      warmUp();
      for (int r = 1; r <= spec.reps; r++) {
        block(10.0f / 60, 250, 0.5f, of("Sprint!", r, spec.reps), false);
        plan_.back().effort = true;  // flat out, whatever the intensity
        plan_.back().target = -1;
        if (r < spec.reps) block(float(spec.restMin), 55, 0.5f, "Easy", false);
      }
      coolDown();
      break;
    }
    case Mode::RampTest: {
      // A ramp test: after the warm-up, one-minute steps from rampStart,
      // rampStep W more each minute, until the rider can't hold it and
      // ends the ride (see ftp.h for what it makes of that). The road runs
      // on at the first step's pace and each step is steeper, so it works
      // as hills too; ERG holds the steps exactly.
      warmUp();
      const Bike b = Bike(spec.bike);
      const float v = speed(float(spec.rampStart), 1.0f);
      const int steps = rampSteps(spec);
      for (int i = 0; i < steps; i++) {
        const float w = float(spec.rampStart + i * spec.rampStep);
        const float g = std::max(1.0f, gradeFor(w, v, spec.mass, bikeCrr(b), bikeCda(b)));
        block(1, w / std::max(ftp, 1.0f) * 100, g, "Step " + std::to_string(i + 1) + ": " + std::to_string(int(w)) + " W", true);
      }
      coolDown();
      break;
    }
    case Mode::Custom: {
      // A workout from a file: each part at its target, on a grade that
      // matches it. Ramps go up (or down) in steps of a minute or less.
      // Parts with no target ride as gently rolling road; flat-out parts
      // as sprints, on the flat.
      for (const WorkoutStep& st : spec.steps) {
        if (st.seconds <= 0) continue;
        const float minutes = st.seconds / 60;
        auto pct = [&](float v) { return st.watts && v > 0 ? v / std::max(ftp, 1.0f) * 100 : v; };
        const float a = std::min(pct(st.startPct), 300.0f), b = std::min(pct(st.endPct), 300.0f);
        if (a < 0) {
          block(minutes, 250, 0.5f, st.label.empty() ? "Flat out!" : st.label, true);
          plan_.back().target = -1;
          continue;
        }
        if (a == 0 && b == 0) {
          add(lengthFor(minutes, ftp * 0.65f, 1), 1, st.label.empty() ? "Free ride" : st.label, false, ftp * 0.65f);
          continue;
        }
        const int n = a == b ? 1 : std::max(2, int(std::ceil(st.seconds / 60)));
        for (int i = 0; i < n; i++) {
          float p = a + (b - a) * (float(i) + 0.5f) / float(n);
          block(minutes / float(n), p, gradeForTarget(p), st.label.empty() ? targetLabel(p) : st.label, p >= 88);
        }
      }
      break;
    }
    case Mode::Rolling:
    case Mode::Random:
      if (spec.warmMin > 0) add(lengthFor(float(spec.warmMin), ftp * 0.6f, 1), 1.0f, "Warm-up");
      while (planned < spec.minutes) {
        Segment g = generate(spec.mode == Mode::Rolling);
        add(g.length, g.grade, g.label, g.effort);
      }
      break;
  }
}

Segment WorkoutStream::next() {
  if (planIndex_ < plan_.size()) return plan_[planIndex_++];
  // Past the plan: a free ride on rolling road, or more random road with
  // its easy stretches still named, so the rider knows a rest is a rest.
  Segment s = generate(spec_.mode != Mode::Random);
  if (s.label != "Easy") s.label = "Free ride";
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
      case 0: return {pick(300, 1100), pick(std::min(2.0f, spec_.hillGrade), spec_.hillGrade), "Rolling", false};
      case 1: return {pick(100, 300), pick(0.0f, 1.5f), "Rolling", false};
      case 2: return {pick(300, 900), -pick(1.0f, std::max(1.0f, spec_.hillGrade * 0.77f)), "Rolling", false};
      default: return {pick(200, 700), pick(-0.5f, 1.5f), "Rolling", false};
    }
  }
  // Random: a hilly stretch of grades across the range, for about
  // `workMin` minutes, then an easy stretch of `restMin`: over the top and
  // down, then flat. Intervals in all but name.
  const float ftp = spec_.ftp, pace = ftp * 0.85f;
  if (queued_.valid) {
    queued_.valid = false;
    return queued_.seg;
  }
  if (pushed_ >= float(spec_.workMin)) {
    pushed_ = 0;
    if (spec_.restMin > 0) {
      queued_ = {{lengthFor(spec_.restMin * 0.5f, ftp * 0.55f, 0.5f), 0.5f, "Easy", false}, true};
      return {lengthFor(spec_.restMin * 0.5f, ftp * 0.4f, -3), -3.0f, "Easy", false};
    }
  }
  float g = pick(spec_.minGrade, spec_.maxGrade);
  float left = float(spec_.workMin) - pushed_;  // minutes
  float len = std::min(pick(200, 900), std::max(150.0f, lengthFor(left, pace, g)));
  pushed_ += len / steadySpeed(pace, g, spec_.mass) / 60.0f;
  return {len, g, g > 5 ? "Steep" : "Mixed", g > 5};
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
