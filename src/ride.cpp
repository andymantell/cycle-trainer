#include "ride.h"

#include <algorithm>
#include <cmath>

void Ride::step(const Course& c, float watts, float dt, const RideParams& p) {
  if (finished) {
    // Over the top: freewheel slowly on down the far side.
    power = 0;
    v += (3.0f - v) * std::min(1.0f, dt * 0.6f);
    s = std::min(s + v * dt, c.length + 140);
    cadence += (0 - cadence) * std::min(1.0f, dt * 3.0f);
    wheel += v / 0.34f * dt;
    return;
  }
  power = watts;
  float g = c.gradeAt(s) / 100.0f;
  float theta = std::atan(g);
  const float G = 9.81f;
  float vEff = std::max(v, 1.0f);  // power over speed is unbounded at a standstill
  float drive = watts / vEff;
  float resist = p.mass * G * (std::sin(theta) + p.crr * std::cos(theta)) + 0.5f * p.rho * p.cda * v * v;
  v = std::max(0.0f, v + (drive - resist) / p.mass * dt);
  s += v * dt;
  time += dt;
  work += watts * dt;
  if (s >= c.length) finished = true;
  // Cadence: roughly what a climber spins, dropping a little when it's steep.
  float target = watts > 5 ? std::clamp(92.0f - c.gradeAt(s) * 1.6f, 62.0f, 95.0f) : 0.0f;
  if (v < 0.3f) target = 0;
  cadence += (target - cadence) * std::min(1.0f, dt * 2.0f);
  crank += cadence / 60.0f * 6.2831853f * dt;
  wheel += v / 0.34f * dt;
}

float FakeTrainer::watts(const Course& c, const Ride& r) const {
  float steep = std::clamp(c.gradeAt(r.s) - 6.0f, 0.0f, 4.0f) * 8.0f;
  float wobble = 12.0f * std::sin(r.time * 0.7f) + 6.0f * std::sin(r.time * 2.3f + 1.0f);
  return target + steep + wobble;
}
