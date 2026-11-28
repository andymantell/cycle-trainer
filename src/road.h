// The road's path through the world: switchback legs across the mountain
// face joined by hairpins, sampled every metre of course distance. The
// legs run along X; each one is a leg spacing further up +Z (away from the
// camera) and higher, so the climb stacks up the screen.
#pragma once
#include <vector>

#include "course.h"
#include "raylib.h"

struct RoadPoint {
  Vector3 pos;      // centre line, on the road surface
  Vector3 forward;  // unit tangent, horizontal
  Vector3 right;    // unit, horizontal, to the rider's right
  float hairpin;    // 0 on the straights, 1 in a hairpin
  int outside;      // which side (+1 right, -1 left) is a hairpin's outside
};

struct Road {
  // One per metre, pts[i] at distance i; it runs on past the course's end.
  std::vector<RoadPoint> pts;
  float width = 6;

  RoadPoint at(float s) const;  // interpolated
  float length() const { return float(pts.size() - 1); }
};

Road buildRoad(const Course& c);
