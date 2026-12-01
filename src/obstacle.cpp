#include "obstacle.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "noise.h"
#include "raymath.h"

namespace {
struct Shape {
  const char* name;
  const char* model;
  float bump;
  std::vector<float> lift;  // the riding line's height at each metre
};

// The same numbers as blender/biomes.py's obstacle models (PROFILES there).
const Shape& shape(ObstacleKind k) {
  static const Shape kShapes[kObstacleKinds] = {
      {"Roots", "obst_roots", 3.0f, {0, 0.06f, 0.03f, 0.08f, 0.03f, 0.06f, 0}},
      {"Log pile", "obst_logs", 4.5f, {0, 0.30f, 0.46f, 0.30f, 0}},
      {"Rock roll", "obst_rock", 5.0f, {0, 0.22f, 0.48f, 0.60f, 0.48f, 0.22f, 0}},
      {"Timber ramp", "obst_ladder", 5.5f, {0, 0.28f, 0.56f, 0.75f, 0.75f, 0.75f, 0.56f, 0.28f, 0}},
      {"Rollers", "", 4.0f, {0, 0.14f, 0.41f, 0.55f, 0.41f, 0.14f, 0, 0.14f, 0.41f, 0.55f, 0.41f, 0.14f, 0}},
  };
  return kShapes[std::clamp(int(k), 0, kObstacleKinds - 1)];
}
}  // namespace

const char* obstacleName(ObstacleKind k) { return shape(k).name; }
const char* obstacleModel(ObstacleKind k) { return shape(k).model; }
float obstacleLength(ObstacleKind k) { return float(shape(k).lift.size() - 1); }
float obstacleBump(ObstacleKind k) { return shape(k).bump; }
float obstacleHeight(ObstacleKind k) {
  const auto& l = shape(k).lift;
  return *std::max_element(l.begin(), l.end());
}

float obstacleLift(ObstacleKind k, float x) {
  const auto& l = shape(k).lift;
  if (x <= 0 || x >= float(l.size() - 1)) return 0;
  size_t i = size_t(x);
  float f = x - float(i);
  return l[i] * (1 - f) + l[i + 1] * f;
}

float obstacleWeight(BiomeId biome, ObstacleKind k) {
  // Roots and logs where there are trees to drop them; rock where the land
  // is bare. Timber ramps and rollers are built, so they're everywhere.
  // A biome without a line here gets an even mix: add one for a new biome
  // only if some kinds don't belong there (0 leaves a kind out).
  struct Mix {
    float w[kObstacleKinds];  // roots, logs, rock roll, timber ramp, rollers
  };
  static const Mix kEven{{1, 1, 1, 1, 1}};
  const Mix* m = &kEven;
  switch (biome) {
    case BiomeId::Autumn: { static const Mix x{{1.6f, 1.6f, 0.5f, 1.0f, 1.0f}}; m = &x; break; }
    case BiomeId::Canyon: { static const Mix x{{0.0f, 0.2f, 2.2f, 0.8f, 1.2f}}; m = &x; break; }
    case BiomeId::Winter: { static const Mix x{{0.4f, 1.4f, 0.8f, 1.2f, 1.0f}}; m = &x; break; }
    case BiomeId::Coast: { static const Mix x{{0.3f, 0.5f, 1.4f, 1.2f, 1.2f}}; m = &x; break; }
    case BiomeId::Tuscany: { static const Mix x{{0.8f, 0.8f, 1.0f, 1.0f, 1.2f}}; m = &x; break; }
    case BiomeId::Moor: { static const Mix x{{0.3f, 0.4f, 1.6f, 1.2f, 1.0f}}; m = &x; break; }
    case BiomeId::Dunes: { static const Mix x{{0.0f, 0.0f, 1.5f, 1.2f, 1.4f}}; m = &x; break; }  // no trees on the sand
    case BiomeId::Volcano: { static const Mix x{{0.6f, 0.6f, 1.8f, 1.0f, 1.0f}}; m = &x; break; }  // lava rock
    case BiomeId::Rainforest: { static const Mix x{{1.8f, 1.6f, 0.5f, 1.0f, 1.0f}}; m = &x; break; }  // roots and fallen trees
    case BiomeId::Savanna: { static const Mix x{{0.3f, 0.4f, 1.4f, 1.2f, 1.2f}}; m = &x; break; }  // few trees to drop anything
    case BiomeId::Fjord: { static const Mix x{{0.8f, 0.8f, 1.6f, 1.2f, 1.0f}}; m = &x; break; }  // rock everywhere
    case BiomeId::Provence: { static const Mix x{{0.6f, 0.5f, 1.3f, 1.0f, 1.3f}}; m = &x; break; }  // dry limestone, few trees
    case BiomeId::Sakura: { static const Mix x{{1.5f, 1.0f, 0.8f, 1.2f, 1.0f}}; m = &x; break; }  // roots under the cherries
    case BiomeId::Neon: { static const Mix x{{0.3f, 0.3f, 0.6f, 1.6f, 1.6f}}; m = &x; break; }  // a city park: built features
    default: break;
  }
  return m->w[std::clamp(int(k), 0, kObstacleKinds - 1)];
}

float obstacleGrade(const Obstacle& o, float s) {
  float end = o.at + o.length;
  // Up as the rider comes to it, held to its far side.
  float push = smoothstep(o.at - kObstacleLead, o.at - 3, s) * (1 - smoothstep(end - 1, end + 3, s));
  // Then the roll-off.
  float roll = smoothstep(end, end + 4, s) * (1 - smoothstep(end + kObstacleRunOut - 4, end + kObstacleRunOut, s));
  return o.bump * (push - kObstacleRollOff * roll);
}

