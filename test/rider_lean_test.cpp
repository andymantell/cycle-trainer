// The rider leans into a bend, never out of it: on a right-hand bend the
// bike's top tips to the rider's right, on a left-hand one to the left, by
// about the angle that balances the turn. No window needed.
#include <cmath>
#include <cstdio>

#include "rider.h"
#include "raymath.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

// A flat road bending at a constant radius: dir +1 to the right, -1 left, 0 straight.
static Road bend(float radius, int dir) {
  Road r;
  r.lead = 50;
  float heading = 0;  // radians from +X; to the right is towards +Z
  Vector3 p{0, 0, 0};
  for (int i = 0; i < 200; i++) {
    Vector3 f{std::cos(heading), 0, std::sin(heading)};
    RoadPoint rp{};
    rp.pos = p;
    rp.forward = f;
    rp.right = Vector3Normalize(Vector3CrossProduct(f, {0, 1, 0}));
    r.pts.push_back(rp);
    p = Vector3Add(p, f);
    heading += dir / radius;
  }
  return r;
}

// The bike's lean, radians: positive when its top tips to the road's right.
static float leanOf(const Rider& rider, const Road& road, float v) {
  Ride ride;
  ride.s = 50;
  ride.v = v;
  Matrix m = rider.pose(road, Course{}, ride);
  Vector3 up{m.m4, m.m5, m.m6};
  Vector3 right = road.at(ride.s).right;
  return std::asin(Vector3DotProduct(up, right));
}

int main() {
  // The same pose serves road, mountain bike, ghost and title-screen riders.
  Rider rider;
  rider.laneOffset = 0;
  // Right-hand bend: lean right. Left-hand bend: lean left.
  CHECK(leanOf(rider, bend(20, +1), 6) > 0.05f);
  CHECK(leanOf(rider, bend(20, -1), 6) < -0.05f);
  // Straight: upright.
  CHECK(std::fabs(leanOf(rider, bend(20, 0), 10)) < 1e-3f);
  // Standing still: upright, even in a bend.
  CHECK(std::fabs(leanOf(rider, bend(20, +1), 0)) < 1e-3f);

  // About the balancing angle, atan(v^2 / (g r)): 6 m/s round 20 m is ~10 degrees.
  float want = std::atan(6.0f * 6.0f / (9.81f * 20.0f));
  float got = leanOf(rider, bend(20, +1), 6);
  CHECK(std::fabs(got - want) < 0.03f);
  // Faster leans further; a tight singletrack switchback never past ~30 degrees.
  CHECK(leanOf(rider, bend(20, +1), 9) > got);
  float hairpin = leanOf(rider, bend(7, -1), 12);
  CHECK(hairpin < -0.4f && hairpin >= -0.52f);

  if (failures) std::printf("%d failure(s)\n", failures);
  else std::printf("rider lean: ok\n");
  return failures ? 1 : 0;
}
