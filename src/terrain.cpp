#include "terrain.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <functional>
#include <thread>
#include <unordered_map>

#include "biome.h"
#include "noise.h"
#include "raymath.h"
#include "shapes.h"

namespace {

Color hex(unsigned v) { return {(unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v, 255}; }

Color mix(Color a, Color b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  auto m = [t](unsigned char x, unsigned char y) { return (unsigned char)std::lround(x + (y - x) * t); };
  return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), 255};
}

// Run fn(row) for rows [0, n) across the machine's cores.
void parallelRows(int n, const std::function<void(int)>& fn) {
  int threads = std::clamp(int(std::thread::hardware_concurrency()), 1, 8);
  std::vector<std::thread> pool;
  for (int t = 0; t < threads; t++)
    pool.emplace_back([&, t] {
      for (int r = t; r < n; r += threads) fn(r);
    });
  for (auto& th : pool) th.join();
}

void boxBlur(std::vector<float>& v, int nx, int nz, int r) {
  std::vector<float> tmp(v.size());
  for (int pass = 0; pass < 3; pass++) {
    parallelRows(nz, [&](int z) {
      float s = 0;
      for (int k = -r; k <= r; k++) s += v[size_t(z * nx + std::clamp(k, 0, nx - 1))];
      for (int x = 0; x < nx; x++) {
        tmp[size_t(z * nx + x)] = s / float(2 * r + 1);
        s += v[size_t(z * nx + std::min(x + r + 1, nx - 1))] - v[size_t(z * nx + std::max(x - r, 0))];
      }
    });
    parallelRows(nx, [&](int x) {
      float s = 0;
      for (int k = -r; k <= r; k++) s += tmp[size_t(std::clamp(k, 0, nz - 1) * nx + x)];
      for (int z = 0; z < nz; z++) {
        v[size_t(z * nx + x)] = s / float(2 * r + 1);
        s += tmp[size_t(std::min(z + r + 1, nz - 1) * nx + x)] - tmp[size_t(std::max(z - r, 0) * nx + x)];
      }
    });
  }
}

struct Peak {
  float x, z, tip, r;
};

}  // namespace

