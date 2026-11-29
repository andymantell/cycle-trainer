// The road's path through the world, laid out from the course by a turtle
// that drives it a metre at a time. On easy road it meanders along a
// slowly wandering axis; where the course climbs steeply for a long way it
// folds into a stack of hairpins (lacets), each leg its own length and
// angle, each bend its own radius. The road runs on past both ends of the
// course to the edges of the stage's block of land.
#pragma once
#include <vector>

#include "course.h"
#include "raylib.h"

struct RoadPoint {
  Vector3 pos;      // centre line, on the road surface
  Vector3 forward;  // unit tangent, horizontal
  Vector3 right;    // unit, horizontal, to the rider's right
  float hairpin;    // 0 on open road, 1 in a hairpin
  int outside;      // which side (+1 right, -1 left) is a hairpin's outside
};

struct Road {
  std::vector<RoadPoint> pts;  // one per metre, from -lead to course length + tail
  float width = 6;
  float lead = 0, tail = 0;

  RoadPoint at(float s) const;  // s = course distance; negative is the run-in
  float first() const { return -lead; }
  float last() const { return float(pts.size() - 1) - lead; }
};

Road buildRoad(const Course& c, float lead = 110, float tail = 110);
