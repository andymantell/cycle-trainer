// The rider's progress up the course. Speed comes from power through the
// standard cycling power equation (gravity, rolling resistance, air drag),
// which is what the doc's plan B is; the trainer's own speed can replace
// it later. Power comes from a fake trainer for now.
#pragma once
#include "course.h"

struct RideParams {
  float mass = 82;     // rider and bike, kg
  float crr = 0.005f;  // rolling resistance on tarmac
  float cda = 0.32f;   // drag area, m^2
  float rho = 1.1f;    // air density at ~1700 m
};

struct Ride {
  float s = 0;        // distance along the course, m
  float v = 0;        // m/s
  float power = 0;    // W
  float cadence = 0;  // rpm
  float crank = 0;    // crank angle, radians
  float wheel = 0;    // wheel angle, radians
  float time = 0;     // s
  float work = 0;     // J, for the average power
  bool finished = false;

  void step(const Course& c, float watts, float dt, const RideParams& p = {});
};

// A pretend rider on a pretend trainer: holds a target power, a little
// above it on the steep bits, with some wobble.
struct FakeTrainer {
  float target = 240;
  float watts(const Course& c, const Ride& r) const;
};
