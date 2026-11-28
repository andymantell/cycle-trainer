#include "terrain.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

#include "noise.h"
#include "raymath.h"

namespace {

Color hex(unsigned v) { return {(unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v, 255}; }

Color mix(Color a, Color b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  auto m = [t](unsigned char x, unsigned char y) { return (unsigned char)std::lround(x + (y - x) * t); };
  return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), 255};
}

void boxBlur(std::vector<float>& v, int nx, int nz, int r) {
  std::vector<float> tmp(v.size());
  for (int pass = 0; pass < 3; pass++) {
    for (int z = 0; z < nz; z++)
      for (int x = 0; x < nx; x++) {
        float s = 0;
        for (int k = -r; k <= r; k++) s += v[size_t(z * nx + std::clamp(x + k, 0, nx - 1))];
        tmp[size_t(z * nx + x)] = s / float(2 * r + 1);
      }
    for (int z = 0; z < nz; z++)
      for (int x = 0; x < nx; x++) {
        float s = 0;
        for (int k = -r; k <= r; k++) s += tmp[size_t(std::clamp(z + k, 0, nz - 1) * nx + x)];
        v[size_t(z * nx + x)] = s / float(2 * r + 1);
      }
  }
}

}  // namespace

Terrain::Terrain(const Course& c, const Road& road) {
  const uint32_t seed = c.seed;
  const float R = c.legSpacing / 2, halfW = road.width / 2;
  float rx0 = FLT_MAX, rx1 = -FLT_MAX, rz0 = FLT_MAX, rz1 = -FLT_MAX;
  for (auto& p : road.pts) {
    rx0 = std::min(rx0, p.pos.x);
    rx1 = std::max(rx1, p.pos.x);
    rz0 = std::min(rz0, p.pos.z);
    rz1 = std::max(rz1, p.pos.z);
  }
  minX = rx0 - 130;
  maxX = rx1 + 130;
  minZ = rz0 - 140;
  maxZ = rz1 + 200;
  cell_ = 3.0f;
  nx_ = int((maxX - minX) / cell_) + 1;
  nz_ = int((maxZ - minZ) / cell_) + 1;
  maxX = minX + (nx_ - 1) * cell_;
  maxZ = minZ + (nz_ - 1) * cell_;

  // Nearest road point for every grid vertex: a coarse pass every 4 m,
  // then refined round the best one.
  const size_t N = size_t(nx_) * size_t(nz_);
  std::vector<float> yr(N);
  d_.assign(N, 0);
  for (int z = 0; z < nz_; z++)
    for (int x = 0; x < nx_; x++) {
      float px = minX + x * cell_, pz = minZ + z * cell_;
      float best = FLT_MAX;
      size_t bi = 0;
      for (size_t i = 0; i < road.pts.size(); i += 4) {
        float dx = road.pts[i].pos.x - px, dz = road.pts[i].pos.z - pz;
        float dd = dx * dx + dz * dz;
        if (dd < best) best = dd, bi = i;
      }
      size_t lo = bi > 4 ? bi - 4 : 0, hi = std::min(bi + 4, road.pts.size() - 1);
      for (size_t i = lo; i <= hi; i++) {
        float dx = road.pts[i].pos.x - px, dz = road.pts[i].pos.z - pz;
        float dd = dx * dx + dz * dz;
        if (dd < best) best = dd, bi = i;
      }
      size_t k = size_t(z) * size_t(nx_) + size_t(x);
      d_[k] = std::sqrt(best);
      yr[k] = road.pts[bi].pos.y;
    }

  // The mountain's broad shape: the road's height smeared out, so the
  // face between two legs slopes evenly from one to the next.
  std::vector<float> base = yr;
  boxBlur(base, nx_, nz_, 6);

  const float top = rz1 + R * 0.3f, gain = c.gain();
  // Peaks either side of the col and behind it, with ridges down the
  // sides of the valley. Heights are above the summit.
  struct Peak {
    float x, z, h, r;
  };
  const Vector3 summit = road.at(c.length).pos;
  const Peak peaks[] = {
      {summit.x - 200, top + 60, 150, 170}, {summit.x + 210, top + 80, 190, 190}, {summit.x * 0.2f, top + 190, 120, 160},
      {rx0 - 80, (rz0 + rz1) * 0.6f, 70, 150},  {rx1 + 85, (rz0 + rz1) * 0.45f, 80, 150},
      {rx0 - 60, top + 120, 140, 170},          {rx1 + 70, top + 150, 120, 170}};
  const float riverZ = rz0 - 80;
  waterY_ = road.pts.front().pos.y - 10.5f;
  h_.resize(N);
  for (int z = 0; z < nz_; z++)
    for (int x = 0; x < nx_; x++) {
      size_t k = size_t(z) * size_t(nx_) + size_t(x);
      float px = minX + x * cell_, pz = minZ + z * cell_;
      float h = base[k];
      float behind = std::max(0.0f, pz - top);
      float sideEdge = std::max(0.0f, std::fabs(px) - (rx1 + 25));
      float front = std::max(0.0f, rz0 - 20 - pz);
      float crest = ridged(px * 0.008f, pz * 0.008f, seed + 7);
      h += behind * 0.3f + sideEdge * 0.35f;
      // The valley floor in front, with a river winding along it.
      h -= std::min(front, 50.0f) * 0.17f;
      float rz = riverZ + 9 * std::sin(px * 0.017f) + 5 * std::sin(px * 0.041f + 1);
      float bank = 1 - smoothstep(5, 13, std::fabs(pz - rz));
      h -= bank * 3.2f;
      // Rough ground away from the road, smooth meadow near it.
      float rough = smoothstep(halfW + 4, 45, d_[k]) * (1 - bank);
      float amp = 0.6f + 4.5f * rough + 0.05f * (behind + sideEdge);
      h += fbm(px * 0.018f, pz * 0.018f, seed) * amp;
      h += fbm(px * 0.07f, pz * 0.07f, seed + 3, 2) * 0.5f * rough;
      // Mountains, kept off the road.
      float away = smoothstep(25, 90, d_[k]);
      float mtn = h;
      for (const Peak& pk : peaks) {
        float dd = std::sqrt((px - pk.x) * (px - pk.x) + (pz - pk.z) * (pz - pk.z));
        float v = std::max(0.0f, 1 - dd / pk.r);
        if (v <= 0) continue;
        // Heights are above the road at the peak's distance up the face.
        float face = std::clamp((pk.z - rz0) / std::max(1.0f, rz1 - rz0), 0.0f, 1.0f) * gain;
        float tip = face + pk.h * (0.8f + 0.4f * crest);
        float shape = std::pow(v, 1.5f) * (3 - 2 * v);  // concave flanks, a sharper top
        mtn = std::max(mtn, h + (tip - h) * std::min(1.0f, shape));
      }
      float rise = mtn - h;
      mtn += ridged(px * 0.03f, pz * 0.03f, seed + 9, 3) * std::min(rise, 40.0f) * 0.35f;
      h = h + (mtn - h) * away;
      // Cut and fill: the ground meets the road edge and blends out.
      float t = smoothstep(halfW + 0.6f, halfW + 11, d_[k]);
      float flat = yr[k] - 0.12f;
      h_[k] = flat + (h - flat) * t;
    }

  peakY = -FLT_MAX;
  float lowY = FLT_MAX;
  for (float v : h_) peakY = std::max(peakY, v), lowY = std::min(lowY, v);
  baseY = lowY - 28;

  // Low-poly mesh: each grid vertex nudged sideways a little so the
  // triangles are irregular, every triangle with its own colour.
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

  const Color grassA = hex(0x8dbb5a), grassB = hex(0x6c9f4b), grassDark = hex(0x557f43), meadow = hex(0xa9c766),
              rockA = hex(0x9a958c), rockB = hex(0x857f77), snow = hex(0xf2f5f7), gravel = hex(0xc9b48f),
              dirt = hex(0x8c6c4a);
  const float snowLine = gain + 45, rockLine = gain + 10;
  TiledSoup soup(64);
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
        } else if ((n.y < 0.62f && m.y > gain * 0.55f) || n.y < 0.42f || (m.y > rockLine && n.y < 0.8f && patch > -0.1f)) {
          col = mix(rockA, rockB, fine);
        } else if (m.y > snowLine + patch * 25) {
          col = snow;
        } else {
          float low = smoothstep(gain * 0.25f, -10, m.y);  // lusher, yellower meadow low down
          col = mix(grassA, grassB, patch * 0.8f + 0.5f);
          col = mix(col, meadow, low * 0.6f);
          col = mix(col, grassDark, smoothstep(0.85f, 0.65f, n.y));
          if (m.y > rockLine - 15) col = mix(col, hex(0x8fa860), 0.35f);  // alpine turf
        }
        col = shade(col, 0.95f + 0.1f * fine);
        soup.at(m).tri(a, b, cc, col);
      }
    }

  // Diorama sides: layered earth from the surface down to the base, then
  // a wooden plinth under the whole block.
  const Color topsoil = hex(0x5c4331), strata[4] = {hex(0xb08a63), hex(0x96714f), hex(0xc4a27a), hex(0x8a6a50)};
  auto side = [&](Vector3 a, Vector3 b, Vector3 outward) {
    Soup& s = soup.at(Vector3Lerp(a, b, 0.5f));
    float top = std::min(a.y, b.y);
    s.quad(a, b, {b.x, top - 1.5f, b.z}, {a.x, top - 1.5f, a.z}, topsoil);
    float y = top - 1.5f;
    while (y > baseY) {
      float band = std::floor(y / 7.0f);
      float y2 = std::max(baseY, band * 7.0f - 0.01f);
      Color col = strata[(int(band) % 4 + 4) % 4];
      s.quad({a.x, y, a.z}, {b.x, y, b.z}, {b.x, y2, b.z}, {a.x, y2, a.z}, col);
      y = y2;
    }
    (void)outward;
  };
  for (int x = 0; x + 1 < nx_; x++) {
    side(vert(x, 0), vert(x + 1, 0), {0, 0, -1});
    side(vert(x + 1, nz_ - 1), vert(x, nz_ - 1), {0, 0, 1});
  }
  for (int z = 0; z + 1 < nz_; z++) {
    side(vert(0, z + 1), vert(0, z), {-1, 0, 0});
    side(vert(nx_ - 1, z), vert(nx_ - 1, z + 1), {1, 0, 0});
  }
  // The river: a strip of water along the valley, and its face on the block's sides.
  {
    const Color water = hex(0x5fb0d8), waterDeep = hex(0x4a98c4);
    for (float x = minX; x < maxX - 0.1f; x += 6) {
      float x2 = std::min(maxX, x + 6);
      auto rzAt = [&](float px) { return riverZ + 9 * std::sin(px * 0.017f) + 5 * std::sin(px * 0.041f + 1); };
      float a = rzAt(x), b = rzAt(x2);
      Soup& s = soup.at({x, 0, a});
      s.quad({x, waterY_, a - 7}, {x2, waterY_, b - 7}, {x2, waterY_, b + 7}, {x, waterY_, a + 7},
             shade(water, 0.97f + 0.06f * hash01(int(x), 1, seed)));
      s.quad({x, waterY_ + 0.01f, a - 1.5f}, {x2, waterY_ + 0.01f, b - 1.5f}, {x2, waterY_ + 0.01f, b + 1.5f},
             {x, waterY_ + 0.01f, a + 1.5f}, waterDeep);
    }
  }
  {
    const Color wood = hex(0x6b4528), woodTop = hex(0x7d5433);
    const float m = 3, h = 6;
    Vector3 p0{minX - m, baseY, minZ - m}, p1{maxX + m, baseY, minZ - m}, p2{maxX + m, baseY, maxZ + m},
        p3{minX - m, baseY, maxZ + m};
    Soup& s = soup.at({0, 0, 0});
    s.quad(p0, p1, p2, p3, woodTop);
    auto down = [h](Vector3 p) { return Vector3{p.x, p.y - h, p.z}; };
    s.quad(p0, p1, down(p1), down(p0), wood);
    s.quad(p1, p2, down(p2), down(p1), shade(wood, 0.9f));
    s.quad(p2, p3, down(p3), down(p2), wood);
    s.quad(p3, p0, down(p0), down(p3), shade(wood, 0.9f));
  }
  tiles = soup.upload();
  {
    long verts = 0;
    for (auto& tl : tiles) verts += tl.mesh.vertexCount;
    TraceLog(LOG_INFO, "terrain: %d tiles, %ld vertices", int(tiles.size()), verts);
  }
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
