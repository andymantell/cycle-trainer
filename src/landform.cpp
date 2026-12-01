#include "landform.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "biome.h"
#include "noise.h"
#include "raymath.h"

const char* settingName(Setting s) {
  switch (s) {
    case Setting::Balcony: return "balcony";
    case Setting::Gorge: return "gorge";
    case Setting::Ridge: return "ridge";
    case Setting::Woods: return "woods";
    case Setting::Village: return "village";
    default: return "open";
  }
}

bool settingFromName(const std::string& name, Setting* out) {
  for (int k = 0; k < kSettings; k++)
    if (name == settingName(Setting(k))) {
      *out = Setting(k);
      return true;
    }
  return false;
}

float settingWeight(BiomeId biome, Setting s) {
  //                                   open balcony gorge ridge woods village
  static const float kW[kBiomeCount][kSettings] = {
      /* Alpine  */ {0, 3.0f, 1.5f, 1.0f, 2.0f, 1.5f},
      /* Autumn  */ {0, 1.5f, 1.0f, 1.0f, 3.0f, 2.0f},
      /* Canyon  */ {0, 2.0f, 4.0f, 1.5f, 0.0f, 0.7f},
      /* Winter  */ {0, 2.0f, 1.0f, 1.0f, 2.5f, 1.5f},
      /* Coast   */ {0, 3.0f, 0.0f, 1.5f, 1.5f, 2.5f},  // corniches, and causeways out over the sea
      /* Tuscany */ {0, 1.5f, 0.5f, 3.0f, 1.0f, 2.5f},  // roads along the crests, hill towns
      /* Moor    */ {0, 2.0f, 1.5f, 2.0f, 0.5f, 1.0f},
      /* Dunes   */ {0, 1.5f, 0.8f, 3.0f, 0.0f, 1.2f},  // along the crests; a wadi now and then
      /* Volcano */ {0, 3.0f, 0.0f, 1.5f, 2.5f, 1.5f},  // corniches over black beaches, jungle
      /* Rainfor.*/ {0, 2.5f, 2.5f, 0.6f, 3.0f, 1.0f},  // under the canopy; cliffs for the falls
      /* Savanna */ {0, 0.0f, 0.0f, 1.5f, 1.0f, 1.0f},  // open plain; a rise for the view, acacia groves
      /* Fjord   */ {0, 3.0f, 0.0f, 1.0f, 1.5f, 2.0f},  // corniches above the water, fishing villages
      /* Provence*/ {0, 1.0f, 0.5f, 2.5f, 0.8f, 2.5f},  // open roads between the fields, hill villages
      /* Sakura  */ {0, 1.5f, 0.6f, 0.8f, 2.5f, 2.0f},  // under the trees by the river, villages
      /* Neon    */ {0, 0.5f, 0.0f, 0.6f, 0.4f, 4.0f},  // streets of shops; a park, a rise over the lights
  };
  return kW[std::clamp(int(biome), 0, kBiomeCount - 1)][std::clamp(int(s), 0, kSettings - 1)];
}

void Bridge::locate(float x, float z, float* along, float* across) const {
  float dx = x - centre.x, dz = z - centre.z;
  *along = dx * dir.x + dz * dir.z;
  *across = -dx * dir.z + dz * dir.x;
}

float Bridge::presence(float along) const {
  return along >= 0 ? 1 - smoothstep(down - 70, down, along) : 1 - smoothstep(up - 70, up, -along);
}

float Bridge::cut(float x, float z) const {
  float along, across;
  locate(x, z, &along, &across);
  if (along > down || along < -up || std::fabs(across) >= half) return 0;
  return depth * (1 - smoothstep(bed, half, std::fabs(across))) * presence(along);
}

const Stretch* Landform::at(float s) const {
  for (const Stretch& st : stretches)
    if (s >= st.from && s <= st.to) return &st;
  return nullptr;
}

float Landform::weight(Setting kind, float s, const Stretch** out) const {
  const Stretch* st = at(s);
  if (!st || st->kind != kind) return 0;
  if (out) *out = st;
  return smoothstep(st->from, st->from + 70, s) * (1 - smoothstep(st->to - 70, st->to, s));
}

