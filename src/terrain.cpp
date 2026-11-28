#include "terrain.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <functional>
#include <thread>

#include "biome.h"
#include "noise.h"
#include "raymath.h"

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

Terrain::Terrain(const Course& c, const Road& road) {
  const uint32_t seed = c.seed;
  const float halfW = road.width / 2;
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
  const size_t N = size_t(nx_) * size_t(nz_);
  std::vector<float> yr(N);
  d_.assign(N, 0);
  parallelRows(nz_, [&](int z) {
    for (int x = 0; x < nx_; x++) {
      float px = minX + x * cell_, pz = minZ + z * cell_;
      int cx, cz;
      binOf(px, pz, cx, cz);
      float best = FLT_MAX;
      int bi = 0;
      for (int ring = 0; ring < 60; ring++) {
        for (int dz = -ring; dz <= ring; dz++)
          for (int dx = -ring; dx <= ring; dx++) {
            if (std::max(std::abs(dx), std::abs(dz)) != ring) continue;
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
      yr[k] = road.pts[size_t(bi)].pos.y;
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
  h_.resize(N);
  parallelRows(nz_, [&](int z) {
    for (int x = 0; x < nx_; x++) {
      size_t k = size_t(z) * size_t(nx_) + size_t(x);
      float px = minX + x * cell_, pz = minZ + z * cell_;
      float h = base[k];
      float away = smoothstep(halfW + 4, 70, d_[k]);
      // Hills and hollows away from the road, bigger where the land is high.
      float relief = (22 + 0.25f * (yr[k] - ry0)) * B.relief;
      h += fbm(px * 0.0045f, pz * 0.0045f, seed, 4) * relief * away;
      // The road runs in a valley: mountains rise towards the block's edges.
      float ex = std::fabs(px - (minX + maxX) / 2) / ((maxX - minX) / 2);
      float ez = std::fabs(pz - (minZ + maxZ) / 2) / ((maxZ - minZ) / 2);
      float edge = smoothstep(0.45f, 1.0f, std::max(ex, ez)) * smoothstep(60, 220, d_[k]);
      h += edge * edge * (110 + 130 * ridged(px * 0.006f, pz * 0.006f, seed + 17, 4)) * B.mountains;
      h += fbm(px * 0.02f, pz * 0.02f, seed + 3, 3) * (0.8f + 3.5f * away);
      // Some hollows sink below the water line and make lakes.
      float hollow = B.lakes <= 0 ? 0.0f
                                  : smoothstep(0.15f + 0.3f * (1 - B.lakes), 0.55f + 0.3f * (1 - B.lakes),
                                               fbm(px * 0.004f, pz * 0.004f, seed + 13, 2));
      hollow = std::min(hollow, 1.0f);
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
      if (B.sea) {
        // An island: the land slopes down to beaches and the sea at the edges.
        float coast = smoothstep(0.45f, 0.92f, std::max(ex, ez) + 0.12f * fbm(px * 0.01f, pz * 0.01f, seed + 23, 2));
        coast *= smoothstep(halfW + 30, halfW + 130, d_[k]);
        h += (waterY - 12 - h) * coast;
      }
      if (B.terraces) {
        // Red rock: the land steps down in ledges with sheer faces between.
        const float step = 7.5f;
        // (Ledges start above the water line: a dry canyon floor, no lakes.)
        float f = (h - waterY - 1.5f) / step, fl = std::max(0.0f, std::floor(f));
        float stepped = waterY + 1.5f + (fl + smoothstep(0.72f, 1.0f, f - fl)) * step;
        h += (stepped - h) * smoothstep(halfW + 8, halfW + 40, d_[k]);
      }
      // Cut and fill: the ground meets the road edge and blends out.
      float t = smoothstep(halfW + 0.6f, halfW + 11, d_[k]);
      float flat = yr[k] - 0.12f;
      h_[k] = flat + (h - flat) * t;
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
    if (!edge && d_[k] > halfW + 3) {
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
  const Color heather = hex(0x7e5f78), peat = hex(0x7a6248), leaves = hex(0xc0703a);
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
        float dist = roadDistAt(m.x, m.z);
        float patch = fbm(m.x * 0.02f, m.z * 0.02f, seed + 21, 3);
        float fine = hash01(x * 2 + t, z, seed + 31);
        Color col;
        if (dist < halfW + 1.6f) {
          col = mix(gravel, dirt, fine * 0.3f);
        } else if (m.y < waterY + (B.sea ? 2.6f : 0.8f)) {
          col = mix(sand, shade(sand, 0.92f), fine);  // shore, beach and lake bed
        } else if (B.terraces && n.y < 0.75f) {
          // Cliff faces banded in the sandstone's layers.
          col = mix(B.strata[(int(std::floor(m.y / 2.5f)) % 4 + 4) % 4], rockB, 0.25f + 0.2f * fine);
        } else if (gentle ? n.y < 0.42f + 0.08f * patch
                          : (n.y < 0.62f && m.y > ry0 + (ry1 - ry0) * 0.55f && climb) || n.y < 0.5f ||
                                (m.y > rockLine && n.y < 0.8f && patch > -0.1f && !B.terraces)) {
          col = mix(rockA, rockB, fine);
        } else if (m.y > snowLine + patch * 25) {
          col = B.snowy ? mix(snow, grassB, 0.35f + 0.4f * patch + 0.3f * fine) : snow;
        } else {
          float low = smoothstep(ry0 + (ry1 - ry0) * 0.3f + 5, ry0 - 5, m.y);  // lusher low down
          col = mix(grassA, grassB, patch * 0.8f + 0.5f);
          col = mix(col, meadow, low * 0.6f);
          col = mix(col, grassDark, smoothstep(0.85f, 0.65f, n.y));
          if (m.y > rockLine - 15) col = mix(col, turf, 0.35f);
          if (B.fields && n.y > 0.9f && dist > halfW + 5) {
            // A patchwork of fields on a grid turned to the land.
            float fu = m.x * 0.8f + m.z * 0.6f, fv = -m.x * 0.6f + m.z * 0.8f;
            int cu = int(std::floor(fu / 46)), cv = int(std::floor(fv / 34));
            float edgeU = std::fabs(fu / 46 - cu - 0.5f), edgeV = std::fabs(fv / 34 - cv - 0.5f);
            if (hash01(cu, cv, seed + 41) > 0.45f && std::max(edgeU, edgeV) < 0.46f) {
              float pick = hash01(cu, cv, seed + 43);  // mostly wheat, grass and plough; some sunflowers, a little lavender
              int f = pick < 0.3f ? 0 : pick < 0.55f ? 1 : pick < 0.75f ? 2 : pick < 0.88f ? 5 : pick < 0.96f ? 3 : 4;
              col = mix(fieldCols[f], col, 0.15f * fine);
            }
          }
          if (B.heath) {
            float hp = fbm(m.x * 0.03f, m.z * 0.03f, seed + 45, 2);
            col = mix(col, hp > 0 ? heather : peat, smoothstep(0.05f, 0.35f, std::fabs(hp)) * 0.55f);
          }
          if (B.id == BiomeId::Autumn) col = mix(col, leaves, smoothstep(0.1f, 0.45f, patch) * 0.6f);
        }
        col = shade(col, 0.95f + 0.1f * fine);
        soup_.at(m).tri(a, b, cc, col);
      }
    }

  // Diorama sides: layered earth from the surface down to the base, with
  // the water's edge where a lake meets the side.
  const Color topsoil = B.topsoil, *strata = B.strata, waterSide = B.waterSide;
  auto side = [&](Vector3 a, Vector3 b) {
    Soup& s = soup_.at(Vector3Lerp(a, b, 0.5f));
    float top = std::min(a.y, b.y);
    if (top < waterY) waterSoup_.quad({a.x, waterY, a.z}, {b.x, waterY, b.z}, {b.x, top, b.z}, {a.x, top, a.z}, waterSide);
    s.quad(a, b, {b.x, top - 1.5f, b.z}, {a.x, top - 1.5f, a.z}, topsoil);
    float y = top - 1.5f;
    while (y > baseY) {
      float band = std::floor(y / 7.0f);
      float y2 = std::max(baseY, band * 7.0f - 0.01f);
      s.quad({a.x, y, a.z}, {b.x, y, b.z}, {b.x, y2, b.z}, {a.x, y2, a.z}, strata[(int(band) % 4 + 4) % 4]);
      y = y2;
    }
  };
  for (int x = 0; x + 1 < nx_; x++) {
    side(vert(x, 0), vert(x + 1, 0));
    side(vert(x + 1, nz_ - 1), vert(x, nz_ - 1));
  }
  for (int z = 0; z + 1 < nz_; z++) {
    side(vert(0, z + 1), vert(0, z));
    side(vert(nx_ - 1, z), vert(nx_ - 1, z + 1));
  }
  // The water's surface, one sheet across the block: the land hides it
  // everywhere but the hollows.
  waterSoup_.quad({minX, waterY, minZ}, {maxX, waterY, minZ}, {maxX, waterY, maxZ}, {minX, waterY, maxZ}, B.waterTop);
  {
    const Color wood = hex(0x6b4528), woodTop = hex(0x7d5433);
    const float m = 3, hgt = 6;
    Vector3 p0{minX - m, baseY, minZ - m}, p1{maxX + m, baseY, minZ - m}, p2{maxX + m, baseY, maxZ + m},
        p3{minX - m, baseY, maxZ + m};
    Soup& s = soup_.at({minX, 0, minZ});
    s.quad(p0, p1, p2, p3, woodTop);
    auto down = [hgt](Vector3 p) { return Vector3{p.x, p.y - hgt, p.z}; };
    s.quad(p0, p1, down(p1), down(p0), wood);
    s.quad(p1, p2, down(p2), down(p1), shade(wood, 0.9f));
    s.quad(p2, p3, down(p3), down(p2), wood);
    s.quad(p3, p0, down(p0), down(p3), shade(wood, 0.9f));
  }
}

void Terrain::upload() {
  UploadQueue q;
  queueUpload(q);
  q.run(0);
}

void Terrain::queueUpload(UploadQueue& q) {
  soup_.queueUpload(tiles, q);
  waterSoup_.queueUpload(water, q);
}

size_t Terrain::vertexCount() const { return soup_.vertexCount() + waterSoup_.pos.size(); }

void Terrain::unload() {
  for (auto& t : tiles) UnloadMesh(t.mesh);
  tiles.clear();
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
float Terrain::roadDistAt(float x, float z) const { return sample(d_, x, z); }

Vector3 Terrain::normalAt(float x, float z) const {
  float e = cell_;
  float hx = heightAt(x + e, z) - heightAt(x - e, z), hz = heightAt(x, z + e) - heightAt(x, z - e);
  return Vector3Normalize({-hx, 2 * e, -hz});
}

bool Terrain::inside(float x, float z, float margin) const {
  return x > minX + margin && x < maxX - margin && z > minZ + margin && z < maxZ - margin;
}
