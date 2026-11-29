#include "control.h"

#include <algorithm>
#include <cmath>

#include "ride.h"

const char* trainerModeName(TrainerMode m) {
  switch (m) {
    case TrainerMode::Erg: return "ERG";
    case TrainerMode::Resistance: return "Resistance";
    default: return "Hills";
  }
}

bool TrainerAsk::differs(const TrainerAsk& last) const {
  if (kind != last.kind) return true;
  switch (kind) {
    case Grade: return std::fabs(grade - last.grade) >= 0.05f || std::fabs(gear - last.gear) >= 0.001f;
    case Power: return watts != last.watts;
    case Level: return std::fabs(level - last.level) >= 0.005f;
  }
  return true;
}

TrainerAsk trainerAsk(const ControlInput& in) {
  TrainerAsk a;
  TrainerMode mode = in.young ? TrainerMode::Hills : in.mode;
  if (mode == TrainerMode::Erg && !in.ergSupported) mode = TrainerMode::Hills;
  if (mode == TrainerMode::Resistance) {
    // Kept while paused too: a fixed lever doesn't move.
    a.kind = TrainerAsk::Level;
    a.level = std::clamp(in.resistance, 0.0f, 1.0f);
    return a;
  }
  // Not riding, or stopped: a flat road, so the pedals turn freely.
  if (!in.course || in.paused) return a;
  if (mode == TrainerMode::Erg && in.ftp > 0) {
    const Segment* seg = in.course->segmentAt(in.s);
    if (seg && seg->target > 0) {
      a.kind = TrainerAsk::Power;
      // To the nearest 5 W, as the HUD shows it.
      a.watts = std::clamp(int(std::lround(in.ftp * seg->target / 100 / 5) * 5), kErgMin, kErgMax);
      return a;
    }
  }
  a.grade = feltGrade(in.course->gradeAt(in.s), in.difficulty);
  if (mode == TrainerMode::Hills && in.gear > 0) a.gear = gearFactor(in.gear);
  return a;
}

float gearFactor(int gear) {
  return std::pow(1.1f, float(std::clamp(gear, 1, kGears) - kNeutralGear));
}