const Bridge* Landform::bridgeAt(float s, float pad) const {
  for (const Bridge& b : bridges)
    if (s >= b.from - pad && s <= b.to + pad) return &b;
  return nullptr;
}

float Landform::mountains(float dx, float dz) const {
  if (open <= 0) return 1;
  float c = std::cos(std::atan2(dz, dx) - openDir);
  return 1 - open * smoothstep(-0.25f, 0.55f, c);
}

Landform planLandform(const Course& c, const Road& road, float cell) {
  Landform f;
  std::mt19937 rng(c.seed * 2246822519u + 77u);
  auto u = [&] { return float(rng() & 0xFFFFFF) / float(0x1000000); };  // the same on every build
  const bool trail = c.bike == Bike::Mtb;
  const float hw = road.width / 2;

  // The stage as a whole.
  if (u() < 0.55f) f.open = 0.65f + 0.35f * u();
  f.openDir = u() * 6.2831853f;
  f.relief = 0.75f + 0.6f * u();
  // A named route's stage says what it wants; the seed fills in the rest.
  const Curation& plan = c.plan;
  if (plan.on && plan.open >= 0) f.open = plan.open, f.openDir = plan.openDir;
  if (plan.on && plan.relief >= 0) f.relief = plan.relief;

  // Where the road is busy with something else: stacks of hairpins (the
  // legs between the bends too), and the last of a climb with its fans,
  // arch and peaks.
  const int n = int(road.pts.size());
  std::vector<int> pinGap(size_t(n), 1 << 20);  // metres along the road to the nearest hairpin
  for (int i = 0, last = -(1 << 20); i < n; i++) {
    if (road.pts[size_t(i)].hairpin > 0.02f) last = i;
    pinGap[size_t(i)] = i - last;
  }
  for (int i = n - 1, next = 1 << 21; i >= 0; i--) {
    if (road.pts[size_t(i)].hairpin > 0.02f) next = i;
    pinGap[size_t(i)] = std::min(pinGap[size_t(i)], next - i);
  }
  auto pinNear = [&](float s) { return pinGap[size_t(std::clamp(int(s + road.lead), 0, n - 1))]; };
  const bool climb = c.isClimb();
  const float top = c.summitAt();
  auto summit = [&](float s, float before, float after) { return climb && s > top - before && s < top + after; };
  auto meanGrade = [&](float a, float b) { return (c.heightAt(b) - c.heightAt(a)) / std::max(1.0f, b - a) * 100; };

  // Stretches, with open road between.
  Setting last = Setting::Open;
  int villages = 0;
  for (const Stretch& st : plan.stretches) {
    Stretch q = st;
    q.from = std::max(0.0f, q.from), q.to = std::min(c.length, q.to);
    if (q.kind != Setting::Open && q.to - q.from >= 60 && (f.stretches.empty() || q.from >= f.stretches.back().to)) f.stretches.push_back(q);
  }
  for (float s = 60 + 220 * u(); s < c.length - 280 && !plan.on;) {
    float len = 260 + 340 * u();
    len = std::min(len, c.length - 60 - s);
    bool busy = false;
    for (float a = s - 40; a <= s + len + 40 && !busy; a += 10) busy = pinNear(a) < (trail ? 140 : 360) || summit(a, 500, 220);
    if (busy) {
      s += 60;
      continue;
    }
    float w[kSettings], sum = 0;
    for (int k = 0; k < kSettings; k++) {
      w[k] = Setting(k) == last ? 0.0f : settingWeight(c.biome, Setting(k));
      // A village wants a street that isn't a wall, and one or two is plenty.
      if (Setting(k) == Setting::Village && (std::fabs(meanGrade(s, s + len)) > 5 || villages >= (c.length > 3000 ? 2 : 1))) w[k] = 0;
      sum += w[k];
    }
    if (sum <= 0) {
      s += 200;
      continue;
    }
    float pick = u() * sum;
    int kind = 0;
    for (int k = 0; k < kSettings; k++) {
      if (w[k] <= 0) continue;
      kind = k;
      if ((pick -= w[k]) < 0) break;
    }
    Stretch st;
    st.kind = Setting(kind);
    if (st.kind == Setting::Village) len = std::min(len, 230 + 90 * u()), villages++;
    st.from = s, st.to = s + len;
    st.side = u() < 0.5f ? 1 : -1;
    st.size = 0.75f + 0.5f * u();
    f.stretches.push_back(st);
    last = st.kind;
    s += len + 120 + 300 * u();
  }

  // Whether a stream can cross at s; and the bridge there, if its gully
  // fits (a depth of 0: the usual, from the seed).
  auto spot = [&](float s) {
    if (pinNear(s) < 130 || summit(s, 540, 160) || std::fabs(c.gradeAt(s)) > 7) return false;
    const Stretch* st = nullptr;
    for (float a : {s - 45, s, s + 45})
      if (const Stretch* q = f.at(a))
        if (q->kind == Setting::Village || q->kind == Setting::Gorge || q->kind == Setting::Ridge) st = q;
    return !st;
  };
  auto bridge = [&](float s, float depth) {
    RoadPoint rp = road.at(s);
    if (Vector3DotProduct(road.at(s - 45).forward, road.at(s + 45).forward) < 0.82f) return false;
    Bridge b;
    b.at = s;
    b.centre = rp.pos;
    // Down a balcony's hillside; anywhere else, either way.
    const Stretch* here = f.at(s);
    float sign = here && here->kind == Setting::Balcony ? -float(here->side) : (u() < 0.5f ? 1.0f : -1.0f);
    float skew = (u() - 0.5f) * 0.6f;
    Vector3 d = Vector3Scale(rp.right, sign);
    b.dir = Vector3Normalize({d.x * std::cos(skew) - d.z * std::sin(skew), 0, d.x * std::sin(skew) + d.z * std::cos(skew)});
    b.depth = trail ? 4 + 3 * u() : 6.5f + 5.5f * u();
    if (depth > 0) b.depth = depth;
    b.bed = std::max(trail ? 2.5f : 3.5f, 1.3f * cell);
    b.half = b.bed + std::max(1.3f * b.depth, 2.0f * cell);
    b.up = 150 + 130 * u(), b.down = 150 + 130 * u();
    // The road anywhere else near the stream's line cuts the gully short there.
    bool ok = true;
    for (int i = 0; i < n && ok; i += 3) {
      float at = float(i) - road.lead;
      if (std::fabs(at - s) < b.half + 25) continue;
      float along, across;
      b.locate(road.pts[size_t(i)].pos.x, road.pts[size_t(i)].pos.z, &along, &across);
      if (std::fabs(across) > b.half + hw + 16) continue;
      if (along >= 0) b.down = std::min(b.down, along - 30);
      else b.up = std::min(b.up, -along - 30);
      ok = b.up >= 80 && b.down >= 80;
    }
    if (!ok) return false;
    // The deck: as far each way as the road is over the gully.
    auto over = [&](float a) {
      float along, across;
      Vector3 p = road.at(a).pos;
      b.locate(p.x, p.z, &along, &across);
      return std::fabs(across) < b.half;
    };
    b.from = s, b.to = s;
    while (over(b.from) && s - b.from < 40) b.from -= 1;
    while (over(b.to) && b.to - s < 40) b.to += 1;
    if (b.to - b.from > 64) return false;  // the road runs along the gully rather than across it
    b.from -= 1.5f, b.to += 1.5f;
    f.bridges.push_back(b);
    return true;
  };
  // A route's own streams: each at the nearest place to where it was asked
  // for that will take one.
  for (const PlannedBridge& pb : plan.bridges) {
    bool done = false;
    for (float off = 0; off <= 120 && !done; off += 10)
      for (float sign : {1.0f, -1.0f}) {
        float s = pb.at + sign * off;
        if (done || s < 60 || s > c.length - 60 || (off == 0 && sign < 0)) continue;
        bool near = false;
        for (const Bridge& b : f.bridges) near = near || std::fabs(b.at - s) < 150;
        if (!near && spot(s) && bridge(s, pb.depth)) done = true;
      }
  }
  // Streams. Each wants a straightish, not too steep bit of road, clear of
  // hairpins, the summit, villages, gorges and ridges, and a line the road
  // doesn't wander back across.
  for (float s = 180 + 500 * u(); s < c.length - 150 && !plan.on; s += 40) {
    if (!spot(s) || !bridge(s, 0)) continue;
    s += 900 + 1300 * u();
  }
  return f;
}
