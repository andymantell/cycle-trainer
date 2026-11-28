#include "scenery.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <string>

#include "noise.h"
#include "raymath.h"

namespace {

// How far from the road's edge the full models reach, in metres. The
// riding camera's sharp band is about 30 m deep around the rider.
const float kFullDetail = 35;

Color hex(unsigned v) { return {(unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v, 255}; }

// Model transform: scale, turn about Y, then place.
Matrix place(Vector3 p, float yaw, float scale = 1) {
  return MatrixMultiply(MatrixMultiply(MatrixScale(scale, scale, scale), MatrixRotateY(yaw)), MatrixTranslate(p.x, p.y, p.z));
}
// The yaw that turns a model's +Z towards dir.
float faceYaw(Vector3 dir) { return std::atan2(dir.x, dir.z); }
// The yaw that turns a model's +X along dir.
float alongYaw(Vector3 dir) { return std::atan2(-dir.z, dir.x); }

void roadSurface(const Road& road, const Terrain& t, TiledSoup& out) {
  const float hw = road.width / 2;
  const Color asphalt = hex(0x55585e), paint = hex(0xf3f1ea);
  auto lift = [](Vector3 p, float y) { return Vector3{p.x, p.y + y, p.z}; };
  for (size_t i = 0; i + 2 < road.pts.size(); i += 2) {
    const RoadPoint &a = road.pts[i], &b = road.pts[i + 2];
    if (!t.inside(a.pos.x, a.pos.z, hw + 0.5f) || !t.inside(b.pos.x, b.pos.z, hw + 0.5f)) continue;
    auto edge = [&](const RoadPoint& p, float off, float y) { return lift(Vector3Add(p.pos, Vector3Scale(p.right, off)), y); };
    float var = 0.96f + 0.08f * hash01(int(i), 7, 3);
    Soup& s = out.at(a.pos);
    s.quad(edge(a, -hw, 0.03f), edge(b, -hw, 0.03f), edge(b, hw, 0.03f), edge(a, hw, 0.03f), shade(asphalt, var));
    for (float side : {-1.0f, 1.0f}) {
      float o0 = side * (hw - 0.25f), o1 = side * (hw - 0.4f);
      s.quad(edge(a, o0, 0.05f), edge(b, o0, 0.05f), edge(b, o1, 0.05f), edge(a, o1, 0.05f), paint);
    }
    if ((i / 2) % 4 == 0)  // dashed centre line: 2 m on, 6 m off
      s.quad(edge(a, -0.08f, 0.05f), edge(b, -0.08f, 0.05f), edge(b, 0.08f, 0.05f), edge(a, 0.08f, 0.05f), paint);
  }
}

}  // namespace

void Scenery::upload() {
  tiles = soup.upload();
  for (int k = 0; k < 2; k++) clouds[k] = part("cloud_" + std::to_string(k)).upload();
  long verts = 0;
  for (auto& t : tiles) verts += t.mesh.vertexCount;
  TraceLog(LOG_INFO, "scenery: %d tiles, %ld vertices", int(tiles.size()), verts);
}

void Scenery::unload() {
  for (auto& t : tiles) UnloadMesh(t.mesh);
  tiles.clear();
  for (auto& m : clouds) UnloadMesh(m), m = Mesh{};
}

Scenery buildScenery(const Course& c, const Road& road, const Terrain& t) {
  Scenery out;
  TiledSoup& soup = out.soup;
  const uint32_t seed = c.seed + 101;
  const float hw = road.width / 2;
  std::mt19937 rng(seed);
  std::uniform_real_distribution<float> u(0, 1);

  roadSurface(road, t, soup);

  auto ground = [&](float x, float z) { return Vector3{x, t.heightAt(x, z), z}; };
  auto clear = [&](float x, float z, float m) { return t.roadDistAt(x, z) > hw + m; };
  auto dry = [&](Vector3 p) { return p.y > t.waterY + 0.6f; };
  auto put = [&](const std::string& name, Matrix m, Vector3 p, float tint = 1, bool sway = false) {
    soup.at(p).append(part(name), m, tint, sway);
  };

  // Plants and rocks near the road, where the camera rides, are the full
  // models; further off, the same shapes in a few triangles each.
  auto lod = [&](float x, float z) { return t.roadDistAt(x, z) < hw + kFullDetail ? "" : "_far"; };

  // Trees: forests in patches, thinning out to nothing at the tree line.
  for (float z = t.minZ; z < t.maxZ; z += 5.5f)
    for (float x = t.minX; x < t.maxX; x += 5.5f) {
      int ix = int(std::lround(x)), iz = int(std::lround(z));
      float px = x + (hash01(ix, iz, seed) - 0.5f) * 5, pz = z + (hash01(ix, iz, seed + 1) - 0.5f) * 5;
      if (!t.inside(px, pz, 2.5f) || !clear(px, pz, 3.5f)) continue;
      Vector3 p = ground(px, pz);
      if (!dry(p) || t.normalAt(px, pz).y < 0.6f) continue;
      float forest = smoothstep(-0.15f, 0.2f, fbm(px * 0.008f, pz * 0.008f, seed + 2, 3));
      float alt = 1.0f - smoothstep(t.treeLine - 25, t.treeLine, p.y);
      if (hash01(ix, iz, seed + 3) > (forest * 0.85f + 0.02f) * alt) continue;
      float r = hash01(ix, iz, seed + 4), sc = 0.75f + 0.6f * hash01(ix, iz, seed + 5);
      bool lowland = p.y < t.treeLine - 140 || p.y < t.waterY + 40;
      std::string kind = lowland && r < 0.35f ? "tree_" + std::to_string(int(r * 10) % 3) : "pine_" + std::to_string(int(r * 97) % 3);
      if (p.y > t.treeLine - 30) sc *= 0.75f;  // stunted high up
      put(kind + lod(px, pz), place({p.x, p.y - 0.15f, p.z}, r * 6.283f, sc), p, 0.92f + 0.16f * r, true);
    }

  // Rocks on steep ground and above the trees.
  for (float z = t.minZ; z < t.maxZ; z += 8)
    for (float x = t.minX; x < t.maxX; x += 8) {
      int ix = int(x), iz = int(z);
      float px = x + (hash01(ix, iz, seed + 6) - 0.5f) * 7, pz = z + (hash01(ix, iz, seed + 7) - 0.5f) * 7;
      if (!t.inside(px, pz, 3) || !clear(px, pz, 2.5f)) continue;
      Vector3 n = t.normalAt(px, pz), p = ground(px, pz);
      float chance = 0.04f + (1 - n.y) * 1.2f + smoothstep(t.treeLine - 20, t.treeLine + 30, p.y) * 0.3f;
      if (hash01(ix, iz, seed + 8) > chance) continue;
      float r = hash01(ix, iz, seed + 9);
      put("rock_" + std::to_string(int(r * 31) % 3) + lod(px, pz), place({p.x, p.y - 0.2f, p.z}, r * 6.283f, 0.5f + 1.8f * r * r), p);
    }

  // Flowers on the verges, a bush now and then.
  for (float z = t.minZ; z < t.maxZ; z += 4)
    for (float x = t.minX; x < t.maxX; x += 4) {
      int ix = int(x), iz = int(z);
      float px = x + (hash01(ix, iz, seed + 10) - 0.5f) * 3.5f, pz = z + (hash01(ix, iz, seed + 11) - 0.5f) * 3.5f;
      if (!t.inside(px, pz, 2) || !clear(px, pz, 1.8f)) continue;
      Vector3 p = ground(px, pz);
      if (!dry(p) || t.normalAt(px, pz).y < 0.8f || p.y > t.treeLine + 15) continue;
      float verge = 1 - smoothstep(hw + 2, hw + 25, t.roadDistAt(px, pz));
      float r = hash01(ix, iz, seed + 12);
      if (r < 0.006f + 0.13f * verge)
        put("flowers_" + std::to_string(int(r * 1000) % 2) + lod(px, pz), place(p, r * 40, 1.2f), p);
      else if (r > 0.965f)
        put("bush_" + std::to_string(int(r * 1000) % 2) + lod(px, pz), place(p, r * 40, 0.8f + r), p, 1, true);
    }

  // Hamlets by the road: a chalet or three on level ground, cows nearby.
  for (float s = 250 + 400 * u(rng); s < c.length - 100; s += 900 + 900 * u(rng)) {
    RoadPoint rp = road.at(s);
    float side = u(rng) < 0.5f ? -1.0f : 1.0f;
    int houses = 1 + int(u(rng) * 3);
    for (int k = 0; k < houses; k++) {
      Vector3 q = Vector3Add(rp.pos, Vector3Add(Vector3Scale(rp.right, side * (hw + 12 + 8 * u(rng))),
                                                Vector3Scale(rp.forward, (k - houses / 2.0f) * 14)));
      if (!t.inside(q.x, q.z, 8) || !clear(q.x, q.z, 8) || t.normalAt(q.x, q.z).y < 0.82f) continue;
      float y = 1e9f;
      for (float dx : {-3.5f, 3.5f})
        for (float dz : {-3.0f, 3.0f}) y = std::min(y, t.heightAt(q.x + dx, q.z + dz));
      if (y < t.waterY + 1 || y > t.treeLine) continue;
      put("chalet", place({q.x, y - 0.2f, q.z}, faceYaw(Vector3Scale(rp.right, -side)) + (u(rng) - 0.5f) * 0.3f), q);
    }
    for (int k = 0; k < 5; k++) {
      Vector3 q = Vector3Add(rp.pos, Vector3Add(Vector3Scale(rp.right, -side * (hw + 12 + 30 * u(rng))),
                                                Vector3Scale(rp.forward, (u(rng) - 0.5f) * 60)));
      if (!t.inside(q.x, q.z, 3) || !clear(q.x, q.z, 4) || t.normalAt(q.x, q.z).y < 0.85f) continue;
      Vector3 p = ground(q.x, q.z);
      if (dry(p) && p.y < t.treeLine - 20) put("cow", place(p, u(rng) * 6.283f, 1.2f), p);
    }
  }

  // Gantries: red where an effort starts, blue where it ends.
  {
    float a = 0;
    bool prevEffort = false;
    for (auto& seg : c.segments) {
      bool atSummit = c.isClimb() && std::fabs(a - c.summitAt()) < 80;  // the arch is there
      if (seg.effort != prevEffort && a > 5 && !atSummit) {
        RoadPoint rp = road.at(a);
        put(seg.effort ? "gantry_red" : "gantry_blue", place(rp.pos, faceYaw(rp.right)), rp.pos);
      }
      prevEffort = seg.effort;
      a += seg.length;
    }
  }

  // Armco round the outside of every hairpin.
  for (size_t i = 0; i < road.pts.size(); i += 4) {
    const RoadPoint& rp = road.pts[i];
    if (rp.hairpin < 0.55f || rp.outside == 0) continue;
    Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, float(rp.outside) * (hw + 0.7f)));
    if (!t.inside(p.x, p.z, 2)) continue;
    p.y = rp.pos.y - 0.05f;
    put("barrier", place(p, alongYaw(rp.forward)), p);
  }

  // A climb gets its kilometre stones, fans, camper vans, marmots and arch.
  if (c.isClimb()) {
    const float top = c.summitAt();
    for (int k = 1; k <= 9; k++) {
      float s = top - 1000.0f * k;
      if (s < 5) break;
      RoadPoint rp = road.at(s);
      Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, hw + 0.9f));
      p.y = std::min(t.heightAt(p.x, p.z), rp.pos.y);
      put("marker_" + std::to_string(k), place(p, faceYaw(Vector3Negate(rp.right)) + 0.5f, 1.3f), p);
    }
    for (float s = std::max(5.0f, top - 450); s < top - 4; s += 1.1f) {
      float near = smoothstep(top - 450, top - 40, s);
      for (int side = -1; side <= 1; side += 2) {
        if (u(rng) > 0.15f + 0.75f * near) continue;
        RoadPoint rp = road.at(s);
        if (rp.hairpin > 0.3f && side == rp.outside) continue;
        float off = hw + 0.9f + u(rng) * (1.2f + 2.5f * near);
        Vector3 p = Vector3Add(Vector3Add(rp.pos, Vector3Scale(rp.right, side * off)), Vector3Scale(rp.forward, (u(rng) - 0.5f) * 0.8f));
        p.y = t.heightAt(p.x, p.z);
        // Each kind as often as the others, but for the one holding a sign up.
        static const int kFans[] = {0, 1, 2, 4, 5, 0, 1, 2, 4, 5, 0, 1, 2, 4, 5, 3};
        put("fan_" + std::to_string(kFans[int(u(rng) * 16) % 16]),
            place(p, alongYaw(Vector3Scale(rp.right, float(-side))) + (u(rng) - 0.5f) * 0.8f, 0.95f + 0.12f * u(rng)), p);
      }
    }
    for (float s : {top - 900, top - 620, top - 300}) {
      if (s < 20) continue;
      RoadPoint rp = road.at(s);
      float side = u(rng) < 0.5f ? -1.0f : 1.0f;
      Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, side * (hw + 6.5f)));
      if (!clear(p.x, p.z, 4) || t.normalAt(p.x, p.z).y < 0.8f) continue;
      p.y = std::min(t.heightAt(p.x - 2, p.z), t.heightAt(p.x + 2, p.z)) - 0.1f;
      put("camper", place(p, alongYaw(rp.forward) + (side > 0 ? PI : 0)), p);
    }
    for (int g = 0; g < 3; g++) {
      RoadPoint rp = road.at(top * (0.55f + 0.4f * u(rng)));
      float side = u(rng) < 0.5f ? -1.0f : 1.0f;
      for (int k = 0; k < 4; k++) {
        Vector3 q = Vector3Add(rp.pos, Vector3Add(Vector3Scale(rp.right, side * (hw + 2.5f + 6 * u(rng))),
                                                  Vector3Scale(rp.forward, (u(rng) - 0.5f) * 20)));
        if (!clear(q.x, q.z, 1.5f)) continue;
        Vector3 p = ground(q.x, q.z);
        put("rock_" + std::to_string(k % 3), place({p.x, p.y - 0.25f, p.z}, u(rng) * 6, 0.55f), p);
        p.y += 0.2f;
        put("marmot", place(p, faceYaw(Vector3Scale(rp.right, -side)) + (u(rng) - 0.5f), 2.2f), p);
      }
    }
    RoadPoint rp = road.at(top - 3);
    put("summit_arch", place(rp.pos, faceYaw(rp.right)), rp.pos);
  }

  // Clouds drifting across the block.
  for (int k = 0; k < 16; k++) {
    Scenery::Cloud cl;
    cl.kind = k % 2;
    float lo = t.waterY + 60, hi = std::max(t.peakY + 30, lo + 80);
    cl.pos = {t.minX + (t.maxX - t.minX) * u(rng), lo + (hi - lo) * u(rng), t.minZ + (t.maxZ - t.minZ) * u(rng)};
    cl.scale = 1.6f + 2.2f * u(rng);
    cl.yaw = u(rng) * 6.283f;
    cl.speed = 0.6f + 0.8f * u(rng);
    out.cloudList.push_back(cl);
  }
  (void)hex;
  return out;
}
