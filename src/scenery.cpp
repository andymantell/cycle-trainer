#include "scenery.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <string>

#include "noise.h"
#include "raymath.h"

namespace {

Color hex(unsigned v) { return {(unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v, 255}; }

// Model transform: scale, turn about Y, then place.
Matrix place(Vector3 p, float yaw, float scale = 1) {
  return MatrixMultiply(MatrixMultiply(MatrixScale(scale, scale, scale), MatrixRotateY(yaw)), MatrixTranslate(p.x, p.y, p.z));
}

// The yaw that turns a model's +Z towards dir.
float faceYaw(Vector3 dir) { return std::atan2(dir.x, dir.z); }
// The yaw that turns a model's +X along dir.
float alongYaw(Vector3 dir) { return std::atan2(-dir.z, dir.x); }

struct Parts {
  std::map<std::string, Soup> s;
  const Soup& operator[](const std::string& n) {
    auto it = s.find(n);
    if (it == s.end()) it = s.emplace(n, loadPart(n)).first;
    return it->second;
  }
};

void roadSurface(const Road& road, TiledSoup& out) {
  const float hw = road.width / 2;
  const Color asphalt = hex(0x55585e), paint = hex(0xf3f1ea), paintYellow = hex(0xf0c64a);
  auto lift = [](Vector3 p, float y) { return Vector3{p.x, p.y + y, p.z}; };
  for (size_t i = 0; i + 2 < road.pts.size(); i += 2) {
    const RoadPoint &a = road.pts[i], &b = road.pts[i + 2];
    auto edge = [&](const RoadPoint& p, float off, float y) { return lift(Vector3Add(p.pos, Vector3Scale(p.right, off)), y); };
    float var = 0.96f + 0.08f * hash01(int(i), 7, 3);
    Soup& s = out.at(a.pos);
    s.quad(edge(a, -hw, 0.03f), edge(b, -hw, 0.03f), edge(b, hw, 0.03f), edge(a, hw, 0.03f), shade(asphalt, var));
    // Edge lines.
    for (float side : {-1.0f, 1.0f}) {
      float o0 = side * (hw - 0.25f), o1 = side * (hw - 0.4f);
      s.quad(edge(a, o0, 0.05f), edge(b, o0, 0.05f), edge(b, o1, 0.05f), edge(a, o1, 0.05f), paint);
    }
    // Dashed centre line: 3 m on, 6 m off.
    if ((i / 3) % 3 == 0 || (i / 3) % 3 == 1) {
      if ((i % 9) < 3)
        s.quad(edge(a, -0.08f, 0.05f), edge(b, -0.08f, 0.05f), edge(b, 0.08f, 0.05f), edge(a, 0.08f, 0.05f), paint);
    }
  }
  // Fans paint names on the big climbs: a few yellow stripes on the steep bits.
  for (size_t i = 200; i + 12 < road.pts.size(); i += 377) {
    for (int k = 0; k < 3; k++) {
      const RoadPoint& a = road.pts[i + size_t(k) * 4];
      const RoadPoint& b = road.pts[i + size_t(k) * 4 + 2];
      auto edge = [&](const RoadPoint& p, float off) { return lift(Vector3Add(p.pos, Vector3Scale(p.right, off)), 0.055f); };
      out.at(a.pos).quad(edge(a, -1.6f), edge(b, -1.6f), edge(b, 1.6f), edge(a, 1.6f), paintYellow);
    }
  }
}

}  // namespace

Scenery buildScenery(const Course& c, const Road& road, const Terrain& t) {
  Scenery out;
  Parts parts;
  TiledSoup soup(64);
  const uint32_t seed = c.seed + 101;
  const float hw = road.width / 2, gain = c.gain(), treeLine = gain + 12;

  roadSurface(road, soup);

  auto ground = [&](float x, float z) { return Vector3{x, t.heightAt(x, z), z}; };
  auto clearOfRoad = [&](float x, float z, float m) { return t.roadDistAt(x, z) > hw + m; };

  // Trees: forests in patches, thinning out to nothing at the tree line.
  for (float z = t.minZ; z < t.maxZ; z += 5.5f)
    for (float x = t.minX; x < t.maxX; x += 5.5f) {
      int ix = int(std::lround(x)), iz = int(std::lround(z));
      float px = x + (hash01(ix, iz, seed) - 0.5f) * 5, pz = z + (hash01(ix, iz, seed + 1) - 0.5f) * 5;
      if (!t.inside(px, pz, 2.5f) || !clearOfRoad(px, pz, 3.5f)) continue;
      Vector3 p = ground(px, pz);
      Vector3 n = t.normalAt(px, pz);
      if (n.y < 0.6f) continue;
      float forest = smoothstep(-0.05f, 0.3f, fbm(px * 0.011f, pz * 0.011f, seed + 2, 3));
      float alt = 1.0f - smoothstep(treeLine - 25, treeLine, p.y);
      float chance = (forest * 0.8f + 0.03f) * alt;
      if (hash01(ix, iz, seed + 3) > chance) continue;
      float r = hash01(ix, iz, seed + 4), sc = 0.75f + 0.6f * hash01(ix, iz, seed + 5);
      bool lowland = p.y < gain * 0.3f;
      std::string kind = lowland && r < 0.3f ? "tree_" + std::to_string(int(r * 10) % 3)
                                              : "pine_" + std::to_string(int(r * 97) % 3);
      if (!lowland && p.y > treeLine - 30) sc *= 0.75f;  // stunted high up
      soup.at(p).append(parts[kind], place({p.x, p.y - 0.15f, p.z}, r * 6.283f, sc), 0.92f + 0.16f * r);
    }

  // Rocks: on steep ground and above the trees.
  for (float z = t.minZ; z < t.maxZ; z += 8)
    for (float x = t.minX; x < t.maxX; x += 8) {
      int ix = int(x), iz = int(z);
      float px = x + (hash01(ix, iz, seed + 6) - 0.5f) * 7, pz = z + (hash01(ix, iz, seed + 7) - 0.5f) * 7;
      if (!t.inside(px, pz, 3) || !clearOfRoad(px, pz, 2.5f)) continue;
      Vector3 n = t.normalAt(px, pz);
      Vector3 p = ground(px, pz);
      float chance = 0.04f + (1 - n.y) * 1.2f + smoothstep(treeLine - 20, treeLine + 30, p.y) * 0.3f;
      if (hash01(ix, iz, seed + 8) > chance) continue;
      float r = hash01(ix, iz, seed + 9);
      soup.at(p).append(parts["rock_" + std::to_string(int(r * 31) % 3)],
                        place({p.x, p.y - 0.2f, p.z}, r * 6.283f, 0.5f + 1.8f * r * r));
    }

  // Bushes and flowers on the verges and in the meadows.
  for (float z = t.minZ; z < t.maxZ; z += 4)
    for (float x = t.minX; x < t.maxX; x += 4) {
      int ix = int(x), iz = int(z);
      float px = x + (hash01(ix, iz, seed + 10) - 0.5f) * 3.5f, pz = z + (hash01(ix, iz, seed + 11) - 0.5f) * 3.5f;
      if (!t.inside(px, pz, 2) || !clearOfRoad(px, pz, 1.8f)) continue;
      Vector3 p = ground(px, pz);
      if (t.normalAt(px, pz).y < 0.8f || p.y > treeLine + 15) continue;
      float verge = 1 - smoothstep(hw + 2, hw + 25, t.roadDistAt(px, pz));
      float r = hash01(ix, iz, seed + 12);
      if (r < 0.006f + 0.13f * verge)
        soup.at(p).append(parts["flowers_" + std::to_string(int(r * 1000) % 2)], place(p, r * 40, 1.2f));
      else if (r > 0.965f)
        soup.at(p).append(parts["bush_" + std::to_string(int(r * 1000) % 2)], place(p, r * 40, 0.8f + r));
    }

  // Kilometre stones counting down to the summit, on the right-hand verge.
  for (int k = 1; k <= 9; k++) {
    float s = c.length - 1000.0f * k;
    if (s < 5) break;
    RoadPoint rp = road.at(s);
    Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, hw + 0.9f));
    p.y = std::min(t.heightAt(p.x, p.z), rp.pos.y);
    soup.at(p).append(parts["marker_" + std::to_string(k)], place(p, faceYaw(Vector3Negate(rp.right)) + 0.5f, 1.3f));
  }

  // Armco round the outside of every hairpin.
  for (size_t i = 0; i < road.pts.size(); i += 4) {
    const RoadPoint& rp = road.pts[i];
    if (rp.hairpin < 0.55f || rp.outside == 0) continue;
    Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, float(rp.outside) * (hw + 0.7f)));
    p.y = rp.pos.y - 0.05f;
    soup.at(p).append(parts["barrier"], place(p, alongYaw(rp.forward)));
  }

  // Fans along the last few hundred metres, thicker towards the top, and
  // camper vans parked where the road is wide enough.
  {
    std::mt19937 fr(seed + 77);
    std::uniform_real_distribution<float> uf(0, 1);
    float L = c.length;
    for (float s = L - 450; s < L - 4; s += 1.1f) {
      float near = smoothstep(L - 450, L - 40, s);
      for (int side = -1; side <= 1; side += 2) {
        if (uf(fr) > 0.15f + 0.75f * near) continue;
        RoadPoint rp = road.at(s);
        if (rp.hairpin > 0.3f && side == rp.outside) continue;  // the barrier's there
        float off = hw + 0.9f + uf(fr) * (1.2f + 2.5f * near);
        Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, side * off));
        p = Vector3Add(p, Vector3Scale(rp.forward, (uf(fr) - 0.5f) * 0.8f));
        p.y = t.heightAt(p.x, p.z);
        Vector3 toRoad = Vector3Scale(rp.right, float(-side));
        int kind = int(uf(fr) * 6) % 6;
        // Their front (+X in the model) faces the road.
        soup.at(p).append(parts["fan_" + std::to_string(kind)],
                          place(p, alongYaw(toRoad) + (uf(fr) - 0.5f) * 0.8f, 0.95f + 0.12f * uf(fr)));
      }
    }
    for (float s : {L - 900.0f, L - 620.0f, L - 300.0f}) {
      RoadPoint rp = road.at(s);
      Vector3 up = rp.right.z > 0 ? rp.right : Vector3Negate(rp.right);
      Vector3 p = Vector3Add(rp.pos, Vector3Scale(up, hw + 6.5f));
      if (!clearOfRoad(p.x, p.z, 4)) continue;
      p.y = std::min(t.heightAt(p.x - 2, p.z), t.heightAt(p.x + 2, p.z)) - 0.1f;
      // Parked along the road, awning (model -Y, world +Z) towards it.
      soup.at(p).append(parts["camper"], place(p, alongYaw(rp.forward) + (Vector3DotProduct(up, rp.right) > 0 ? PI : 0)));
    }
  }

  // The summit arch across the road near the end.
  {
    RoadPoint rp = road.at(c.length - 12);
    soup.at(rp.pos).append(parts["summit_arch"], place(rp.pos, faceYaw(rp.right)));
  }

  // Set pieces from the course file.
  std::mt19937 rng(seed);
  std::uniform_real_distribution<float> u(0, 1);
  for (auto& sp : c.setPieces) {
    RoadPoint rp = road.at(sp.at);
    Vector3 up = rp.right.z > 0 ? rp.right : Vector3Negate(rp.right);  // towards the uphill side
    Vector3 side = Vector3Scale(up, float(sp.side));
    if (sp.kind == "chalet") {
      Vector3 p = Vector3Add(rp.pos, Vector3Scale(side, hw + 11));
      float y = 1e9f;
      for (float dx : {-3.5f, 3.5f})
        for (float dz : {-3.0f, 3.0f}) y = std::min(y, t.heightAt(p.x + dx, p.z + dz));
      p.y = y - 0.2f;
      // Its front faces the road.
      soup.at(p).append(parts["chalet"], place(p, faceYaw(Vector3Negate(side))));
    } else if (sp.kind == "cows") {
      for (int k = 0; k < 6; k++) {
        Vector3 off = Vector3Add(Vector3Scale(side, hw + 14 + 30 * u(rng)), Vector3Scale(rp.forward, (u(rng) - 0.5f) * 60));
        Vector3 q = Vector3Add(rp.pos, off);
        if (!t.inside(q.x, q.z, 3) || !clearOfRoad(q.x, q.z, 4)) continue;
        Vector3 p = ground(q.x, q.z);
        soup.at(p).append(parts["cow"], place(p, u(rng) * 6.283f, 1.2f));
      }
    } else if (sp.kind == "marmots") {
      for (int k = 0; k < 4; k++) {
        Vector3 off = Vector3Add(Vector3Scale(side, hw + 2.5f + 6 * u(rng)), Vector3Scale(rp.forward, (u(rng) - 0.5f) * 20));
        Vector3 q = Vector3Add(rp.pos, off);
        if (!clearOfRoad(q.x, q.z, 1.5f)) continue;
        Vector3 p = ground(q.x, q.z);
        soup.at(p).append(parts["rock_" + std::to_string(k % 3)], place({p.x, p.y - 0.25f, p.z}, u(rng) * 6, 0.55f));
        p.y += 0.2f;
        soup.at(p).append(parts["marmot"], place(p, faceYaw(Vector3Negate(side)) + (u(rng) - 0.5f), 2.2f));
      }
    }
  }
  out.tiles = soup.upload();
  {
    long verts = 0;
    for (auto& tl : out.tiles) verts += tl.mesh.vertexCount;
    TraceLog(LOG_INFO, "scenery: %d tiles, %ld vertices", int(out.tiles.size()), verts);
  }

  // Clouds, drifting slowly across the diorama.
  for (int k = 0; k < 2; k++) out.clouds[k] = parts["cloud_" + std::to_string(k)].upload();
  for (int k = 0; k < 16; k++) {
    Scenery::Cloud cl;
    cl.kind = k % 2;
    cl.pos = {t.minX + (t.maxX - t.minX) * u(rng), gain * 0.5f + (t.peakY - gain * 0.5f + 40) * u(rng),
              t.minZ + (t.maxZ - t.minZ) * u(rng)};
    cl.scale = 1.6f + 2.2f * u(rng);
    cl.yaw = u(rng) * 6.283f;
    cl.speed = 0.6f + 0.8f * u(rng);
    out.cloudList.push_back(cl);
  }
  return out;
}