std::vector<Obstacle> planObstacles(const Course& c, const Road& road, const Landform& form) {
  std::vector<Obstacle> out;
  if (c.bike != Bike::Mtb || c.obstacleLevel <= kObstaclesOff) return out;
  std::mt19937 rng(c.seed * 2671u + 97u);
  std::uniform_real_distribution<float> u(0, 1);
  const float scale = c.obstacleLevel >= kObstaclesFull ? 1.0f : 0.5f;

  // Where the gantries stand (an effort starting or ending), and which
  // metres of the course are free riding.
  std::vector<float> gantries;
  {
    float a = 0;
    bool prev = false;
    for (auto& seg : c.segments) {
      if (seg.effort != prev) gantries.push_back(a);
      prev = seg.effort;
      a += seg.length;
    }
  }
  const float summit = c.isClimb() ? c.summitAt() : -1e9f;
  auto freeAt = [&](float s) {
    const Segment* seg = c.segmentAt(s);
    return seg && seg->target == 0;
  };
  auto fits = [&](ObstacleKind k, float at) {
    const float len = obstacleLength(k), from = at - kObstacleLead - 2, to = at + len + kObstacleRunOut + 1;
    if (from < 120 || to > c.length - 80) return false;
    if (std::fabs(at + len / 2 - summit) < 70) return false;
    for (float g : gantries)
      if (g > from - 25 && g < to + 25) return false;
    for (float s = from; s <= to; s += 1) {
      float grade = c.gradeAt(s);
      if (!freeAt(s) || grade < -3 || grade > 8.5f) return false;
      if (road.at(s).hairpin > 0.02f || form.bridgeAt(s, 10)) return false;
      const Stretch* st = form.at(s);
      if (st && st->kind == Setting::Village) return false;
    }
    // Straight enough to lay a rigid thing along: the trail stays within a
    // tyre's width of the line from its start to its end, and doesn't
    // turn much coming on to it or going off.
    Vector3 p0 = road.at(at).pos, p1 = road.at(at + len).pos;
    float dx = p1.x - p0.x, dz = p1.z - p0.z, span = std::sqrt(dx * dx + dz * dz);
    if (span < len * 0.9f) return false;
    for (float x = 1; x < len; x += 1) {
      Vector3 p = road.at(at + x).pos;
      if (std::fabs((p.x - p0.x) * dz - (p.z - p0.z) * dx) / span > 0.12f) return false;
    }
    return Vector3DotProduct(road.at(at - 3).forward, road.at(at + len + 3).forward) > 0.97f;
  };

  // A named route's own: each at the first place from where it was asked
  // for that takes it.
  if (c.plan.on && !c.plan.obstacles.empty()) {
    for (const PlannedObstacle& po : c.plan.obstacles) {
      float at = std::ceil(std::max(po.at, out.empty() ? 0.0f : out.back().at + out.back().length + 60));
      const float stop = at + 200;
      while (at < stop && !fits(po.kind, at)) at += 1;
      if (at >= stop) continue;
      Obstacle o;
      o.kind = po.kind, o.at = at, o.length = obstacleLength(o.kind), o.bump = obstacleBump(o.kind) * scale;
      out.push_back(o);
    }
    return out;
  }
  float want = 150 + 150 * u(rng);
  int lastKind = -1;
  while (want < c.length) {
    // Pick a kind for this spot (never the same twice running), then the
    // first place from here that takes it.
    float total = 0, w[kObstacleKinds];
    for (int k = 0; k < kObstacleKinds; k++) total += w[k] = k == lastKind ? 0 : obstacleWeight(c.biome, ObstacleKind(k));
    float pick = u(rng) * total;
    int kind = 0;
    for (int k = 0; k < kObstacleKinds; k++) {
      if (w[k] <= 0) continue;
      kind = k;
      if ((pick -= w[k]) < 0) break;
    }
    const float gap = 230 + 200 * u(rng);
    float at = std::ceil(want);
    while (at < c.length && !fits(ObstacleKind(kind), at)) at += 1;
    if (at >= c.length) break;
    Obstacle o;
    o.kind = ObstacleKind(kind);
    o.at = at;
    o.length = obstacleLength(o.kind);
    o.bump = obstacleBump(o.kind) * scale;
    out.push_back(o);
    lastKind = kind;
    want = at + o.length + gap;
  }
  return out;
}

void addObstacles(Course& c, std::vector<Obstacle> obstacles) {
  c.obstacles = std::move(obstacles);
  for (const Obstacle& o : c.obstacles) {
    long a = std::max(0L, long(o.at - kObstacleLead) - 1);
    long b = std::min(long(c.grade.size()) - 1, long(o.at + o.length + kObstacleRunOut) + 1);
    for (long i = a; i <= b; i++) c.grade[size_t(i)] += obstacleGrade(o, float(i));
  }
}

void liftRoad(Road& road, const Course& c) {
  for (const Obstacle& o : c.obstacles)
    for (float x = 1; x < o.length; x += 1) {
      long i = std::lround(o.at + x + road.lead);
      if (i >= 0 && i < long(road.pts.size())) road.pts[size_t(i)].pos.y += obstacleLift(o.kind, x);
    }
}

const Obstacle* obstacleAt(const Course& c, float s, float pad) {
  for (const Obstacle& o : c.obstacles)
    if (s >= o.at - pad && s <= o.at + o.length + pad) return &o;
  return nullptr;
}

const Obstacle* ObstacleWatch::update(const Course& c, float s) {
  const Obstacle* hit = nullptr;
  // (A ride that starts part way along a stage has passed the ones behind.)
  const bool first = last < -1e8f;
  while (next < c.obstacles.size() && c.obstacles[next].at <= s) {
    if (!first) hit = &c.obstacles[next];
    next++;
  }
  last = s;
  return hit;
}
