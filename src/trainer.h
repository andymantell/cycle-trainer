// What the ride asks of a trainer, fake or real: the rider's power and
// cadence now, and the road it should make them feel.
#pragma once
#include <string>

struct Course;
struct Ride;

class Trainer {
 public:
  virtual ~Trainer() = default;
  // Shown to the rider: "Fake trainer", "Zwift Hub".
  virtual std::string name() const = 0;
  // The rider's power this frame, W.
  virtual float watts(const Course& c, const Ride& r) = 0;
  // Pedal cadence, rpm; below zero if the trainer doesn't say (the ride
  // then makes one up from the grade).
  virtual float cadence() const { return -1; }
  // Heart rate the trainer passes on from a strap, bpm; 0 if none.
  virtual int heartRate() const { return 0; }
  // Simulation: the grade the rider should feel, %, in a virtual gear
  // that pushes `gear` times as hard (1: the bike's own gear).
  virtual void setGrade(float /*pct*/, float /*gear*/ = 1) {}
  // Plain resistance, 0 (none) to 1 (the trainer's most). Leaves
  // simulation until setGrade is called again.
  virtual void setResistance(float /*level*/) {}
};