Terrain::Terrain(const Course& c, const Road& road, bool smooth_) : smooth(smooth_) {
  const uint32_t seed = c.seed;
  const float halfW = road.width / 2;
  const bool trail = c.bike == Bike::Mtb;
  const Biome& B = biome(c.biome);
  frozen = B.frozen;

  // The block: the course's own road plus a margin. The run-in and run-out
  // carry the road off the edges.
  float rx0 = FLT_MAX, rx1 = -FLT_MAX, rz0 = FLT_MAX, rz1 = -FLT_MAX, ry0 = FLT_MAX, ry1 = -FLT_MAX;
  for (float s = 0; s <= c.length; s += 4) {
    Vector3 p = road.at(s).pos;
    rx0 = std::min(rx0, p.x), rx1 = std::max(rx1, p.x);
    rz0 = std::min(rz0, p.z), rz1 = std::max(rz1, p.z);
    ry0 = std::min(ry0, p.y), ry1 = std::max(ry1, p.y);
  }
  // The run-in and run-out count for the lowest point too: a stage that
  // starts steeply has its run-in below the start, and the water line
  // must be under that or the road would wade in.
  for (const RoadPoint& p : road.pts) ry0 = std::min(ry0, p.pos.y);
  const bool climb = c.isClimb();
  const float margin = 100;
  minX = rx0 - margin, maxX = rx1 + margin, minZ = rz0 - margin, maxZ = rz1 + margin;
  float area = (maxX - minX) * (maxZ - minZ);
  cell_ = std::max(3.0f, std::sqrt(area / 110000.0f));
  nx_ = int((maxX - minX) / cell_) + 1;
  nz_ = int((maxZ - minZ) / cell_) + 1;
  maxX = minX + (nx_ - 1) * cell_;
  maxZ = minZ + (nz_ - 1) * cell_;

  // Nearest road point for every grid vertex, through a grid of bins.
  const float bin = 16;
  const int bx = int((maxX - minX) / bin) + 3, bz = int((maxZ - minZ) / bin) + 3;
  std::vector<std::vector<int>> bins(size_t(bx * bz));
  auto binOf = [&](float x, float z, int& ix, int& iz) {
    ix = std::clamp(int((x - minX) / bin) + 1, 0, bx - 1);
    iz = std::clamp(int((z - minZ) / bin) + 1, 0, bz - 1);
  };
  for (size_t i = 0; i < road.pts.size(); i += 2) {
    int ix, iz;
    binOf(road.pts[i].pos.x, road.pts[i].pos.z, ix, iz);
    bins[size_t(iz * bx + ix)].push_back(int(i));
  }
  // How many rings out from each bin the nearest bin with road in it is
  // (a chessboard distance transform, two passes): the search below starts
  // there, as every ring inside it is empty.
  std::vector<int> firstRing(size_t(bx * bz), 0);
  for (size_t i = 0; i < bins.size(); i++) firstRing[i] = bins[i].empty() ? bx + bz : 0;
  auto relax = [&](int ix, int iz, int jx, int jz) {
    if (jx < 0 || jz < 0 || jx >= bx || jz >= bz) return;
    int& r = firstRing[size_t(iz * bx + ix)];
    r = std::min(r, firstRing[size_t(jz * bx + jx)] + 1);
  };
  for (int iz = 0; iz < bz; iz++)
    for (int ix = 0; ix < bx; ix++)
      relax(ix, iz, ix - 1, iz), relax(ix, iz, ix - 1, iz - 1), relax(ix, iz, ix, iz - 1), relax(ix, iz, ix + 1, iz - 1);
  for (int iz = bz - 1; iz >= 0; iz--)
    for (int ix = bx - 1; ix >= 0; ix--)
      relax(ix, iz, ix + 1, iz), relax(ix, iz, ix + 1, iz + 1), relax(ix, iz, ix, iz + 1), relax(ix, iz, ix - 1, iz + 1);
  const size_t N = size_t(nx_) * size_t(nz_);
  std::vector<float> yr(N), lat(N);
  d_.assign(N, 0);
  s_.assign(N, 0);
  parallelRows(nz_, [&](int z) {
    for (int x = 0; x < nx_; x++) {
      float px = minX + x * cell_, pz = minZ + z * cell_;
      int cx, cz;
      binOf(px, pz, cx, cz);
      float best = FLT_MAX;
      int bi = 0;
      for (int ring = firstRing[size_t(cz * bx + cx)]; ring < 60; ring++) {
        // Only the ring's own bins (its edge), in the same order as a scan
        // of the whole square: the top and bottom rows in full, the two
        // ends of every row between.
        for (int dz = -ring; dz <= ring; dz++)
          for (int dx = -ring; dx <= ring; dx += (dz == -ring || dz == ring || ring == 0) ? 1 : 2 * ring) {
            int ix = cx + dx, iz = cz + dz;
            if (ix < 0 || iz < 0 || ix >= bx || iz >= bz) continue;
            for (int i : bins[size_t(iz * bx + ix)]) {
              float ddx = road.pts[size_t(i)].pos.x - px, ddz = road.pts[size_t(i)].pos.z - pz;
              float dd = ddx * ddx + ddz * ddz;
              if (dd < best) best = dd, bi = i;
            }
          }
        if (best < FLT_MAX && float(ring) * bin > std::sqrt(best) + bin) break;
      }
      size_t k = size_t(z) * size_t(nx_) + size_t(x);
      d_[k] = std::sqrt(best);
      const RoadPoint& rp = road.pts[size_t(bi)];
      yr[k] = rp.pos.y;
      if (trail) {
        // Singletrack lies on the land with only centimetres to spare, so
        // its height here is read off the nearest metre of it exactly (the
        // bins only hold every other point).
        float near = FLT_MAX;
        for (int j = std::max(0, bi - 2); j < std::min(int(road.pts.size()) - 1, bi + 2); j++) {
          Vector3 a = road.pts[size_t(j)].pos, b = road.pts[size_t(j) + 1].pos;
          float abx = b.x - a.x, abz = b.z - a.z;
          float f = std::clamp(((px - a.x) * abx + (pz - a.z) * abz) / std::max(1e-6f, abx * abx + abz * abz), 0.0f, 1.0f);
          float dd = std::hypot(px - a.x - abx * f, pz - a.z - abz * f);
          if (dd < near) near = dd, yr[k] = a.y + (b.y - a.y) * f;
        }
      }
      s_[k] = float(bi) - road.lead;
      lat[k] = (px - rp.pos.x) * rp.right.x + (pz - rp.pos.z) * rp.right.z;  // + to the road's right
    }
  });

  // The land's broad shape: the road's height smeared out, so the slope
  // between two bits of road runs evenly from one to the other.
  std::vector<float> base = yr;
  boxBlur(base, nx_, nz_, std::max(2, int(18 / cell_)));

  // Peaks either side of a summit and behind it.
  std::vector<Peak> peaks;
  if (climb) {
    RoadPoint top = road.at(c.summitAt());
    Vector3 f = top.forward, r = top.right;
    for (int k = 0; k < 4; k++) {
      float side = k == 0 ? -1.0f : (k == 1 ? 1.0f : (k == 2 ? -0.4f : 0.5f));
      float ahead = k < 2 ? 30.0f : 170.0f + 40 * k;
      float off = k < 2 ? 170.0f + 30 * hash01(k, 1, seed) : 110.0f;
      Vector3 p = Vector3Add(top.pos, Vector3Add(Vector3Scale(r, side * off), Vector3Scale(f, ahead)));
      // Gentler country (woods, farmland, moor, coast) gets hills by its summits, not spires.
      float tall = std::clamp(B.mountains, 0.35f, 1.0f);
      peaks.push_back({p.x, p.z, top.pos.y + (110 + 80 * hash01(k, 2, seed)) * tall, 150 + 40 * hash01(k, 3, seed)});
    }
  }

  waterY = ry0 - 5.5f;

  // What the road passes through (landform.h): each setting raises or
  // lowers the land beside its stretch of road. Worked out per vertex from
  // the nearest bit of road, then smoothed, since which bit is nearest (and
  // which side of it) jumps half way between two bits of road.
  form = planLandform(c, road, cell_);
  std::vector<float> shift(N, 0), level(N, 0);
  parallelRows(nz_, [&](int z) {
    for (int x = 0; x < nx_; x++) {
      size_t k = size_t(z) * size_t(nx_) + size_t(x);
      const Stretch* st = form.at(s_[k]);
      if (!st || st->kind == Setting::Open || st->kind == Setting::Woods) continue;
      float w = form.weight(st->kind, s_[k]), d = d_[k];
      float fade = 1 - smoothstep(240, 440, d);
      float above = yr[k] - waterY;  // the road over the water line
      float side = std::clamp(lat[k] / 6, -1.0f, 1.0f) * float(st->side);  // +1 on the stretch's own side
      switch (st->kind) {
        case Setting::Balcony: {
          // Up the hillside on one side, from a cutting at the road's
          // edge; on the other down to the valley, a lake if the road is
          // low, or the sea.
          float up = 11 * smoothstep(halfW + 3, halfW + 10, d) +
                     72 * st->size * std::max(0.6f, B.mountains) * smoothstep(halfW + 8, 150, d);
          float drop = B.sea ? std::clamp(above + 10, 30.0f, 90.0f)
                             : std::min(60 * st->size, above + (B.lakes > 0 ? 4.0f : -2.0f));
          float down = std::max(0.0f, drop) * smoothstep(halfW + 3, 85, d);
          shift[k] = w * fade * (side > 0 ? side * up : side * down);
          break;
        }
        case Setting::Gorge: {
          // Walls on both sides, the stretch's own side the taller. The
          // other is a lower wall with the land rising behind it, kept
          // under the diorama camera's line of sight (it looks down from
          // the lower side at 36 degrees).
          float tall = (B.terraces ? 80 : 62) * st->size * smoothstep(halfW + 5, halfW + 34, d);
          float low = 15 * smoothstep(halfW + 5, halfW + 16, d) + 30 * st->size * smoothstep(45, 105, d);
          float a = (side + 1) / 2;
          shift[k] = w * fade * (low + (tall - low) * a);
          break;
        }
        case Setting::Ridge: {
          // The land falls away on both sides: to the water where it can.
          float drop = B.sea ? std::clamp(above + 8, 20.0f, 70.0f)
                             : std::min(42 * st->size, above + (B.lakes > 0 ? 3.0f : -2.0f));
          shift[k] = -w * std::max(0.0f, drop) * smoothstep(halfW + 5, 105, d) * fade;
          break;
        }
        case Setting::Village:
          // Level ground for the houses.
          level[k] = w * 0.85f * (1 - smoothstep(24, 75, d));
          break;
        default: break;
      }
    }
  });
  boxBlur(shift, nx_, nz_, std::max(1, int(5 / cell_)));
  boxBlur(level, nx_, nz_, std::max(1, int(6 / cell_)));

  // A named route's landmarks each stand on level ground of their own, and
  // its mounds (knolls, crags, buttes, hollows, lakes) are worked into the land.
  struct Spot {
    float x, z, r, y;
    Mound::Kind kind;
  };
  std::vector<Spot> pads, mounds;
  for (const Landmark& lm : c.plan.landmarks) {
    if (lm.over) continue;
    RoadPoint rp = road.at(lm.at);
    Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, float(lm.side) * (halfW + lm.off)));
    pads.push_back({p.x, p.z, lm.pad, rp.pos.y + lm.raise, Mound::Knoll});
  }
  for (const Mound& m : c.plan.mounds) {
    RoadPoint rp = road.at(m.at);
    Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, float(m.side) * (halfW + m.off)));
    mounds.push_back({p.x, p.z, std::max(m.radius, 2 * cell_), m.height, m.kind});
  }

  const float midX = (minX + maxX) / 2, midZ = (minZ + maxZ) / 2;
  if (B.volcano) {
    // The volcano stands where the road leaves it most room, as big as
    // fits; and there's always another across the water.
    size_t far = 0;
    for (size_t k = 0; k < N; k++)
      if (d_[k] > d_[far]) far = k;
    float room = d_[far] * 0.82f - 25;
    if (room >= 170) {
      volcano.x = minX + float(far % size_t(nx_)) * cell_, volcano.z = minZ + float(far / size_t(nx_)) * cell_;
      volcano.r = std::min(room, 520.0f), volcano.h = volcano.r * 0.52f;
      volcano.foot = base[far], volcano.seed = seed;
    }
    float a = hash01(3, 7, seed) * 6.2831853f, out = std::max(maxX - minX, maxZ - minZ) / 2 + 1500 + 900 * hash01(4, 7, seed);
    farVolcano.x = midX + out * std::cos(a), farVolcano.z = midZ + out * std::sin(a);
    farVolcano.r = 1250, farVolcano.h = 640, farVolcano.foot = waterY - 20, farVolcano.seed = seed + 1;
  }
  const float shelf = halfW + std::max(0.6f, 1.45f * cell_);
  h_.resize(N);
  // The land as it would lie without the road's shelf: kept for a trail,
  // whose shelf follows the hillside across (see crossFall).
  std::vector<float> natural(trail ? N : 0);
  parallelRows(nz_, [&](int z) {
    for (int x = 0; x < nx_; x++) {
      size_t k = size_t(z) * size_t(nx_) + size_t(x);
      float px = minX + x * cell_, pz = minZ + z * cell_;
      float h = base[k];
      float away = smoothstep(halfW + 4, 70, d_[k]);
      // Hills and hollows away from the road, bigger where the land is high.
      float relief = (22 + 0.25f * (yr[k] - ry0)) * B.relief * form.relief;
      h += fbm(px * 0.0045f, pz * 0.0045f, seed, 4) * relief * away;
      // The road runs in a valley: mountains rise towards the block's edges.
      float ex = std::fabs(px - (minX + maxX) / 2) / ((maxX - minX) / 2);
      float ez = std::fabs(pz - (minZ + maxZ) / 2) / ((maxZ - minZ) / 2);
      float edge = smoothstep(0.45f, 1.0f, std::max(ex, ez)) * smoothstep(60, 220, d_[k]);
      h += edge * edge * (110 + 130 * ridged(px * 0.006f, pz * 0.006f, seed + 17, 4)) * B.mountains *
           form.mountains(px - midX, pz - midZ);
      h += fbm(px * 0.02f, pz * 0.02f, seed + 3, 3) * (0.8f + 3.5f * away);
      if (B.dunes) h += duneHeight(px, pz, seed) * smoothstep(halfW + 5, halfW + 48, d_[k]);
      // Some hollows sink below the water line and make lakes.
      float hollow = B.lakes <= 0 ? 0.0f
                                  : smoothstep(0.15f + 0.3f * (1 - B.lakes), 0.55f + 0.3f * (1 - B.lakes),
                                               fbm(px * 0.004f, pz * 0.004f, seed + 13, 2));
      hollow = std::min(hollow, 1.0f);
      hollow *= 1 - smoothstep(0, 15, shift[k]);  // no lake up a balcony's hillside or in a gorge's wall
      h -= hollow * away * (h - waterY + 4) * 0.9f;
      float crest = ridged(px * 0.008f, pz * 0.008f, seed + 7);
      float mtn = h;
      for (const Peak& pk : peaks) {
        float dd = std::sqrt((px - pk.x) * (px - pk.x) + (pz - pk.z) * (pz - pk.z));
        float v = std::max(0.0f, 1 - dd / pk.r);
        if (v <= 0) continue;
        float shape = std::min(1.0f, std::pow(v, 1.5f) * (3 - 2 * v));
        mtn = std::max(mtn, h + (pk.tip * (0.85f + 0.3f * crest) - h) * shape);
      }
      mtn += ridged(px * 0.03f, pz * 0.03f, seed + 9, 3) * std::min(mtn - h, 40.0f) * 0.35f;
      h += (mtn - h) * smoothstep(25, 90, d_[k]);
      // (A setting's drop stops at the water: a lake at most, and in the desert not that.)
      if (shift[k] < 0 && !B.sea) h = std::max(h + shift[k], std::min(h, waterY + (B.lakes > 0 ? -4.0f : 2.5f)));
      else h += shift[k];
      h += (yr[k] - 0.1f - h) * level[k];
      for (const Spot& pd : pads) {
        float dd = std::hypot(px - pd.x, pz - pd.z);
        if (dd < pd.r + 26) h += (pd.y - 0.1f - h) * (1 - smoothstep(pd.r, pd.r + 26, dd));
      }
      for (const Spot& m : mounds) {
        float v = 1 - std::hypot(px - m.x, pz - m.z) / m.r;
        if (v <= 0) continue;
        float keep = smoothstep(halfW + 6, halfW + 26, d_[k]);  // not on the road
        float soft = v * v * (3 - 2 * v);
        switch (m.kind) {
          case Mound::Knoll: h += m.y * soft * keep; break;
          case Mound::Crag:  // steep-sided and rough, so it shows as rock
            h += m.y * smoothstep(0.0f, 0.4f, v) * (0.72f + 0.28f * v) * (1 + 0.3f * fbm(px * 0.035f, pz * 0.035f, seed + 91, 3)) * keep;
            break;
          case Mound::Butte: h += m.y * smoothstep(0.0f, 0.24f, v) * (1 + 0.04f * fbm(px * 0.05f, pz * 0.05f, seed + 92, 2)) * keep; break;
          case Mound::Hollow: h -= m.y * soft * keep; break;
          case Mound::Lake:  // down under the water line, whatever the land was doing
            h += std::min(0.0f, waterY - 3.5f - h) * smoothstep(0.0f, 0.5f, v) * keep;
            break;
        }
      }
      if (B.sea) {
        // An island: the land slopes down to beaches and the sea at the edges.
        float coast = smoothstep(0.45f, 0.92f, std::max(ex, ez) + 0.12f * fbm(px * 0.01f, pz * 0.01f, seed + 23, 2));
        coast *= smoothstep(halfW + 30, halfW + 130, d_[k]);
        h += (waterY - 12 - h) * coast;
      }
      // The volcano: the land rises to it from wherever it was (the sea too).
      if (float cone = volcano.height(px, pz)) h = std::max(h, std::max(h, volcano.foot - 15) + cone);
      if (B.terraces) {
        // Red rock: the land steps down in ledges with sheer faces between.
        const float step = 7.5f;
        // (Ledges start above the water line: a dry canyon floor, no lakes.)
        float f = (h - waterY - 1.5f) / step, fl = std::max(0.0f, std::floor(f));
        float stepped = waterY + 1.5f + (fl + smoothstep(0.72f, 1.0f, f - fl)) * step;
        h += (stepped - h) * smoothstep(halfW + 8, halfW + 40, d_[k]);
      }
      // Cut and fill: the ground meets the road edge and blends out.
      // Level out to `shelf`: far enough that no triangle with a corner on
      // the road has another up a bank, so the land never laps over the tarmac.
      float t = smoothstep(shelf, shelf + 10.4f, d_[k]);
      float flat = yr[k] - 0.12f;
      h_[k] = flat + (h - flat) * t;
      if (trail) natural[k] = h;
    }
  });
  if (trail) {
    // Singletrack isn't a road on a built-up bench: across a hillside the
    // ground keeps some of its fall right through the trail, and the trail
    // (scenery.cpp trailSurface) leans with it. The fall at each metre of
    // trail is the land's, measured a stride beyond the shelf either side,
    // up to kTrailMaxFall; level by bridges and round switchbacks (their
    // berms), and smoothed along the way.
    auto sampleNatural = [&](float x, float z) {
      float fx = std::clamp((x - minX) / cell_, 0.0f, float(nx_ - 1) - 0.001f);
      float fz = std::clamp((z - minZ) / cell_, 0.0f, float(nz_ - 1) - 0.001f);
      int ix = int(fx), iz = int(fz);
      float tx = fx - ix, tz = fz - iz;
      auto at = [&](int a, int b) { return natural[size_t(b) * size_t(nx_) + size_t(a)]; };
      float a = at(ix, iz) + (at(ix + 1, iz) - at(ix, iz)) * tx;
      float b = at(ix, iz + 1) + (at(ix + 1, iz + 1) - at(ix, iz + 1)) * tx;
      return a + (b - a) * tz;
    };
    const float reach = shelf + 6;
    std::vector<float> fall(road.pts.size(), 0);
    for (size_t i = 0; i < road.pts.size(); i++) {
      const RoadPoint& rp = road.pts[i];
      Vector3 l = Vector3Subtract(rp.pos, Vector3Scale(rp.right, reach)), r = Vector3Add(rp.pos, Vector3Scale(rp.right, reach));
      if (!inside(l.x, l.z, cell_) || !inside(r.x, r.z, cell_)) continue;
      float g = (sampleNatural(r.x, r.z) - sampleNatural(l.x, l.z)) / (2 * reach);
      float s = float(i) - road.lead;
      if (form.bridgeAt(s, 12)) g = 0;
      fall[i] = std::clamp(g, -kTrailMaxFall, kTrailMaxFall) * (1 - std::min(1.0f, rp.hairpin * 2));
    }
    fall_.assign(fall.size(), 0);
    const int span = 8;
    for (size_t i = 0; i < fall.size(); i++) {
      float sum = 0;
      int n = 0;
      for (int j = std::max(0, int(i) - span); j <= std::min(int(fall.size()) - 1, int(i) + span); j++) sum += fall[size_t(j)], n++;
      fall_[i] = sum / float(n);
    }
    lead_ = road.lead;
    parallelRows(nz_, [&](int z) {
      for (int x = 0; x < nx_; x++) {
        size_t k = size_t(z) * size_t(nx_) + size_t(x);
        float t = smoothstep(shelf, shelf + 10.4f, d_[k]);
        // (Just under the trail's edges, which sit on it: see trailSurface.)
        float flat = yr[k] - kTrailSink + crossFall(s_[k]) * lat[k];
        h_[k] = flat + (natural[k] - flat) * t;
      }
    });
  }
  // Streams: each cuts its gully down through the land, and through the
  // road's own bed, which is where the bridge goes.
  g_.assign(N, 0);
  for (const Bridge& b : form.bridges)
    parallelRows(nz_, [&](int z) {
      for (int x = 0; x < nx_; x++) {
        float cut = b.cut(minX + x * cell_, minZ + z * cell_);
        if (cut <= 0) continue;
        size_t k = size_t(z) * size_t(nx_) + size_t(x);
        h_[k] -= cut;
        g_[k] = std::max(g_[k], cut / b.depth);
      }
    });

  peakY = -FLT_MAX;
  float lowY = FLT_MAX;
  for (float v : h_) peakY = std::max(peakY, v), lowY = std::min(lowY, v);
  baseY = std::min(lowY, waterY) - 26;
  snowLine = (climb ? ry1 + 45 : ry1 + 110) + B.snowLine;
  treeLine = (climb ? ry1 + 12 : ry1 + 70) + B.treeLine;
  const float rockLine = climb ? ry1 + 10 : ry1 + 60;

  // Low-poly mesh: grid vertices nudged sideways so triangles are
  // irregular, each triangle its own colour.
  auto vert = [&](int x, int z) {
    size_t k = size_t(z) * size_t(nx_) + size_t(x);
    float jx = 0, jz = 0;
    bool edge = x == 0 || z == 0 || x == nx_ - 1 || z == nz_ - 1;
    if (!edge && d_[k] > halfW + std::max(3.0f, 1.45f * cell_)) {  // (not the level shelf by the road)
      jx = (hash01(x, z, seed + 11) - 0.5f) * cell_ * 0.55f;
      jz = (hash01(x, z, seed + 12) - 0.5f) * cell_ * 0.55f;
    }
    return Vector3{minX + x * cell_ + jx, h_[k], minZ + z * cell_ + jz};
  };

  const Color grassA = B.grassA, grassB = B.grassB, grassDark = B.grassDark, meadow = B.meadow, rockA = B.rockA,
              rockB = B.rockB, snow = B.snow, gravel = B.verge, dirt = hex(0x8c6c4a), sand = B.sand, turf = B.turf;
  // Woods, farmland, moor and coast keep their green on all but the
  // steepest ground, where the alpine biomes turn to rock.
  const bool gentle = B.mountains < 0.7f && !B.snowy;
  // Tuscan fields, heather and leaf litter.
  const Color fieldCols[6] = {hex(0xd9be6a), hex(0x9fbf5c), hex(0xa47c55), hex(0xe3c13a), hex(0x9b86c4), hex(0xcdb98a)};
  const Color lavenderEarth = hex(0xcdb991);  // pale and stony, under the rows of lavender
  const Color heather = hex(0x7e5f78), peat = hex(0x7a6248), leaves = hex(0xc0703a);
  // A triangle's colour from its centre, its (upward) normal and how far
  // it is from the road; `fine` and `patch` are its small and large noise.
  // `coarse` (0..1) is for the big triangles far out, which leave out the
  // small patterns (single fields, heather) that would only look like confetti.
  auto colourOf = [&](Vector3 m, Vector3 n, float dist, float fine, float patch, float coarse = 0) {
    Color col;
    float gully = coarse > 0 ? 0.0f : gullyAt(m.x, m.z);
    if (gully > 0.72f) {
      col = mix(mix(sand, rockB, B.lakes > 0 && !B.dunes ? 0.45f : 0.1f), rockA, fine * 0.3f);  // a stream's stony bed (or a dry wash)
    } else if (gully > 0.08f && n.y < 0.9f) {
      col = mix(mix(rockA, rockB, fine), grassDark, B.terraces ? 0.0f : 0.35f * patch + 0.3f);  // its banks
    } else if (!trail && dist < halfW + 1.6f && n.y > 0.72f) {  // the verge (a cutting's face is rock)
      // (Singletrack has none: the grass comes right up to the worn line.)
      col = mix(gravel, dirt, fine * 0.3f);
    } else if (m.y < waterY + (B.sea ? 2.6f : 0.8f)) {
      col = mix(sand, shade(sand, 0.92f), fine);  // shore, beach and lake bed
    } else if (B.terraces && n.y < 0.75f) {
      // Cliff faces banded in the sandstone's layers.
      col = mix(B.strata[(int(std::floor(m.y / 2.5f)) % 4 + 4) % 4], rockB, 0.25f + 0.2f * fine);
    } else if (gentle ? n.y < 0.42f + 0.08f * patch
                      : (n.y < 0.62f && m.y > ry0 + (ry1 - ry0) * 0.55f && climb) || n.y < 0.5f ||
                            (m.y > rockLine && n.y < 0.8f && patch > -0.1f && !B.terraces) ||
                            (coarse > 0 && m.y > rockLine + 60 && n.y < 0.93f && !B.terraces)) {
      col = mix(rockA, rockB, fine);
    } else if (m.y > snowLine + patch * 25 + 120 * coarse) {  // far off, snow on the tops only
      col = B.snowy ? mix(snow, grassB, 0.35f + 0.4f * patch + 0.3f * fine) : snow;
    } else {
      float low = smoothstep(ry0 + (ry1 - ry0) * 0.3f + 5, ry0 - 5, m.y);  // lusher low down
      col = mix(grassA, grassB, patch * 0.8f + 0.5f);
      col = mix(col, meadow, low * 0.6f);
      col = mix(col, grassDark, smoothstep(0.85f, 0.65f, n.y));
      if (m.y > rockLine - 15) col = mix(col, turf, 0.35f);
      if (B.fields && n.y > 0.9f && dist > halfW + 5 && coarse < 0.2f) {
        // A patchwork of fields on a grid turned to the land.
        float edge;
        int f = fieldAt(m.x, m.z, seed, B.lavender, &edge);
        if (f >= 0 && edge < 0.46f) {
          Color crop = fieldCols[f];
          // Where the lavender stands in rows by the road (see the rows in
          // scenery.cpp) the ground is the bare stony earth between them;
          // further off, where there are no rows, the land's colour is the crop.
          if (f == 4 && B.lavender) crop = mix(lavenderEarth, crop, smoothstep(50, 66, dist));
          col = mix(crop, col, 0.15f * fine);
        }
      }
      if (B.heath) {
        float hp = fbm(m.x * 0.03f, m.z * 0.03f, seed + 45, 2);
        col = mix(col, hp > 0 ? heather : peat, smoothstep(0.05f, 0.35f, std::fabs(hp)) * 0.55f * (1 - coarse * 0.6f));
      }
      if (B.id == BiomeId::Autumn) col = mix(col, leaves, smoothstep(0.1f, 0.45f, patch) * 0.6f);
      if (B.petals && m.y < treeLine - 60) col = mix(col, hex(0xf6bdd0), smoothstep(0.1f, 0.26f, patch) * (0.9f - 0.3f * fine));
      // Sand: paler along the crests, deeper in colour down the slip faces.
      if (B.dunes) col = mix(col, grassDark, smoothstep(0.93f, 0.8f, n.y) * 0.7f);
      // An oasis: green round the water, in the sand.
      if (B.oasis > 0) col = mix(col, hex(0x86a858), smoothstep(waterY + B.oasis * 0.8f, waterY + 1.2f, m.y) * (0.75f - 0.2f * fine));
      if (trail && dist < 60 && coarse <= 0 && !B.snowy) {
        // Singletrack in the woods: under the trees the ground is darker,
        // leaf litter and bare earth more than grass.
        float w = form.weight(Setting::Woods, roadSAt(m.x, m.z)) * (1 - smoothstep(25, 60, dist));
        col = mix(col, mix(grassDark, B.id == BiomeId::Autumn ? hex(0x9a6a3a) : hex(0x6e5a3c), 0.35f + 0.3f * fine), 0.6f * w);
      }
    }
    if (m.y > waterY) col = farVolcano.colour(volcano.colour(col, m.x, m.z, fine), m.x, m.z, fine);
    return col;
  };
  // A block triangle's colour (or with smooth shading, a vertex's) from
  // where it is, its (upward) normal and `fine`, its speckle (0..1).
  auto blockColour = [&](Vector3 m, Vector3 n, float fine) {
    float dist = roadDistAt(m.x, m.z);
    float patch = fbm(m.x * 0.02f, m.z * 0.02f, seed + 21, 3);
    return shade(colourOf(m, n, dist, fine, patch), 0.95f + 0.1f * fine);
  };
  for (int z = 0; z + 1 < nz_; z++)
    for (int x = 0; x + 1 < nx_; x++) {
      Vector3 v00 = vert(x, z), v10 = vert(x + 1, z), v01 = vert(x, z + 1), v11 = vert(x + 1, z + 1);
      bool flip = hash01(x, z, seed + 5) > 0.5f;
      Vector3 tris[2][3] = {{v00, v01, v10}, {v10, v01, v11}};
      if (flip) {
        tris[0][0] = v00, tris[0][1] = v01, tris[0][2] = v11;
        tris[1][0] = v00, tris[1][1] = v11, tris[1][2] = v10;
      }
      for (int t = 0; t < 2; t++) {
        Vector3 a = tris[t][0], b = tris[t][1], cc = tris[t][2];
        Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(cc, a)));
        if (n.y < 0) n = Vector3Negate(n);
        Vector3 m = Vector3Scale(Vector3Add(Vector3Add(a, b), cc), 1.0f / 3);
        soup_.at(m).tri(a, b, cc, blockColour(m, n, hash01(x * 2 + t, z, seed + 31)));
      }
    }

  // The land beyond the block, out to the horizon: rings of ever bigger
  // triangles round it, the first ring sharing the block's own edge
  // vertices so there is no seam. Near the block the land carries on as
  // it was; further out it settles to the country's general lie, with
  // hills, and the biome's mountain ranges (or the open sea) rising out of
  // the haze. Haze hides the outer edge (horizonStart..horizonEnd).
  {
    // The block's edge as a closed loop, and where along it (0..1) each point is.
    std::vector<Vector3> rim;
    for (int x = 0; x < nx_ - 1; x++) rim.push_back(vert(x, 0));
    for (int z = 0; z < nz_ - 1; z++) rim.push_back(vert(nx_ - 1, z));
    for (int x = nx_ - 1; x > 0; x--) rim.push_back(vert(x, nz_ - 1));
    for (int z = nz_ - 1; z > 0; z--) rim.push_back(vert(0, z));
    // The same loop through the land's broad shape (the road's heights smeared out).
    std::vector<float> rimBase;
    for (int x = 0; x < nx_ - 1; x++) rimBase.push_back(base[size_t(x)]);
    for (int z = 0; z < nz_ - 1; z++) rimBase.push_back(base[size_t(z) * size_t(nx_) + size_t(nx_ - 1)]);
    for (int x = nx_ - 1; x > 0; x--) rimBase.push_back(base[size_t(nz_ - 1) * size_t(nx_) + size_t(x)]);
    for (int z = nz_ - 1; z > 0; z--) rimBase.push_back(base[size_t(z) * size_t(nx_)]);
    const int P = int(rim.size());
    std::vector<float> ru(static_cast<size_t>(P) + 1, 0.0f);
    for (int i = 1; i <= P; i++) {
      Vector3 p = rim[size_t(i - 1)], q = rim[size_t(i % P)];
      ru[size_t(i)] = ru[size_t(i - 1)] + std::hypot(q.x - p.x, q.z - p.z);
    }
    const float rimLen = ru[size_t(P)];
    for (float& u : ru) u /= rimLen;
    // The general lie of the land along the edge: its broad shape smoothed
    // over about a twelfth of the way round each side.
    std::vector<float> lie(static_cast<size_t>(P));
    {
      std::vector<double> sum(size_t(3 * P) + 1, 0);  // the loop three times over
      for (int i = 0; i < 3 * P; i++) sum[size_t(i) + 1] = sum[size_t(i)] + rimBase[size_t(i % P)];
      const int w = std::min(std::max(1, P / 12), P - 1);
      for (int i = 0; i < P; i++)
        lie[size_t(i)] = float((sum[size_t(P + i + w) + 1] - sum[size_t(P + i - w)]) / double(2 * w + 1));
    }
    // Position and lie on the edge at u, by straight lines between edge points.
    auto onRim = [&](float u, float* lieOut) {
      u -= std::floor(u);
      int i = int(std::upper_bound(ru.begin(), ru.end(), u) - ru.begin()) - 1;
      i = std::clamp(i, 0, P - 1);
      float t = (u - ru[size_t(i)]) / std::max(1e-9f, ru[size_t(i) + 1] - ru[size_t(i)]);
      Vector3 p = Vector3Lerp(rim[size_t(i)], rim[size_t((i + 1) % P)], t);
      *lieOut = lie[size_t(i)] + (lie[size_t((i + 1) % P)] - lie[size_t(i)]) * t;
      return p;
    };

    const float cx = (minX + maxX) / 2, cz = (minZ + maxZ) / 2;
    const float halfMin = std::min(maxX - minX, maxZ - minZ) / 2;
    const float size = std::max(maxX - minX, maxZ - minZ);
    reach = std::max(8000.0f, 4.0f * size);
    horizonStart = halfMin + reach * 0.55f;
    horizonEnd = halfMin + reach * 0.97f;
    centreX = cx, centreZ = cz;

    // Rings: close together by the block, further apart (and with fewer
    // points round) going out.
    std::vector<float> ringD = {0};
    for (float d = 0, step = cell_ * 2; d < reach;) {
      d = std::min(reach, d + step);
      ringD.push_back(d);
      step *= 1.15f;
    }
    auto height = [&](Vector3 e, float lieY, float px, float pz, float d) {
      // The block's own recipe carried on: its hills, and the mountains
      // it raises towards its edges (the same noise, so they run on across
      // the seam), giving way further out to bigger, broader ranges.
      float h = lieY + fbm(px * 0.0045f, pz * 0.0045f, seed, 4) * (22 + 0.25f * (lieY - ry0)) * B.relief * form.relief;
      float open = form.mountains(px - cx, pz - cz);
      float nearM = (110 + 130 * ridged(px * 0.006f, pz * 0.006f, seed + 17, 4)) * B.mountains * open;
      h += nearM * (1 - smoothstep(250, 1400, d));
      float ranges = ridged(px * 0.0011f, pz * 0.0011f, seed + 53, 5);
      h += smoothstep(400, 2500, d) * B.mountains * (60 + 520 * ranges * ranges) * (0.12f + 0.88f * open);
      if (B.dunes) h += duneHeight(px, pz, seed);
      if (B.sea) {
        // Open sea, with the odd island.
        float isle = smoothstep(0.62f, 0.85f, ridged(px * 0.0016f, pz * 0.0016f, seed + 55, 3));
        h = waterY - 35 + isle * (60 + 80 * B.mountains);
        if (float cone = volcano.height(px, pz)) h = std::max(h, std::max(h, volcano.foot - 15) + cone);
        if (float cone = farVolcano.height(px, pz)) h = std::max(h, farVolcano.foot + cone);
        if (B.fjord)
          if (float wall = fjordWall(px, pz, d, seed)) h = std::max(h, waterY - 35 + wall);
      } else {
        // No lakes out here: they would flicker against the land at this distance.
        h = std::max(h, waterY + 2 + d * 0.004f);
      }
      // Start exactly at the block's edge.
      h = e.y + (h - e.y) * smoothstep(0, 90, d);
      if (B.terraces) {
        const float step = 7.5f + std::min(d * 0.004f, 20.0f);  // bigger mesas further out
        float f = (h - waterY - 1.5f) / step, fl = std::max(0.0f, std::floor(f));
        float stepped = waterY + 1.5f + (fl + smoothstep(0.72f, 1.0f, f - fl)) * step;
        h += (stepped - h) * smoothstep(0, 60, d);
      }
      return h;
    };
    // A skirt triangle's colour from its centre and its (upward) normal.
    auto skirtColour = [&](Vector3 m, Vector3 nrm) {
      // Big far triangles take less of the speckle, or they look patchy.
      float out = std::hypot(m.x - cx, m.z - cz) - halfMin;
      float fine = 0.5f + (hash01(int(std::floor(m.x)), int(std::floor(m.z)), seed + 31) - 0.5f) *
                              (1 - 0.75f * smoothstep(100, 1500, out));
      // Colour by a gentler slope than the facet's: each big facet is a
      // whole hillside, and by its own slope they flick rock, snow, rock.
      float coarse = smoothstep(20, 300, out);
      // The large-scale noise at a scale to match the triangles, or it flickers between neighbours.
      float patch = fbm(m.x * (0.02f - 0.017f * coarse), m.z * (0.02f - 0.017f * coarse), seed + 21, 3);
      Vector3 soft = Vector3Normalize({nrm.x * (1 - 0.35f * coarse), nrm.y, nrm.z * (1 - 0.35f * coarse)});
      Color col = colourOf(m, soft, FLT_MAX, fine, patch, coarse);
      if (B.fields && coarse >= 0.2f && soft.y > 0.9f) {
        // Farmland far off: a soft wash of the fields' colours.
        float f = fbm(m.x * 0.004f, m.z * 0.004f, seed + 59, 2);
        col = mix(col, f > 0 ? fieldCols[B.lavender ? 4 : 0] : fieldCols[B.lavender ? 0 : 2], std::fabs(f) * 0.6f);
      }
      // Woods: from afar the trees read as darker patches on the green.
      if (B.forest > 0 && !B.snowy && B.oasis <= 0 && m.y < treeLine && m.y > waterY + 3 && nrm.y > 0.6f &&
          fbm(m.x * 0.0035f, m.z * 0.0035f, seed + 57, 3) > 0.35f - 0.25f * std::min(B.forest, 1.5f))
        col = mix(col, shade(grassDark, 0.7f), 0.6f);
      return shade(col, 0.95f + 0.1f * fine);
    };
    std::vector<Vector3> prev = rim, cur;
    std::vector<float> prevU(ru.begin(), ru.end() - 1), curU;
    float farX0 = minX, farX1 = maxX, farZ0 = minZ, farZ1 = maxZ;
    for (size_t k = 1; k < ringD.size(); k++) {
      float d = ringD[k];
      float step = d - ringD[k - 1];
      int n = int((rimLen + 6.2832f * d) / (step * 1.2f));
      n = std::clamp(n, 200, P);
      cur.resize(size_t(n));
      curU.resize(size_t(n));
      for (int j = 0; j < n; j++) {
        float u = float(j) / float(n), lieY;
        Vector3 e = onRim(u, &lieY);
        Vector2 dir = Vector2Normalize({e.x - cx, e.z - cz});
        float px = e.x + dir.x * d, pz = e.z + dir.y * d;
        cur[size_t(j)] = {px, height(e, lieY, px, pz, d), pz};
        curU[size_t(j)] = u;
        farX0 = std::min(farX0, px), farX1 = std::max(farX1, px);
        farZ0 = std::min(farZ0, pz), farZ1 = std::max(farZ1, pz);
      }
      // Stitch the two rings by how far round each point is.
      auto tri = [&](Vector3 a, Vector3 b, Vector3 c) {
        Vector3 nrm = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
        if (nrm.y < 0) nrm = Vector3Negate(nrm);
        Vector3 m = Vector3Scale(Vector3Add(Vector3Add(a, b), c), 1.0f / 3);
        skirt_.at(m).tri(a, b, c, skirtColour(m, nrm));
      };
      const int na = int(prev.size()), nb = n;
      int i = 0, j = 0;
      while (i < na || j < nb) {
        float ua = i < na ? (i + 1 < na ? prevU[size_t(i + 1)] : 1.0f) : 2.0f;
        float ub = j < nb ? (j + 1 < nb ? curU[size_t(j + 1)] : 1.0f) : 2.0f;
        Vector3 a = prev[size_t(i % na)], b = cur[size_t(j % nb)];
        if (ua <= ub) {
          tri(a, prev[size_t((i + 1) % na)], b);
          i++;
        } else {
          tri(a, cur[size_t((j + 1) % nb)], b);
          j++;
        }
      }
      prev.swap(cur);
      prevU.swap(curU);
    }
    if (smooth) {
      // Smooth shading. Each vertex takes the average facing of the
      // triangles round it (weighted by their area), across the block and
      // the skirt alike so there's no seam between them, and is coloured
      // by itself, so colours blend across each triangle instead of
      // changing at its edges. A vertex is found by its exact position:
      // the triangles sharing it copied the same floats.
      struct Key {
        uint32_t x, y, z;
        bool operator==(const Key& o) const { return x == o.x && y == o.y && z == o.z; }
      };
      struct KeyHash {
        size_t operator()(const Key& k) const { return (size_t(k.x) * 73856093u) ^ (size_t(k.y) * 19349663u) ^ (size_t(k.z) * 83492791u); }
      };
      struct Vert {
        Vector3 n{0, 0, 0};
        Color c[2]{};
        bool have[2]{false, false};  // c[0] is its colour in the block, c[1] in the skirt
      };
      auto keyOf = [](Vector3 p) {
        Key k;
        std::memcpy(&k.x, &p.x, 4), std::memcpy(&k.y, &p.y, 4), std::memcpy(&k.z, &p.z, 4);
        return k;
      };
      const std::vector<Soup*> parts[2] = {soup_.soups(), skirt_.soups()};
      std::unordered_map<Key, Vert, KeyHash> verts;
      verts.reserve(size_t(nx_) * size_t(nz_) * 2);
      for (auto& list : parts)
        for (Soup* sp : list)
          for (size_t i = 0; i + 2 < sp->pos.size(); i += 3) {
            Vector3 a = sp->pos[i], b = sp->pos[i + 1], cc = sp->pos[i + 2];
            Vector3 f = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(cc, a));  // length: twice the area
            if (f.y < 0) f = Vector3Negate(f);
            for (Vector3 p : {a, b, cc}) {
              Vert& v = verts[keyOf(p)];
              v.n = Vector3Add(v.n, f);
            }
          }
      for (int w = 0; w < 2; w++)
        for (Soup* sp : parts[w]) {
          sp->nrm.resize(sp->pos.size());
          for (size_t i = 0; i < sp->pos.size(); i++) {
            Vector3 p = sp->pos[i];
            Vert& v = verts[keyOf(p)];
            Vector3 n = Vector3Length(v.n) > 0 ? Vector3Normalize(v.n) : Vector3{0, 1, 0};
            if (!v.have[w]) {
              v.c[w] = w == 0 ? blockColour(p, n, hash01(int(std::floor(p.x * 0.5f)), int(std::floor(p.z * 0.5f)), seed + 31))
                              : skirtColour(p, n);
              v.have[w] = true;
            }
            sp->nrm[i] = n;
            sp->col[i] = v.c[w];
          }
        }
    }
    // The water's surface, one sheet across the block and out to the
    // horizon: the land hides it everywhere but the hollows (and the sea).
    waterSoup_.quad({farX0, waterY, farZ0}, {farX1, waterY, farZ0}, {farX1, waterY, farZ1}, {farX0, waterY, farZ1},
                    B.waterTop);
  }
  // The streams themselves: a ribbon of water down each gully's bed,
  // narrowing to nothing at its ends. (None in the desert: a dry wash.)
  if (B.lakes > 0 && !B.dunes) {
    for (const Bridge& b : form.bridges) {
      const Vector3 across{-b.dir.z, 0, b.dir.x};
      bool have = false;
      Vector3 pl{}, pr{};
      for (float a = -b.up; a <= b.down; a += std::max(3.0f, cell_ * 0.75f)) {
        Vector3 p = Vector3Add(b.centre, Vector3Scale(b.dir, a));
        float w = b.bed * 0.85f * smoothstep(0.0f, 0.6f, b.presence(a));
        if (!inside(p.x, p.z, b.bed + 1) || w < 0.3f) {
          have = false;
          continue;
        }
        // Level across, on the lowest of the bed here.
        float y = FLT_MAX;
        for (float o : {-0.6f, 0.0f, 0.6f}) y = std::min(y, heightAt(p.x + across.x * o * w, p.z + across.z * o * w));
        y += 0.3f;
        if (y < waterY + 0.1f) {  // it has reached a lake
          have = false;
          continue;
        }
        Vector3 l = Vector3Subtract(p, Vector3Scale(across, w)), r = Vector3Add(p, Vector3Scale(across, w));
        l.y = r.y = y;
        if (have) waterSoup_.quad(pl, l, r, pr, B.waterTop);
        pl = l, pr = r, have = true;
      }
    }
  }
}

