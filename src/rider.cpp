#include "rider.h"

#include <algorithm>
#include <cmath>

#include "raymath.h"

namespace {
// Bike geometry in model space (X forward, Y up, Z to the right), matching
// blender/assets.py (road) and blender/biomes.py (mountain bike).
const Rider::Geometry kRoad{{-0.5f, 0.34f, 0}, {0.5f, 0.34f, 0}, {-0.08f, 0.27f, 0}, {-0.25f, 1.0f}};
const Rider::Geometry kMtb{{-0.54f, 0.36f, 0}, {0.56f, 0.36f, 0}, {-0.07f, 0.31f, 0}, {-0.25f, 1.0f}};
const float kCrank = 0.17f, kThigh = 0.44f, kShin = 0.45f;

Matrix at(Vector3 p) { return MatrixTranslate(p.x, p.y, p.z); }
}  // namespace

void Rider::load(const Jersey& kit, Bike bike) {
  bike_ = bike;
  bool mtb = bike == Bike::Mtb;
  g_ = mtb ? kMtb : kRoad;
  // The models are made in the default kit; swap its colours for the profile's.
  Soup body = loadPart(mtb ? "mtb_body" : "rider_body");
  // Each kit colour is in the model twice: as it is, and darker for the
  // undersides (KIT_SHADE in blender/assets.py).
  for (float f : {1.0f, 0.86f}) {
    recolour(body, shade(kJerseys[0].colour, f), shade(kit.colour, f));
    recolour(body, shade(kJerseys[0].trim, f), shade(kit.trim, f));
  }
  frame_ = loadPart(mtb ? "mtb_frame" : "bike_frame").upload();
  wheel_ = loadPart(mtb ? "mtb_wheel" : "bike_wheel").upload();
  crank_ = loadPart("bike_crank").upload();
  pedal_ = loadPart(mtb ? "mtb_pedal" : "bike_pedal").upload();
  body_ = body.upload();
  thigh_ = loadPart(mtb ? "mtb_thigh" : "rider_thigh").upload();
  shin_ = loadPart(mtb ? "mtb_shin" : "rider_shin").upload();
  foot_ = loadPart(mtb ? "mtb_foot" : "rider_foot").upload();
}

void Rider::unload() {
  for (Mesh* m : {&frame_, &wheel_, &crank_, &pedal_, &body_, &thigh_, &shin_, &foot_}) UnloadMesh(*m);
}

Matrix Rider::pose(const Road& road, const Course& course, const Ride& ride) const {
  RoadPoint rp = road.at(ride.s);
  (void)course;
  // Pitch from the road itself, which also covers the run-out past the summit.
  float grade = (road.at(ride.s + 1).pos.y - road.at(ride.s - 1).pos.y) / 2.0f;
  Vector3 fwd = Vector3Normalize({rp.forward.x, grade, rp.forward.z});
  Vector3 right = rp.right;
  // Lean into bends: the angle that balances the turn at this speed, from
  // how fast the road's heading changes over a few metres either side.
  // turn > 0 is a right-hand bend; lean > 0 tips the top of the bike right.
  Vector3 f0 = road.at(ride.s - 4).forward, f1 = road.at(ride.s + 4).forward;
  float turn = std::atan2(f0.x * f1.z - f0.z * f1.x, f0.x * f1.x + f0.z * f1.z) / 8.0f;  // rad per metre
  // No further than about 30 degrees, even flat out round a switchback.
  float lean = std::clamp(std::atan(ride.v * ride.v * turn / 9.81f), -0.5f, 0.5f);
  // Rolling "right" about the direction of travel by +lean takes it below
  // level, so "up" swings over to the inside of the bend.
  right = Vector3RotateByAxisAngle(right, fwd, lean);
  Vector3 up = Vector3Normalize(Vector3CrossProduct(right, fwd));
  right = Vector3Normalize(Vector3CrossProduct(fwd, up));
  float lane = bike_ == Bike::Mtb ? trailOffset : laneOffset;  // singletrack: the middle, normally
  Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, lane));
  p.y += 0.03f;
  Matrix m = MatrixIdentity();
  m.m0 = fwd.x, m.m1 = fwd.y, m.m2 = fwd.z;
  m.m4 = up.x, m.m5 = up.y, m.m6 = up.z;
  m.m8 = right.x, m.m9 = right.y, m.m10 = right.z;
  m.m12 = p.x, m.m13 = p.y, m.m14 = p.z;
  return m;
}

void Rider::draw(Material& mat, Matrix bike, const Ride& ride) const {
  auto drawAt = [&](const Mesh& mesh, Matrix local) { DrawMesh(mesh, mat, MatrixMultiply(local, bike)); };
  // A little bob in time with the pedals.
  float bob = 0.006f * std::sin(ride.crank * 2.0f);
  drawAt(frame_, MatrixIdentity());
  drawAt(body_, MatrixTranslate(0, bob, 0));
  Matrix spin = MatrixRotateZ(-ride.wheel);
  drawAt(wheel_, MatrixMultiply(spin, at(g_.rear)));
  drawAt(wheel_, MatrixMultiply(spin, at(g_.front)));
  drawAt(crank_, MatrixMultiply(MatrixRotateZ(-ride.crank), at(g_.bb)));

  for (int leg = 0; leg < 2; leg++) {
    float side = leg == 0 ? 1.0f : -1.0f;  // right (+Z), left (-Z)
    float a = -ride.crank + (leg == 0 ? 0.0f : PI);
    // The right arm points down at crank angle 0; rotate (0,-r) by a.
    Vector2 pedal{g_.bb.x + kCrank * std::sin(a), g_.bb.y - kCrank * std::cos(a)};
    Vector3 pedal3{pedal.x, pedal.y, side * 0.125f};
    drawAt(pedal_, at(pedal3));

    // Two-bone leg from hip to ankle, knee forward.
    Vector2 hip{g_.hip.x, g_.hip.y + bob};
    Vector2 ankle{pedal.x - 0.065f, pedal.y + 0.075f};
    Vector2 d{ankle.x - hip.x, ankle.y - hip.y};
    float len = std::clamp(std::sqrt(d.x * d.x + d.y * d.y), std::fabs(kThigh - kShin) + 0.01f, kThigh + kShin - 0.002f);
    float base = std::atan2(d.y, d.x);
    float cosA = (kThigh * kThigh + len * len - kShin * kShin) / (2 * kThigh * len);
    float alpha = std::acos(std::clamp(cosA, -1.0f, 1.0f));
    Vector2 knee{hip.x + kThigh * std::cos(base + alpha), hip.y + kThigh * std::sin(base + alpha)};
    // A limb hangs down -Y; turn it about Z to point from p to q.
    auto limb = [](Vector2 p, Vector2 q) {
      return std::atan2(q.x - p.x, -(q.y - p.y));
    };
    float z = side * 0.09f;
    drawAt(thigh_, MatrixMultiply(MatrixRotateZ(limb(hip, knee)), at({hip.x, hip.y, z})));
    drawAt(shin_, MatrixMultiply(MatrixRotateZ(limb(knee, ankle)), at({knee.x, knee.y, z * 1.1f})));
    // The foot stays level on the pedal whatever the shin is doing, so the
    // shoe never tips through it.
    drawAt(foot_, at({ankle.x, ankle.y, side * 0.125f}));
  }
}
