// The rider's progress. Speed comes from power through the standard
// cycling power equation (gravity, rolling resistance, air drag); the
// trainer's own speed can replace it later. Power comes from a Trainer:
// the fake one below, or a real one over Bluetooth (ftms.h). Distance `s` is within the current stage; the totals
// run across the whole ride.
#pragma once
#include <algorithm>
#include <utility>

#include "course.h"
#include "trainer.h"

struct RideParams {
  float mass = 82;     // rider and bike, kg
  float crr = 0.005f;  // rolling resistance on tarmac
  float cda = 0.32f;   // drag area, m^2
  float rho = 1.1f;    // air density at ~1700 m
  float difficulty = 1;  // share of each uphill grade the rider feels, 0..1.5
};

// The grade the rider feels (and, later, the trainer is sent): uphills
// scaled by the difficulty, downhills as they are.
inline float feltGrade(float gradePct, float difficulty) { return gradePct > 0 ? gradePct * difficulty : gradePct; }

struct Ride {
  float s = 0;        // distance along the current stage, m
  float v = 0;        // m/s
  float power = 0;    // W
  float cadence = 0;  // rpm
  float heartRate = 0;  // bpm, 0: no strap (set by whoever reads one)
  float crank = 0;    // crank angle, radians
  float wheel = 0;    // wheel angle, radians
  float time = 0;     // s, whole ride
  float work = 0;     // J, whole ride
  float distance = 0; // m, whole ride
  float climbed = 0;  // m, whole ride

  // rpm < 0: make up a cadence from the grade (the fake trainer has none).
  void step(const Course& c, float watts, float dt, const RideParams& p, float rpm = -1);
  float avgPower() const { return time > 0 ? work / time : 0; }
};

// A pretend rider on a pretend trainer: holds a target power, a little
// above it on the steep bits and backing off on descents, with some wobble.
struct FakeTrainer : Trainer {
  float target = 240;
  float ftp = 0;  // when set, it rides a structured workout's targets
  std::string name() const override { return "Fake trainer"; }
  float watts(const Course& c, const Ride& r) override {
    float p = std::as_const(*this).power(c, r);
    if (heart) {
      float dt = lastT_ < 0 ? 0 : std::max(0.0f, r.time - lastT_);
      lastT_ = r.time;
      float want = 62 + 0.38f * p;  // ~150 at 230 W
      hr_ += (want - hr_) * std::min(1.0f, dt / 25.0f);
    }
    return p;
  }
  float power(const Course& c, const Ride& r) const;
  // A made-up heart rate that follows the power with a lag, for pictures
  // and demos; only when `heart` is set (a real ride never logs one).
  bool heart = false;
  int heartRate() const override { return heart ? int(hr_ + 0.5f) : 0; }

 private:
  float hr_ = 70, lastT_ = -1;
};
