#include "road.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "raymath.h"

namespace {
const float kRunOut = 160;  // metres of road past the summit
struct P2 {
  float x, z, pin;
  int outside;
};
}  // namespace

RoadPoint Road::at(float s) const {
  s = std::clamp(s, 0.0f, length());
  size_t i = std::min(size_t(s), pts.size() - 2);
  float f = s - float(i);
  const RoadPoint &a = pts[i], &b = pts[i + 1];
  RoadPoint r;
  r.pos = Vector3Lerp(a.pos, b.pos, f);
  r.forward = Vector3Normalize(Vector3Lerp(a.forward, b.forward, f));
  r.right = Vector3Normalize(Vector3Lerp(a.right, b.right, f));
  r.hairpin = a.hairpin + (b.hairpin - a.hairpin) * f;
  r.outside = f < 0.5f ? a.outside : b.outside;
  return r;
}

Road buildRoad(const Course& c) {
  std::mt19937 rng(c.seed);
  std::uniform_real_distribution<float> u(0, 1);
  const float L = c.legLength, R = c.legSpacing / 2;
  const float pi = 3.14159265f;

  // A dense polyline, then resampled by arc length.
  std::vector<P2> dense;
  float total = 0;
  for (int leg = 0; total < c.length + kRunOut + 20; leg++) {
    float dir = leg % 2 == 0 ? 1.0f : -1.0f;
    float z0 = leg * c.legSpacing;
    float amp = 3.0f + 4.0f * u(rng), waves = 1.0f + std::floor(u(rng) * 2.0f), ph = u(rng) * 2 * pi;
    for (int k = 0; k <= 600; k++) {
      float t = k / 600.0f;
      float x = dir * (-L / 2 + L * t);
      // A gentle meander along the leg that dies away at both ends.
      float z = z0 + amp * std::sin(pi * t) * std::sin(2 * pi * waves * t + ph) * std::sin(pi * t);
      dense.push_back({x, z, 0, 0});
    }
    // Hairpin: half a circle bulging out past the end of the leg. Up the
    // slope (+Z) is on the right of a +X leg, so its hairpin turns right
    // and the outside is on the left.
    for (int k = 1; k < 120; k++) {
      float a = -pi / 2 + pi * k / 120.0f;
      float x = dir * (L / 2 + R * std::cos(a));
      float z = z0 + R + R * std::sin(a);
      float pin = std::sin(pi * k / 120.0f);
      dense.push_back({x, z, std::min(1.0f, pin * 1.6f), dir > 0 ? -1 : 1});
    }
    total += L + pi * R;
  }

  Road road;
  road.width = c.roadWidth;
  // The road carries on over the col and down the far side, for looks.
  int n = int(c.length + kRunOut) + 1;
  auto heightAt = [&](float s) { return s <= c.length ? c.heightAt(s) : c.gain() - (s - c.length) * 0.04f; };
  road.pts.reserve(size_t(n));
  size_t seg = 0;
  float segStart = 0;
  for (int i = 0; i < n; i++) {
    float s = float(i);
    while (seg + 1 < dense.size()) {
      float dx = dense[seg + 1].x - dense[seg].x, dz = dense[seg + 1].z - dense[seg].z;
      float len = std::sqrt(dx * dx + dz * dz);
      if (segStart + len >= s) {
        float f = len > 0 ? (s - segStart) / len : 0;
        RoadPoint p{};
        p.pos = {dense[seg].x + dx * f, heightAt(s), dense[seg].z + dz * f};
        p.hairpin = dense[seg].pin + (dense[seg + 1].pin - dense[seg].pin) * f;
        p.outside = dense[seg].outside ? dense[seg].outside : dense[seg + 1].outside;
        road.pts.push_back(p);
        break;
      }
      segStart += len;
      seg++;
    }
  }
  for (size_t i = 0; i < road.pts.size(); i++) {
    size_t a = i == 0 ? 0 : i - 1, b = std::min(i + 1, road.pts.size() - 1);
    Vector3 d = Vector3Subtract(road.pts[b].pos, road.pts[a].pos);
    d.y = 0;
    road.pts[i].forward = Vector3Normalize(d);
    // Y up: right = forward x up.
    road.pts[i].right = Vector3Normalize(Vector3CrossProduct(road.pts[i].forward, {0, 1, 0}));
  }
  return road;
}