void Terrain::upload() {
  UploadQueue q;
  queueUpload(q);
  q.run(0);
}

void Terrain::queueUpload(UploadQueue& q) {
  soup_.queueUpload(tiles, q);
  skirt_.queueUpload(skirt, q);
  waterSoup_.queueUpload(water, q);
}

size_t Terrain::vertexCount() const { return soup_.vertexCount() + skirt_.vertexCount() + waterSoup_.pos.size(); }
size_t Terrain::skirtVertexCount() const { return skirt_.vertexCount(); }

void Terrain::unload() {
  unloadTiles(tiles);
  unloadTiles(skirt);
  UnloadMesh(water);
  water = Mesh{};
}

float Terrain::sample(const std::vector<float>& v, float x, float z) const {
  float fx = std::clamp((x - minX) / cell_, 0.0f, float(nx_ - 1) - 0.001f);
  float fz = std::clamp((z - minZ) / cell_, 0.0f, float(nz_ - 1) - 0.001f);
  int ix = int(fx), iz = int(fz);
  float tx = fx - ix, tz = fz - iz;
  auto at = [&](int a, int b) { return v[size_t(b) * size_t(nx_) + size_t(a)]; };
  float a = at(ix, iz) + (at(ix + 1, iz) - at(ix, iz)) * tx;
  float b = at(ix, iz + 1) + (at(ix + 1, iz + 1) - at(ix, iz + 1)) * tx;
  return a + (b - a) * tz;
}

