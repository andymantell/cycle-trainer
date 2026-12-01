#include "road.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "noise.h"
#include "raymath.h"

RoadPoint Road::at(float s) const {
  float i0 = std::clamp(s + lead, 0.0f, float(pts.size() - 1));
  size_t i = std::min(size_t(i0), pts.size() - 2);
  float f = i0 - float(i);
  const RoadPoint &a = pts[i], &b = pts[i + 1];
  RoadPoint r;
  r.pos = Vector3Lerp(a.pos, b.pos, f);
  r.forward = Vector3Normalize(Vector3Lerp(a.forward, b.forward, f));
  r.right = Vector3Normalize(Vector3Lerp(a.right, b.right, f));
  r.hairpin = a.hairpin + (b.hairpin - a.hairpin) * f;
  r.outside = f < 0.5f ? a.outside : b.outside;
  return r;
}

namespace {
const float kPi = 3.14159265f;

float wrap(float a) {
  while (a > kPi) a -= 2 * kPi;
  while (a < -kPi) a += 2 * kPi;
  return a;
}
}  // namespace

Road buildRoad(const Course& c, float lead, float tail) {
  std::mt19937 rng(c.seed * 7919u + 17u);
  std::uniform_real_distribution<float> u(0, 1);
  const int n = int(lead + c.length + tail) + 1;
  auto courseAt = [&](int i) { return float(i) - lead; };
  auto heightAt = [&](float s) {
    if (s < 0) return s * c.gradeAt(0) / 100.0f;
    if (s > c.length) return c.heightAt(c.length) + (s - c.length) * c.gradeAt(c.length) / 100.0f;
    return c.heightAt(s);
  };
  auto meanGrade = [&](float s, float span) {
    float a = std::clamp(s, 0.0f, c.length), b = std::clamp(s + span, 0.0f, c.length);
    return b - a < 1 ? 0.0f : (c.heightAt(b) - c.heightAt(a)) / (b - a);
  };

  // A mountain bike trail twists more and folds into tight switchbacks on
  // shorter, gentler climbs than a road would.
  const bool trail = c.bike == Bike::Mtb;
  const float foldGrade = trail ? 0.04f : 0.055f, foldSpan = trail ? 300.0f : 600.0f;
  const int minFold = trail ? 300 : 700;

  // Where to fold into hairpins: a long run that averages over 5.5%.
  std::vector<char> lacets(size_t(n), 0);
  for (int i = 0; i < n; i++) {
    float s = courseAt(i);
    if (meanGrade(s, foldSpan) > foldGrade && meanGrade(s - foldSpan / 3, foldSpan * 0.67f) > foldGrade - 0.01f)
      for (int k = 0; k < int(foldSpan) && i + k < n; k++) lacets[size_t(i + k)] = 1;
  }
  // Short folds look silly: drop runs of hairpins shorter than 700 m.
  for (int i = 0; i < n;) {
    int j = i;
    while (j < n && lacets[size_t(j)] == lacets[size_t(i)]) j++;
    if (lacets[size_t(i)] && j - i < minFold) std::fill(lacets.begin() + i, lacets.begin() + j, 0);
    i = j;
  }

  Road road;
  road.width = c.roadWidth;
  road.lead = lead;
  road.tail = tail;
  road.pts.resize(size_t(n));

  // The turtle. Heading is an angle in the X-Z plane; increasing it turns
  // the road to the rider's right.
  float x = 0, z = 0;
  const float axis0 = kPi / 2;  // +Z: away from the overview camera
  float heading = axis0;
  enum { Meander, Leg, Hairpin, Exit } state = Meander;
  int side = u(rng) < 0.5f ? 1 : -1;  // which way the current leg runs
  float stackAxis = 0, calm = 1e9f, held = 0, lastRaw = axis0;
  float legLeft = 0, legAngle = 0, radius = 15, turned = 0, wiggleAmp = 0, wigglePh = 0;
  const uint32_t ns = c.seed * 31u + 5u;
  // The whole stage bends round in a broad arc, left or right, so its
  // block stays compact instead of running off in a line.
  // (A trail's is gentler: its tighter wandering would close the arc into a loop.)
  const float bend = (u(rng) < 0.5f ? -1.0f : 1.0f) * (2.4f + 1.4f * u(rng)) * (trail ? 0.8f : 1.0f);
  for (int i = 0; i < n; i++) {
    float s = courseAt(i);
    float rawAxis = axis0 + bend * std::clamp(s / c.length, -0.05f, 1.05f) + 0.3f * noise2(s / 1600.0f, 0.5f, ns);
    // A trail's axis holds still through a stack of switchbacks and picks
    // up from there after it, so the trail leaves the stack the way the
    // stack was going rather than turning back across its legs.
    if (trail && (state == Leg || state == Hairpin)) held += rawAxis - lastRaw;
    lastRaw = rawAxis;
    float axis = rawAxis - held;
    float turn = 0, pin = 0;
    auto steer = [&](float target, float maxRate) {
      turn = std::clamp(wrap(target - heading) * 0.06f, -maxRate, maxRate);
    };
    switch (state) {
      case Meander: {
        // Wander either side of the axis, never much more than 70 degrees off it.
        // A trail wanders more, but calmly for a while after a stack of
        // switchbacks so it doesn't swing back across the stack's legs.
        calm += 1;
        float settle = smoothstep(0.0f, 350.0f, calm);
        // Singletrack is never straight for long: on top of its wandering
        // it weaves every twenty metres or so, as if round trees and rocks.
        float target = trail ? axis + settle * (std::clamp(1.3f * noise2(s / 170.0f, 1.5f, ns + 1) +
                                                               0.55f * noise2(s / 38.0f, 3.5f, ns + 2), -1.15f, 1.15f) +
                                                    0.45f * noise2(s / 11.0f, 5.5f, ns + 3) +
                                                    0.3f * std::sin(s / 3.6f + 4 * noise2(s / 70.0f, 7.5f, ns + 4)))
                             : axis + 1.2f * noise2(s / 380.0f, 1.5f, ns + 1) + 0.25f * noise2(s / 90.0f, 3.5f, ns + 2);
        if (trail) turn = std::clamp(wrap(target - heading) * 0.15f, -1.0f / 7, 1.0f / 7);
        else steer(target, 1.0f / 30.0f);
        if (lacets[size_t(i)]) {
          state = Leg;
          stackAxis = axis;
          legAngle = (u(rng) - 0.5f) * (trail ? 0.06f : 0.18f);
          legLeft = trail ? 45 + u(rng) * 40 : 60 + u(rng) * 120;  // the first leg starts from the middle
        }
        break;
      }
      case Leg: {
        float wig = wiggleAmp * std::sin(legLeft / 45.0f + wigglePh);
        // A trail's stack holds its line (its legs are short, so the
        // stage's slow bend would fan them out until they cross).
        steer((trail ? stackAxis : axis) + side * (kPi / 2 + legAngle) + wig, trail ? 1.0f / 9 : 1.0f / 22.0f);
        if (trail) turn = std::clamp(wrap(stackAxis + side * (kPi / 2 + legAngle) + wig - heading) * 0.2f, -1.0f / 9, 1.0f / 9);
        legLeft -= 1;
        if (!lacets[size_t(i)]) {
          state = Exit;
        } else if (legLeft <= 0) {
          state = Hairpin;
          radius = trail ? 6.5f + u(rng) * 3.5f : 9 + u(rng) * 12;
          turned = 0;
        }
        break;
      }
      case Hairpin: {
        // Half a circle back towards the axis, which carries the road up it.
        turn = (side > 0 ? -1.0f : 1.0f) / radius;
        turned += std::fabs(turn);
        pin = std::sin(std::min(1.0f, turned / kPi) * kPi);
        // A trail's bend ends when it faces straight back along the stack,
        // however it came in, so its legs stay parallel.
        bool done = trail ? turned > kPi / 2 && std::fabs(wrap(stackAxis - side * kPi / 2 - (heading + turn))) < std::fabs(turn)
                          : turned >= kPi;
        if (trail && turned > kPi * 1.4f) done = true;
        if (done) {
          side = -side;
          state = lacets[size_t(i)] ? Leg : Exit;
          float g = std::max(0.04f, meanGrade(s, 300));
          // Legs as long as the slope between them allows (a face of ~1:1.6).
          legLeft = trail ? std::clamp(1.4f * radius / g * (0.55f + 0.45f * u(rng)), 35.0f, 90.0f)
                          : std::clamp(1.25f * radius / g * (0.55f + 0.45f * u(rng)), 80.0f, 330.0f);
          legAngle = (u(rng) - 0.5f) * (trail ? 0.06f : 0.16f);
          // Trail legs run straight: they're close enough that a wiggle could meet the next.
          wiggleAmp = u(rng) < 0.4f ? (0.12f + 0.12f * u(rng)) * (trail ? 0.0f : 1.0f) : 0.0f;
          wigglePh = u(rng) * 6.28f;
        }
        break;
      }
      case Exit: {
        steer(axis, 1.0f / 25.0f);
        calm = 0;
        if (std::fabs(wrap(axis - heading)) < 0.15f) state = Meander;
        break;
      }
    }
    heading = wrap(heading + turn);
    RoadPoint& p = road.pts[size_t(i)];
    p.pos = {x, heightAt(s), z};
    p.hairpin = pin;
    p.outside = turn > 0.01f ? -1 : (turn < -0.01f ? 1 : 0);
    x += std::cos(heading);
    z += std::sin(heading);
  }

  for (size_t i = 0; i < road.pts.size(); i++) {
    size_t a = i == 0 ? 0 : i - 1, b = std::min(i + 1, road.pts.size() - 1);
    Vector3 d = Vector3Subtract(road.pts[b].pos, road.pts[a].pos);
    d.y = 0;
    road.pts[i].forward = Vector3Normalize(d);
    road.pts[i].right = Vector3Normalize(Vector3CrossProduct(road.pts[i].forward, {0, 1, 0}));
  }
  // Widen the hairpin weight so the barriers start a little before the bend.
  std::vector<float> pin(road.pts.size());
  std::vector<int> outside(road.pts.size());
  for (size_t i = 0; i < pin.size(); i++) {
    float m = 0;
    int o = 0;
    for (int k = -8; k <= 8; k++) {
      size_t j = size_t(std::clamp<long>(long(i) + k, 0, long(pin.size()) - 1));
      if (road.pts[j].hairpin > m) m = road.pts[j].hairpin, o = road.pts[j].outside;
    }
    pin[i] = m;
    outside[i] = o;
  }
  for (size_t i = 0; i < pin.size(); i++) road.pts[i].hairpin = pin[i], road.pts[i].outside = outside[i];
  return road;
}