float Terrain::heightAt(float x, float z) const { return sample(h_, x, z); }
float Terrain::crossFall(float s) const {
  if (fall_.empty()) return 0;
  float f = std::clamp(s + lead_, 0.0f, float(fall_.size() - 1));
  size_t i = std::min(size_t(f), fall_.size() - 2);
  return fall_[i] + (fall_[i + 1] - fall_[i]) * (f - float(i));
}
float Terrain::roadDistAt(float x, float z) const { return sample(d_, x, z); }
float Terrain::gullyAt(float x, float z) const { return sample(g_, x, z); }
float Terrain::roadSAt(float x, float z) const {
  // The nearest grid point's: it jumps between bits of road, so no blending.
  int ix = std::clamp(int(std::lround((x - minX) / cell_)), 0, nx_ - 1);
  int iz = std::clamp(int(std::lround((z - minZ) / cell_)), 0, nz_ - 1);
  return s_[size_t(iz) * size_t(nx_) + size_t(ix)];
}

Vector3 Terrain::normalAt(float x, float z) const {
  float e = cell_;
  float hx = heightAt(x + e, z) - heightAt(x - e, z), hz = heightAt(x, z + e) - heightAt(x, z - e);
  return Vector3Normalize({-hx, 2 * e, -hz});
}

bool Terrain::inside(float x, float z, float margin) const {
  return x > minX + margin && x < maxX - margin && z > minZ + margin && z < maxZ - margin;
}
