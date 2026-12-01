#include "scenery.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <random>
#include <set>
#include <string>

#include "biome.h"
#include "noise.h"
#include "obstacle.h"
#include "raymath.h"
#include "shapes.h"

namespace {

// How far from the road's edge the full models reach, in metres. The
// riding camera's sharp band is about 30 m deep around the rider.
const float kFullDetail = 35;

Color hex(unsigned v) { return {(unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v, 255}; }
Color mix3(Color a, Color b, float t) {
  auto m = [t](unsigned char x, unsigned char y) { return (unsigned char)std::lround(x + (y - x) * t); };
  return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), 255};
}

// Model transform: scale, turn about Y, then place.
Matrix place(Vector3 p, float yaw, float scale = 1) {
  return MatrixMultiply(MatrixMultiply(MatrixScale(scale, scale, scale), MatrixRotateY(yaw)), MatrixTranslate(p.x, p.y, p.z));
}
// Put a model in its tile: in full, and as its far stand-in unless it's
// too small to see from where the far layer is drawn. Swaying models are
// the trees and bushes, which get the cheaper foliage stand-in (see
// foliageStandIn in meshes.h).
// Where buildScenery is counting what it places (a stage is built on one thread).
thread_local std::map<std::string, int>* gPlaced = nullptr;

void putModel(TiledSoup& soup, const std::string& name, Matrix m, Vector3 p, float tint = 1, bool sway = false) {
  if (gPlaced) (*gPlaced)[name]++;
  soup.at(p).append(part(name), m, tint, sway);
  float scale = std::sqrt(m.m0 * m.m0 + m.m1 * m.m1 + m.m2 * m.m2);
  // Vines don't sway, but they're plants too: rows of green from far off.
  bool plant = sway || name == "vines" || name.rfind("lavender", 0) == 0;
  if (partSize(name) * scale >= kFarMinSize) soup.farAt(p).append(partFar(name, plant), m, tint, false);
}
// A piece of road or trail surface: the same in both layers.
void putBoth(TiledSoup& soup, Vector3 p, const Soup& piece) {
  soup.at(p).append(piece, MatrixIdentity());
  soup.farAt(p).append(piece, MatrixIdentity());
}

// The yaw that turns a model's +Z towards dir.
float faceYaw(Vector3 dir) { return std::atan2(dir.x, dir.z); }
// The yaw that turns a model's +X along dir.
float alongYaw(Vector3 dir) { return std::atan2(-dir.z, dir.x); }

// How far (x, z) is from the trail's centre line, exactly: the land's own
// figure is read off its grid, which is too coarse within a few metres of
// a line a foot wide.
float trailDist(const Road& road, const Terrain& t, float x, float z) {
  float best = 1e9f;
  const float e = t.cell() * 0.5f;
  const int n = int(road.pts.size());
  for (float dx : {-e, e})
    for (float dz : {-e, e}) {
      int mid = int(std::lround(t.roadSAt(x + dx, z + dz) + road.lead));
      for (int i = std::max(0, mid - 14); i < std::min(n - 1, mid + 14); i++) {
        Vector3 a = road.pts[size_t(i)].pos, b = road.pts[size_t(i) + 1].pos;
        float abx = b.x - a.x, abz = b.z - a.z;
        float f = std::clamp(((x - a.x) * abx + (z - a.z) * abz) / std::max(1e-6f, abx * abx + abz * abz), 0.0f, 1.0f);
        best = std::min(best, std::hypot(x - a.x - abx * f, z - a.z - abz * f));
      }
    }
  return best;
}

// How far out from its foot a model reaches below head height at this
// scale: a broadleaf's trunk, but a pine's lowest boughs.
float girth(const std::string& name, float scale) {
  float r = 0;
  for (const Vector3& v : part(name).pos)
    if (v.y * scale < 2.2f) r = std::max(r, std::hypot(v.x, v.z) * scale);
  return r;
}

// A trail's packed dirt, and the paler line the tyres keep bare.
// (Each biome has its own: biome.h.)
Color trailDirt(const Biome& b) { return b.trailDirt; }
Color trailWorn(const Biome& b) { return b.trailWorn; }

// Singletrack: a line of dirt worn about a foot wide, pale down the
// middle where the tyres run and dark soil at its ragged edges, worn a
// little into the ground, which comes right up to it. It is its own ribbon
// laid on the land (the land's triangles are metres across, far too big to
// draw it): its edges stand a few centimetres proud of the ground
// (Terrain keeps the ground kTrailSink under the centre line) and its
// shoulders dip just under the turf, so it neither floats nor stands up
// like a bank. Across a hillside it leans with the land (Terrain::crossFall).
// The outside of each switchback is banked up into a berm. Over a bridge
// the deck's planks are the trail.
void trailSurface(const Road& road, const Terrain& t, const Biome& b, TiledSoup& out) {
  Color dirt = trailDirt(b), worn = trailWorn(b);
  // The shoulders: soil with the ground's own colour worked in.
  Color turf = mix3(dirt, b.snowy ? b.snow : mix3(b.grassA, b.grassB, 0.5f), b.terraces ? 0.25f : 0.55f);
  // The cross-section at a road point, by offsets to the right of the centre line.
  struct Section {
    Vector3 p[8];  // left foot, left crest (a berm's), soil, worn | worn, soil, right crest, right foot
    float berm;    // how much of a berm (0..1), and on which side
    int outside;
  };
  auto section = [&](size_t k) {
    const RoadPoint& rp = road.pts[k];
    const float fall = t.crossFall(float(k) - road.lead);
    auto at = [&](float off, float y) {
      Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, off));
      p.y += y + fall * off;
      return p;
    };
    float f = float(k);
    // The worn line stays under the wheels, narrowing and widening a little;
    // the soil either side of it comes and goes.
    float mid = 0.03f * noise2(f / 9.0f, 0.5f, 77), w = kTrailLine / 2 + 0.025f * noise2(f / 6.0f, 2.5f, 78);
    float sl = 0.06f + 0.05f * noise2(f / 3.5f, 4.5f, 79), sr = 0.06f + 0.05f * noise2(f / 3.5f, 6.5f, 80);
    Section sec;
    sec.berm = rp.outside != 0 ? rp.hairpin : 0.0f;
    sec.outside = rp.outside;
    float bl = sec.outside < 0 ? sec.berm : 0.0f, br = sec.outside > 0 ? sec.berm : 0.0f;
    const float foot = -kTrailSink - 0.06f;  // just under the turf
    sec.p[0] = at(-(mid + w + sl + 0.2f + 0.95f * bl), foot);
    sec.p[1] = at(-(mid + w + sl + 0.08f + 0.6f * bl), foot + 0.03f + 0.5f * bl);
    sec.p[2] = at(mid - w - sl, 0.01f);
    sec.p[3] = at(mid - w, 0.0f);
    sec.p[4] = at(mid + w, 0.0f);
    sec.p[5] = at(mid + w + sr, 0.01f);
    sec.p[6] = at(mid + w + sr + 0.08f + 0.6f * br, foot + 0.03f + 0.5f * br);
    sec.p[7] = at(mid + w + sr + 0.2f + 0.95f * br, foot);
    return sec;
  };
  for (size_t i = 0; i + 1 < road.pts.size(); i++) {
    const RoadPoint& a = road.pts[i];
    if (!t.inside(a.pos.x, a.pos.z, 2.5f) || !t.inside(road.pts[i + 1].pos.x, road.pts[i + 1].pos.z, 2.5f)) continue;
    if (t.form.bridgeAt(float(i) - road.lead + 0.5f)) continue;
    Section A = section(i), C = section(i + 1);
    float var = 0.9f + 0.18f * hash01(int(i), 9, 5);
    // A berm's face is bare dirt; otherwise the shoulders are turf.
    Color left = mix3(turf, dirt, std::min(1.0f, (A.outside < 0 ? A.berm : 0.0f) * 1.5f));
    Color right = mix3(turf, dirt, std::min(1.0f, (A.outside > 0 ? A.berm : 0.0f) * 1.5f));
    Soup s;
    // (Only a berm has a crest; elsewhere the shoulder is one face down to its foot.)
    bool bl = A.outside < 0 && std::max(A.berm, C.berm) > 0.02f, br = A.outside > 0 && std::max(A.berm, C.berm) > 0.02f;
    if (bl) s.quad(A.p[0], C.p[0], C.p[1], A.p[1], shade(left, var * 0.94f)), s.quad(A.p[1], C.p[1], C.p[2], A.p[2], shade(left, var));
    else s.quad(A.p[0], C.p[0], C.p[2], A.p[2], shade(left, var));
    s.quad(A.p[2], C.p[2], C.p[3], A.p[3], shade(dirt, var));
    s.quad(A.p[3], C.p[3], C.p[4], A.p[4], shade(worn, var));
    s.quad(A.p[4], C.p[4], C.p[5], A.p[5], shade(dirt, var * 0.97f));
    if (br) s.quad(A.p[5], C.p[5], C.p[6], A.p[6], shade(right, var)), s.quad(A.p[6], C.p[6], C.p[7], A.p[7], shade(right, var * 0.94f));
    else s.quad(A.p[5], C.p[5], C.p[7], A.p[7], shade(right, var));
    putBoth(out, a.pos, s);
  }
}

void roadSurface(const Road& road, const Terrain& t, TiledSoup& out) {
  const float hw = road.width / 2;
  const Color asphalt = hex(0x55585e), paint = hex(0xf3f1ea);
  auto lift = [](Vector3 p, float y) { return Vector3{p.x, p.y + y, p.z}; };
  for (size_t i = 0; i + 2 < road.pts.size(); i += 2) {
    const RoadPoint &a = road.pts[i], &b = road.pts[i + 2];
    if (!t.inside(a.pos.x, a.pos.z, hw + 0.5f) || !t.inside(b.pos.x, b.pos.z, hw + 0.5f)) continue;
    auto edge = [&](const RoadPoint& p, float off, float y) { return lift(Vector3Add(p.pos, Vector3Scale(p.right, off)), y); };
    float var = 0.96f + 0.08f * hash01(int(i), 7, 3);
    Soup s;
    s.quad(edge(a, -hw, 0.03f), edge(b, -hw, 0.03f), edge(b, hw, 0.03f), edge(a, hw, 0.03f), shade(asphalt, var));
    for (float side : {-1.0f, 1.0f}) {
      float o0 = side * (hw - 0.25f), o1 = side * (hw - 0.4f);
      s.quad(edge(a, o0, 0.05f), edge(b, o0, 0.05f), edge(b, o1, 0.05f), edge(a, o1, 0.05f), paint);
    }
    if ((i / 2) % 4 == 0)  // dashed centre line: 2 m on, 6 m off
      s.quad(edge(a, -0.08f, 0.05f), edge(b, -0.08f, 0.05f), edge(b, 0.08f, 0.05f), edge(a, 0.08f, 0.05f), paint);
    putBoth(out, a.pos, s);
  }
}


// Where the temples and the pagoda of a cherry blossom valley stand:
// temples on level ground back from the road, the pagoda on a rise. Chosen
// before the trees are planted, so that the trees can keep clear of them.
std::vector<Scenery::Shrine> shrineSites(const Course& c, const Road& road, const Terrain& t, uint32_t seed) {
  std::vector<Scenery::Shrine> out;
  std::mt19937 rng(seed + 1201);
  std::uniform_real_distribution<float> u(0, 1);
  const float hw = road.width / 2;
  int temples = 0;
  for (int k = 0; k < 4000 && temples < 2; k++) {
    float s = 80 + (c.length - 160) * u(rng), side = u(rng) < 0.5f ? -1.0f : 1.0f;
    RoadPoint rp = road.at(s);
    Vector3 q = Vector3Add(rp.pos, Vector3Scale(rp.right, side * (hw + 19 + 9 * u(rng))));
    if (!t.inside(q.x, q.z, 14) || t.roadDistAt(q.x, q.z) < hw + 16 || t.form.bridgeAt(s, 20)) continue;
    if (!out.empty() && Vector3Distance(out[0].pos, {q.x, out[0].pos.y, q.z}) < 200) continue;
    bool level = true;
    float h = t.heightAt(q.x, q.z);
    for (int j = 0; j < 8 && level; j++) {
      float x = q.x + 8 * std::cos(j * 0.785f), z = q.z + 8 * std::sin(j * 0.785f);
      level = std::fabs(t.heightAt(x, z) - h) < 1.2f && t.roadDistAt(x, z) > hw + 8;
    }
    if (!level || h < t.waterY + 1.5f) continue;
    out.push_back({{q.x, h, q.z}, Vector3Scale(rp.right, -side), false});
    if (std::getenv("TRAINER_LAND")) std::printf("  temple by %.0f m, side %+.0f\n", s, side);
    temples++;
  }
  for (int k = 0; k < 4000; k++) {
    float x = t.minX + 25 + (t.maxX - t.minX - 50) * u(rng), z = t.minZ + 25 + (t.maxZ - t.minZ - 50) * u(rng);
    float rd = t.roadDistAt(x, z);
    if (rd < 30 || rd > 150 || t.normalAt(x, z).y < 0.93f) continue;
    // On a rise, if there is one: higher than the land round it.
    float h = t.heightAt(x, z), round = 0;
    for (int j = 0; j < 8; j++) round += t.heightAt(x + 45 * std::cos(j * 0.785f), z + 45 * std::sin(j * 0.785f)) / 8;
    if ((k < 3000 && h < round + 2.5f) || h < t.waterY + 3) continue;
    Vector3 to = Vector3Subtract(road.at(t.roadSAt(x, z)).pos, {x, h, z});
    to.y = 0;
    out.push_back({{x, h, z}, Vector3Normalize(to), true});
    if (std::getenv("TRAINER_LAND")) std::printf("  pagoda by %.0f m, %.0f m off the road\n", t.roadSAt(x, z), rd);
    break;
  }
  return out;
}

// The things that make each biome itself, beyond its trees and houses.
void biomeExtras(const Course& c, const Road& road, const Terrain& t, const Biome& B, TiledSoup& soup, uint32_t seed,
                 std::vector<Vector3>& herds, const std::vector<Scenery::Shrine>& shrines) {
  std::mt19937 rng(seed + 977);
  std::uniform_real_distribution<float> u(0, 1);
  const float hw = road.width / 2;
  auto put = [&](const std::string& name, Matrix m, Vector3 p, bool sway = false) { putModel(soup, name, m, p, 1, sway); };
  auto ground = [&](float x, float z) { return Vector3{x, t.heightAt(x, z), z}; };
  auto clear = [&](float x, float z, float m) { return t.roadDistAt(x, z) > hw + m; };
  auto flat = [&](float x, float z, float ny) { return t.normalAt(x, z).y > ny; };
  // A point beside the road at distance s, `off` metres out on `side`.
  auto beside = [&](float s, float side, float off) {
    RoadPoint rp = road.at(s);
    return Vector3Add(rp.pos, Vector3Scale(rp.right, side * off));
  };
  auto randomPoint = [&](float margin) {
    return Vector3{t.minX + margin + (t.maxX - t.minX - 2 * margin) * u(rng), 0,
                   t.minZ + margin + (t.maxZ - t.minZ - 2 * margin) * u(rng)};
  };

  switch (B.id) {
    case BiomeId::Alpine: break;
    case BiomeId::Autumn: {
      // Fallen logs and toadstool rings in the woods by the road.
      for (float s = 60 + 80 * u(rng); s < c.length; s += 90 + 120 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f;
        Vector3 q = beside(s, side, hw + 4 + 10 * u(rng));
        if (!t.inside(q.x, q.z, 4) || !clear(q.x, q.z, 3) || !flat(q.x, q.z, 0.8f)) continue;
        Vector3 p = ground(q.x, q.z);
        if (p.y < t.waterY + 1) continue;
        put("log", place({p.x, p.y - 0.1f, p.z}, u(rng) * 6.283f, 0.8f + 0.4f * u(rng)), p);
      }
      break;
    }
    case BiomeId::Canyon: {
      // Hoodoos standing on the ledges, and a windpump or two.
      for (int k = 0; k < 400; k++) {
        Vector3 q = randomPoint(6);
        if (!clear(q.x, q.z, 14) || !flat(q.x, q.z, 0.85f)) continue;
        Vector3 p = ground(q.x, q.z);
        if (p.y < t.waterY + 1) continue;
        if (u(rng) > 0.35f) continue;
        put("hoodoo_" + std::to_string(int(u(rng) * 2) % 2), place({p.x, p.y - 0.3f, p.z}, u(rng) * 6.283f, 0.8f + 1.6f * u(rng)), p);
      }
      for (float s = 300 + 400 * u(rng); s < c.length; s += 1400 + 800 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f;
        Vector3 q = beside(s, side, hw + 14);
        if (!t.inside(q.x, q.z, 5) || !clear(q.x, q.z, 8) || !flat(q.x, q.z, 0.85f)) continue;
        Vector3 p = ground(q.x, q.z);
        put("windpump", place({p.x, p.y - 0.1f, p.z}, u(rng) * 6.283f), p);
      }
      break;
    }
    case BiomeId::Winter: {
      // Snowmen by the road, built by whoever lives here.
      for (float s = 150 + 200 * u(rng); s < c.length; s += 350 + 450 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f;
        Vector3 q = beside(s, side, hw + 3 + 4 * u(rng));
        if (!t.inside(q.x, q.z, 3) || !clear(q.x, q.z, 2) || !flat(q.x, q.z, 0.85f)) continue;
        Vector3 p = ground(q.x, q.z);
        put("snowman", place({p.x, p.y - 0.15f, p.z}, faceYaw(Vector3Subtract(road.at(s).pos, p)), 1.1f), p);
      }
      break;
    }
    case BiomeId::Coast: {
      // Boats on the sea, parasols on the beaches, a lighthouse on a headland.
      int boats = 0, parasols = 0;
      bool light = false;
      for (int k = 0; k < 3000 && (boats < 9 || parasols < 24 || !light); k++) {
        Vector3 q = randomPoint(4);
        float h = t.heightAt(q.x, q.z);
        if (h < t.waterY - 4 && boats < 9) {
          // Only where the water's open: no land close by.
          bool open = true;
          for (float a = 0; a < 6.28f && open; a += 1.05f) open = t.heightAt(q.x + 9 * std::cos(a), q.z + 9 * std::sin(a)) < t.waterY - 1;
          if (!open) continue;
          Vector3 p{q.x, t.waterY - 0.15f, q.z};
          put("boat_" + std::to_string(boats % 2), place(p, u(rng) * 6.283f, 1.1f), p);
          boats++;
        } else if (h > t.waterY + 0.4f && h < t.waterY + 2.3f && parasols < 24 && clear(q.x, q.z, 3) && flat(q.x, q.z, 0.9f)) {
          Vector3 p{q.x, h - 0.05f, q.z};
          put("parasol_" + std::to_string(parasols % 2), place(p, u(rng) * 6.283f), p);
          parasols++;
        } else if (!light && h > t.waterY + 5 && h < t.waterY + 30 && clear(q.x, q.z, 20) && flat(q.x, q.z, 0.8f)) {
          // A headland: the sea close by on at least one side.
          bool sea = false;
          for (float a = 0; a < 6.28f && !sea; a += 0.785f) sea = t.heightAt(q.x + 28 * std::cos(a), q.z + 28 * std::sin(a)) < t.waterY - 1;
          if (!sea) continue;
          Vector3 p{q.x, h - 0.3f, q.z};
          put("lighthouse", place(p, u(rng) * 6.283f, 1.3f), p);
          light = true;
        }
      }
      break;
    }
    case BiomeId::Tuscany: {
      // Avenues of cypresses along the road.
      for (float s = 100 + 300 * u(rng); s < c.length - 60; s += 600 + 700 * u(rng)) {
        float len = 120 + 140 * u(rng);
        for (float a = s; a < std::min(s + len, c.length); a += 11)
          for (float side : {-1.0f, 1.0f}) {
            Vector3 q = beside(a, side, hw + 3.2f);
            if (!t.inside(q.x, q.z, 2) || !clear(q.x, q.z, 2.5f)) continue;
            Vector3 p = ground(q.x, q.z);
            if (p.y < t.waterY + 0.5f) continue;
            put("cypress_" + std::to_string(int(u(rng) * 2) % 2), place({p.x, p.y - 0.1f, p.z}, u(rng) * 6.283f, 0.9f + 0.2f * u(rng)), p, true);
          }
      }
      // Vineyards in rows on some of the fields, following the field grid
      // (fu along the fields' long side, fv across).
      const Vector3 rowDir{0.8f, 0, 0.6f};
      float u0 = 1e9f, u1 = -1e9f, v0 = 1e9f, v1 = -1e9f;
      for (float x : {t.minX, t.maxX})
        for (float z : {t.minZ, t.maxZ}) {
          u0 = std::min(u0, x * 0.8f + z * 0.6f), u1 = std::max(u1, x * 0.8f + z * 0.6f);
          v0 = std::min(v0, -x * 0.6f + z * 0.8f), v1 = std::max(v1, -x * 0.6f + z * 0.8f);
        }
      for (float fv = std::floor(v0 / 3.2f) * 3.2f; fv < v1; fv += 3.2f)
        for (float fu = std::floor(u0 / 6.4f) * 6.4f; fu < u1; fu += 6.4f) {
          int cu = int(std::floor(fu / 46)), cv = int(std::floor(fv / 34));
          if (hash01(cu, cv, seed + 51) > 0.12f) continue;
          float edgeU = std::fabs(fu / 46 - cu - 0.5f), edgeV = std::fabs(fv / 34 - cv - 0.5f);
          if (std::max(edgeU, edgeV) > 0.4f) continue;
          float px = fu * 0.8f - fv * 0.6f, pz = fu * 0.6f + fv * 0.8f;
          if (!t.inside(px, pz, 4) || !clear(px, pz, 4) || t.roadDistAt(px, pz) > 110 || !flat(px, pz, 0.9f)) continue;
          Vector3 p = ground(px, pz);
          if (p.y < t.waterY + 1) continue;
          put("vines", place({p.x, p.y - 0.05f, p.z}, alongYaw(rowDir)), p);
        }
      break;
    }
    case BiomeId::Provence: {
      // Lavender in rows on the lavender fields, vines on the green ones,
      // following the field grid (see fieldAt): only near the road, where
      // you can see they're rows; further off the land's colour does it.
      const Vector3 rowDir{0.8f, 0, 0.6f};
      float u0 = 1e9f, u1 = -1e9f, v0 = 1e9f, v1 = -1e9f;
      for (float x : {t.minX, t.maxX})
        for (float z : {t.minZ, t.maxZ}) {
          u0 = std::min(u0, x * 0.8f + z * 0.6f), u1 = std::max(u1, x * 0.8f + z * 0.6f);
          v0 = std::min(v0, -x * 0.6f + z * 0.8f), v1 = std::max(v1, -x * 0.6f + z * 0.8f);
        }
      auto rows = [&](const char* model, int crop, float gap, float reach) {
        for (float fv = std::floor(v0 / gap) * gap; fv < v1; fv += gap)
          for (float fu = std::floor(u0 / 6.4f) * 6.4f; fu < u1; fu += 6.4f) {
            float px = fu * 0.8f - fv * 0.6f, pz = fu * 0.6f + fv * 0.8f, edge;
            if (fieldAt(px, pz, c.seed, true, &edge) != crop || edge > 0.4f) continue;
            if (!t.inside(px, pz, 4) || !clear(px, pz, 4) || t.roadDistAt(px, pz) > reach || !flat(px, pz, 0.9f)) continue;
            Vector3 p = ground(px, pz);
            if (p.y < t.waterY + 1) continue;
            // (Lavender bush by bush only close by: there's a lot of it.)
            bool plain = crop == 4 && t.roadDistAt(px, pz) > hw + 16;
            put(plain ? std::string(model) + "_far" : model, layAlong(t, {p.x, p.y - 0.05f, p.z}, rowDir, 3.2f, 0.5f), p);
          }
      };
      rows("lavender", 4, 2.5f, 60);
      rows("vines", 1, 3.2f, 70);
      // Beehives at the edge of the lavender, a shepherd's stone hut here
      // and there, a windmill on a rise.
      int hives = 0, huts = 0, mills = 0;
      for (int k = 0; k < 4000 && (hives < 10 || huts < 5); k++) {
        Vector3 q = randomPoint(10);
        float rd = t.roadDistAt(q.x, q.z), edge;
        if (rd > 60 || !clear(q.x, q.z, 5) || !flat(q.x, q.z, 0.93f) || t.heightAt(q.x, q.z) < t.waterY + 1) continue;
        int crop = fieldAt(q.x, q.z, c.seed, true, &edge);
        Vector3 p = ground(q.x, q.z);
        if (hives < 10 && crop == 4 && edge > 0.44f && edge < 0.48f) put("hives", place(p, alongYaw(rowDir)), p), hives++;
        else if (huts < 5 && crop < 0 && rd > 14) put("borie", place({p.x, p.y - 0.1f, p.z}, u(rng) * 6.283f), p), huts++;
      }
      for (int k = 0; k < 3000 && mills < 2; k++) {
        Vector3 q = randomPoint(25);
        float rd = t.roadDistAt(q.x, q.z);
        if (rd < 25 || rd > 130 || !flat(q.x, q.z, 0.95f)) continue;
        // On a rise: higher than the land round it.
        float h = t.heightAt(q.x, q.z), round = 0;
        for (int j = 0; j < 8; j++) round += t.heightAt(q.x + 45 * std::cos(j * 0.785f), q.z + 45 * std::sin(j * 0.785f)) / 8;
        if (h < round + 2.5f || h < t.waterY + 3 || fieldAt(q.x, q.z, c.seed, true) == 4) continue;
        Vector3 p = ground(q.x, q.z);
        put("moulin", place({p.x, p.y - 0.2f, p.z}, u(rng) * 6.283f), p);
        mills++;
      }
      break;
    }
    case BiomeId::Sakura: {
      const bool path = c.bike == Bike::Mtb;  // a trail: the gates stand over it at their own size
      // Avenues of cherry trees along the road, stone lanterns between them.
      for (float s = 60 + 200 * u(rng); s < c.length - 60; s += 380 + 420 * u(rng)) {
        float len = 140 + 160 * u(rng);
        int k = 0;
        for (float a = s; a < std::min(s + len, c.length); a += 9, k++)
          for (float side : {-1.0f, 1.0f}) {
            if (t.form.bridgeAt(a, 5)) continue;
            Vector3 q = beside(a, side, hw + (path ? 2.6f : 4.0f));
            if (!t.inside(q.x, q.z, 2) || !flat(q.x, q.z, 0.7f)) continue;
            Vector3 p = ground(q.x, q.z);
            if (p.y < t.waterY + 0.5f) continue;
            put("sakura_" + std::to_string(int(u(rng) * 3) % 3), place({p.x, p.y - 0.1f, p.z}, u(rng) * 6.283f, 0.9f + 0.25f * u(rng)), p, true);
            if (k % 2) {
              Vector3 l = beside(a + 4.5f, side, hw + (path ? 1.3f : 1.6f));
              Vector3 lp = ground(l.x, l.z);
              if (lp.y > t.waterY + 0.5f) put("lantern", place(lp, faceYaw(Vector3Scale(road.at(a + 4.5f).right, -side))), lp);
            }
          }
      }
      // Gates over the way. On a trail, a run of them close together, a
      // tunnel of vermilion; on the road one great gate.
      int gates = 0;
      for (float s = 150 + 300 * u(rng); s < c.length - 80; s += 500 + 600 * u(rng)) {
        int run = path ? 4 + int(u(rng) * 5) : 1;
        for (int k = 0; k < run; k++) {
          float a = s + k * 4.5f;
          RoadPoint rp = road.at(a);
          if (rp.hairpin > 0.15f || t.form.bridgeAt(a, 8) || a > c.length - 40) continue;
          float sc = path ? 1.0f : (hw + 1.1f) / 1.6f;
          put("torii", place({rp.pos.x, rp.pos.y - 0.15f, rp.pos.z}, alongYaw(rp.right), sc), rp.pos);
          gates++;
        }
      }
      // Bamboo groves near the road.
      for (int g = 0, tries = 0; g < 10 && tries < 600; tries++) {
        Vector3 q = randomPoint(20);
        float rd = t.roadDistAt(q.x, q.z);
        if (rd < hw + 8 || rd > 70 || !flat(q.x, q.z, 0.85f) || t.heightAt(q.x, q.z) < t.waterY + 1) continue;
        for (int k = 0; k < 26; k++) {
          float a = u(rng) * 6.283f, r = 11 * std::sqrt(u(rng));
          float x = q.x + r * std::cos(a), z = q.z + r * std::sin(a);
          if (!t.inside(x, z, 2) || !clear(x, z, 2.5f)) continue;
          Vector3 p = ground(x, z);
          if (p.y < t.waterY + 0.5f) continue;
          bool near = t.roadDistAt(x, z) < hw + kFullDetail;
          put("bamboo_" + std::to_string(k % 2) + (near ? "" : "_far"), place({p.x, p.y - 0.1f, p.z}, u(rng) * 6.283f, 0.85f + 0.4f * u(rng)), p, true);
        }
        g++;
      }
      // The temples, each facing the road, a gate and lanterns before
      // its steps; and the pagoda on its rise.
      for (const Scenery::Shrine& sh : shrines) {
        Vector3 p = sh.pos;
        if (sh.pagoda) {
          put("pagoda", place({p.x, p.y - 0.3f, p.z}, faceYaw(sh.toRoad)), p);
          continue;
        }
        Vector3 along{-sh.toRoad.z, 0, sh.toRoad.x};
        put("temple", place({p.x, p.y - 0.4f, p.z}, faceYaw(sh.toRoad)), p);
        Vector3 gq = Vector3Add(p, Vector3Scale(sh.toRoad, 13));
        Vector3 gp = ground(gq.x, gq.z);
        put("torii", place({gp.x, gp.y - 0.15f, gp.z}, alongYaw(along)), gp);
        gates++;
        for (float off : {-2.6f, 2.6f}) {
          Vector3 lq = Vector3Add(Vector3Add(p, Vector3Scale(sh.toRoad, 8.5f)), Vector3Scale(along, off));
          Vector3 lp = ground(lq.x, lq.z);
          put("lantern", place(lp, faceYaw(sh.toRoad)), lp);
        }
      }
      (void)gates;
      break;
    }
    case BiomeId::Neon: {
      const bool path = c.bike == Bike::Mtb;
      const Landform& F = t.form;
      // Street lamps, on one side and then the other, their arms out over the way.
      int k = 0;
      for (float s = 8; s < c.length; s += path ? 24 : 30, k++) {
        float side = k % 2 ? 1.0f : -1.0f;
        if (F.bridgeAt(s, 3)) continue;
        Vector3 q = beside(s, side, hw + (path ? 0.7f : 1.1f));
        Vector3 p = ground(q.x, q.z);
        put("streetlamp", place({p.x, p.y - 0.1f, p.z}, alongYaw(Vector3Scale(road.at(s).right, -side)), path ? 0.6f : 1.0f), p);
      }
      // The city: shops on the street, then blocks of flats and towers,
      // each row taller and further back. Nothing's roof stands higher
      // than 0.6 of its distance from the road (a mast or a set-back top
      // storey may), so the camera always sees over the near rows to the
      // rider, and the far ones make the skyline.
      struct Row {
        float off, gap, tall;
        const char* model;
        int variants;
      };
      const Row rows[] = {{13, 11, 10.9f, "shop", 3}, {31, 19, 19, "tower_0", 0}, {54, 23, 30, "tower_1", 0},
                          {88, 29, 47, "tower_2", 0}, {122, 38, 68, "tower_3", 0}};
      std::set<std::pair<int, int>> taken;
      for (const Row& row : rows)
        for (float side : {-1.0f, 1.0f})
          for (float s = row.gap * u(rng); s < c.length; s += row.gap * (0.9f + 0.5f * u(rng))) {
            RoadPoint rp = road.at(s);
            float off = hw + row.off + 5 * (u(rng) - 0.5f), sc = 0.88f + 0.24f * u(rng), turn = (u(rng) - 0.5f) * 0.12f;
            // (A village builds its own street of shops.)
            if (row.off < 20 && F.weight(Setting::Village, s) > 0) continue;
            if (F.bridgeAt(s, 12) || F.weight(Setting::Woods, s) > 0) continue;  // (a park)
            Vector3 q = Vector3Add(rp.pos, Vector3Scale(rp.right, side * off));
            float rd = t.roadDistAt(q.x, q.z);
            if (!t.inside(q.x, q.z, 12) || rd < off - 4 || row.tall * sc > 0.6f * rd + 2 || !flat(q.x, q.z, 0.96f)) continue;
            Vector3 p = ground(q.x, q.z);
            if (p.y < t.waterY + 1 || std::fabs(p.y - rp.pos.y) > 0.12f * off + 3) continue;
            std::pair<int, int> cell{int(std::floor(q.x / 13)), int(std::floor(q.z / 13))};
            if (!taken.insert(cell).second) continue;
            std::string name = row.variants ? std::string(row.model) + "_" + std::to_string(int(u(rng) * row.variants) % row.variants) : row.model;
            // (Sunk to where the slope leaves its lowest corner.)
            float ny = t.normalAt(q.x, q.z).y, sink = 0.3f + (row.off < 20 ? 5.0f : 9.0f) * std::sqrt(1 - ny * ny) / ny;
            put(name, place({p.x, p.y - sink, p.z}, faceYaw(Vector3Scale(rp.right, -side)) + turn, sc), p);
          }
      // A screen over the street now and then, turned to who's coming;
      // vending machines glowing by the kerb.
      for (float s = 200 + 300 * u(rng); s < c.length - 60; s += 450 + 400 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f;
        RoadPoint rp = road.at(s);
        if (F.bridgeAt(s, 10) || rp.hairpin > 0.2f) continue;
        Vector3 q = beside(s, side, hw + 6.5f);
        if (!t.inside(q.x, q.z, 6) || !clear(q.x, q.z, 5)) continue;
        Vector3 p = ground(q.x, q.z);
        Vector3 to = Vector3Normalize(Vector3Add(Vector3Negate(rp.forward), Vector3Scale(rp.right, -side * 0.5f)));
        if (p.y > t.waterY + 0.5f) put("billboard", place({p.x, p.y - 0.2f, p.z}, faceYaw(to), 0.5f), p);
      }
      for (float s = 60 + 100 * u(rng); s < c.length - 30; s += 140 + 200 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f;
        if (F.bridgeAt(s, 4)) continue;
        Vector3 q = beside(s, side, hw + (path ? 1.8f : 2.6f));
        Vector3 p = ground(q.x, q.z);
        if (p.y > t.waterY + 0.5f) put("vending", place(p, faceYaw(Vector3Scale(road.at(s).right, -side))), p);
      }
      break;
    }
    case BiomeId::Moor: {
      // Dry-stone walls beside the road, in long runs with gaps.
      for (float s = 40 * u(rng); s < c.length; s += 250 + 300 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f, len = 120 + 200 * u(rng);
        for (float a = s; a < std::min(s + len, c.length); a += 4) {
          RoadPoint rp = road.at(a + 2);
          Vector3 q = beside(a + 2, side, hw + 3.5f);
          if (!t.inside(q.x, q.z, 3) || !clear(q.x, q.z, 2.5f) || rp.hairpin > 0.2f || t.form.bridgeAt(a + 2, 4)) continue;
          Vector3 p = ground(q.x, q.z);
          if (p.y < t.waterY + 0.5f) continue;
          put("wall", place({p.x, p.y - 0.15f, p.z}, alongYaw(rp.forward)), p);
        }
      }
      // A stone circle somewhere level, away from the road.
      for (int k = 0; k < 300; k++) {
        Vector3 q = randomPoint(20);
        if (!clear(q.x, q.z, 25) || !flat(q.x, q.z, 0.93f) || t.heightAt(q.x, q.z) < t.waterY + 2) continue;
        for (int j = 0; j < 9; j++) {
          float a = j * 6.283f / 9;
          Vector3 p = ground(q.x + 9 * std::cos(a), q.z + 9 * std::sin(a));
          put("standing_stone_" + std::to_string(j % 2), place({p.x, p.y, p.z}, -a, 0.8f + 0.3f * u(rng)), p);
        }
        break;
      }
      break;
    }
    case BiomeId::Volcano: {
      // Steam: a great plume standing over the crater, and vents hissing
      // by the road and up the cone's flanks.
      if (t.volcano.r > 0) {
        Vector3 p = ground(t.volcano.x, t.volcano.z);
        put("plume", place(p, u(rng) * 6.283f, std::max(1.0f, t.volcano.r / 110)), p);
        for (int k = 0; k < 40; k++) {
          float a = u(rng) * 6.283f, r = t.volcano.r * (0.25f + 0.6f * u(rng));
          Vector3 g = ground(t.volcano.x + r * std::cos(a), t.volcano.z + r * std::sin(a));
          if (!t.inside(g.x, g.z, 4) || !clear(g.x, g.z, 10) || g.y < t.waterY + 2 || u(rng) > 0.4f) continue;
          put("vent", place({g.x, g.y - 0.2f, g.z}, u(rng) * 6.283f, 1.6f + 1.8f * u(rng)), g, true);
        }
      }
      for (float s = 120 + 250 * u(rng); s < c.length - 40; s += 450 + 500 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f;
        Vector3 q = beside(s, side, hw + 5 + 9 * u(rng));
        if (!t.inside(q.x, q.z, 4) || !clear(q.x, q.z, 3.5f) || !flat(q.x, q.z, 0.8f) || t.form.bridgeAt(s, 8)) continue;
        Vector3 p = ground(q.x, q.z);
        if (p.y < t.waterY + 1) continue;
        put("vent", place({p.x, p.y - 0.15f, p.z}, u(rng) * 6.283f, 0.9f + 0.5f * u(rng)), p, true);
      }
      // Stone heads, carved long ago, looking out over the road.
      for (float s = 350 + 500 * u(rng); s < c.length - 60; s += 1100 + 900 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f;
        int heads = 1 + int(u(rng) * 3);
        for (int k = 0; k < heads; k++) {
          Vector3 q = beside(s + 5.5f * float(k), side, hw + 9 + 2 * u(rng));
          if (!t.inside(q.x, q.z, 4) || !clear(q.x, q.z, 6) || !flat(q.x, q.z, 0.85f) || t.form.bridgeAt(s, 10)) continue;
          Vector3 p = ground(q.x, q.z);
          if (p.y < t.waterY + 1) continue;
          put("stonehead", place({p.x, p.y - 0.25f, p.z}, faceYaw(Vector3Scale(road.at(s).right, -side)) + (u(rng) - 0.5f) * 0.3f,
                                 0.9f + 0.35f * u(rng)), p);
        }
      }
      // Outrigger canoes pulled up on the black sand, and fishing boats off shore.
      int boats = 0, canoes = 0;
      for (int k = 0; k < 3000 && (boats < 6 || canoes < 14); k++) {
        Vector3 q = randomPoint(4);
        float h = t.heightAt(q.x, q.z);
        if (h < t.waterY - 4 && boats < 6) {
          bool open = true;
          for (float a = 0; a < 6.28f && open; a += 1.05f) open = t.heightAt(q.x + 9 * std::cos(a), q.z + 9 * std::sin(a)) < t.waterY - 1;
          if (!open) continue;
          Vector3 p{q.x, t.waterY - 0.15f, q.z};
          put("boat_" + std::to_string(boats % 2), place(p, u(rng) * 6.283f, 1.1f), p);
          boats++;
        } else if (h > t.waterY + 0.4f && h < t.waterY + 2.0f && canoes < 14 && clear(q.x, q.z, 3) && flat(q.x, q.z, 0.9f)) {
          Vector3 p{q.x, h, q.z};
          put("outrigger", place(p, u(rng) * 6.283f), p);
          canoes++;
        }
      }
      break;
    }
    case BiomeId::Rainforest: {
      // Macaws on their perches by the road.
      for (float s = 90 + 200 * u(rng); s < c.length - 30; s += 260 + 420 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f;
        Vector3 q = beside(s, side, hw + 2.5f + 3 * u(rng));
        if (!t.inside(q.x, q.z, 3) || !clear(q.x, q.z, 2) || t.form.bridgeAt(s, 6)) continue;
        Vector3 p = ground(q.x, q.z);
        if (p.y < t.waterY + 0.6f) continue;
        put("macaw", place({p.x, p.y - 0.1f, p.z}, faceYaw(Vector3Scale(road.at(s).right, -side)) + (u(rng) - 0.5f) * 1.2f, 1.0f + 0.3f * u(rng)), p);
      }
      break;
    }
    case BiomeId::Fjord: {
      // Boats out on the water; boathouses where the land meets it, their
      // doors to the fjord; racks of fish drying in the wind.
      int boats = 0, sheds = 0, racks = 0;
      for (int k = 0; k < 5000 && (boats < 7 || sheds < 6 || racks < 8); k++) {
        Vector3 q = randomPoint(6);
        float h = t.heightAt(q.x, q.z);
        if (h < t.waterY - 4 && boats < 7) {
          bool open = true;
          for (float a = 0; a < 6.28f && open; a += 1.05f) open = t.heightAt(q.x + 9 * std::cos(a), q.z + 9 * std::sin(a)) < t.waterY - 1;
          if (!open) continue;
          Vector3 p{q.x, t.waterY - 0.15f, q.z};
          put("boat_" + std::to_string(boats % 2), place(p, u(rng) * 6.283f, 1.1f), p);
          boats++;
        } else if (h > t.waterY + 0.5f && h < t.waterY + 2.6f && sheds < 6 && clear(q.x, q.z, 7) && flat(q.x, q.z, 0.86f)) {
          // The water has to be right there, and that's the way the doors face.
          float toSea = -1;
          for (float a = 0; a < 6.28f && toSea < 0; a += 0.524f)
            if (t.heightAt(q.x + 9 * std::cos(a), q.z + 9 * std::sin(a)) < t.waterY - 0.5f) toSea = a;
          if (toSea < 0) continue;
          float y = 1e9f;
          for (float dx : {-2.5f, 2.5f})
            for (float dz : {-2.5f, 2.5f}) y = std::min(y, t.heightAt(q.x + dx, q.z + dz));
          Vector3 p{q.x, std::max(y, t.waterY + 0.25f) - 0.1f, q.z};
          put("naust", place(p, alongYaw({std::cos(toSea), 0, std::sin(toSea)})), p);
          sheds++;
        } else if (h > t.waterY + 1.2f && h < t.waterY + 14 && racks < 8 && clear(q.x, q.z, 5) && flat(q.x, q.z, 0.93f) &&
                   t.roadDistAt(q.x, q.z) < 90) {
          Vector3 p{q.x, h - 0.1f, q.z};
          put("fishrack", place(p, u(rng) * 6.283f), p);
          racks++;
        }
      }
      break;
    }
    case BiomeId::Savanna: {
      // Herds grazing well back from the road: zebra and gazelle in
      // numbers, a few giraffes, a family of elephants.
      struct Kind {
        const char* name;
        int least, most;
        float spread;
      };
      const Kind kinds[] = {{"zebra", 5, 9, 11}, {"gazelle", 6, 11, 12}, {"giraffe", 2, 4, 14},
                            {"zebra", 4, 8, 10}, {"elephant", 2, 5, 13}, {"gazelle", 5, 9, 12}};
      int which = int(u(rng) * 6);
      for (float s = 120 + 200 * u(rng); s < c.length - 60; s += 260 + 320 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f;
        for (int tries = 0; tries < 5; tries++) {
          Vector3 q = beside(s + 30 * float(tries), side, hw + 34 + 105 * u(rng));
          if (!t.inside(q.x, q.z, 20) || !clear(q.x, q.z, 30) || !flat(q.x, q.z, 0.93f)) continue;
          if (t.heightAt(q.x, q.z) < t.waterY + 0.8f) continue;
          const Kind& kd = kinds[which++ % 6];
          int n = kd.least + int(u(rng) * float(kd.most - kd.least + 1)), made = 0;
          float heading = u(rng) * 6.283f;
          for (int k = 0; k < n; k++) {
            float a = u(rng) * 6.283f, r = kd.spread * std::sqrt(u(rng));
            Vector3 g = ground(q.x + r * std::cos(a), q.z + r * std::sin(a));
            if (!t.inside(g.x, g.z, 3) || !clear(g.x, g.z, 20) || !flat(g.x, g.z, 0.9f) || g.y < t.waterY + 0.5f) continue;
            // The young ones are smaller.
            float sc = u(rng) < 0.22f ? 0.62f : 0.92f + 0.16f * u(rng);
            put(kd.name, place(g, heading + (u(rng) - 0.5f) * 1.6f + (u(rng) < 0.2f ? 3.14f : 0.0f), sc), g);
            made++;
          }
          if (made) herds.push_back(ground(q.x, q.z));
          break;
        }
      }
      // Termite mounds in the grass by the road, and now and then a baobab.
      for (float s = 50 + 90 * u(rng); s < c.length - 20; s += 110 + 170 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f;
        Vector3 q = beside(s, side, hw + 4 + 14 * u(rng));
        if (!t.inside(q.x, q.z, 3) || !clear(q.x, q.z, 3) || !flat(q.x, q.z, 0.85f) || t.form.bridgeAt(s, 8)) continue;
        Vector3 p = ground(q.x, q.z);
        if (p.y < t.waterY + 0.6f) continue;
        put("termite", place({p.x, p.y - 0.1f, p.z}, u(rng) * 6.283f, 0.7f + 0.7f * u(rng)), p);
      }
      for (float s = 200 + 400 * u(rng); s < c.length - 40; s += 550 + 600 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f;
        Vector3 q = beside(s, side, hw + 14 + 22 * u(rng));
        if (!t.inside(q.x, q.z, 8) || !clear(q.x, q.z, 9) || !flat(q.x, q.z, 0.9f) || t.form.bridgeAt(s, 15)) continue;
        Vector3 p = ground(q.x, q.z);
        if (p.y < t.waterY + 1) continue;
        put("baobab", place({p.x, p.y - 0.2f, p.z}, u(rng) * 6.283f, 0.85f + 0.4f * u(rng)), p);
      }
      break;
    }
    case BiomeId::Dunes: {
      // Wells by the road, each with its grove of date palms and a tent or
      // two: the only shade there is.
      for (float s = 180 + 300 * u(rng); s < c.length - 80; s += 800 + 700 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f;
        for (int tries = 0; tries < 6; tries++) {
          float at = s + 40 * tries;
          Vector3 q = beside(at, side, hw + 15 + 8 * u(rng));
          if (!t.inside(q.x, q.z, 16) || !clear(q.x, q.z, 10) || !flat(q.x, q.z, 0.93f) || t.form.bridgeAt(at, 20)) continue;
          Vector3 p = ground(q.x, q.z);
          if (p.y < t.waterY + 1) continue;
          RoadPoint rp = road.at(at);
          put("well", place({p.x, p.y - 0.1f, p.z}, faceYaw(Vector3Scale(rp.right, -side))), p);
          int palms = 6 + int(u(rng) * 4);
          for (int k = 0; k < palms; k++) {
            float a = (float(k) + u(rng)) * 6.283f / float(palms), r = 4.5f + 7 * u(rng);
            Vector3 g = ground(p.x + r * std::cos(a), p.z + r * std::sin(a));
            if (!clear(g.x, g.z, 2.5f) || !t.inside(g.x, g.z, 2)) continue;
            put("datepalm_" + std::to_string(k % 2), place({g.x, g.y - 0.15f, g.z}, u(rng) * 6.283f, 0.85f + 0.35f * u(rng)), g, true);
          }
          for (float along : {-15.0f, 16.0f}) {
            if (u(rng) < 0.3f) continue;
            Vector3 g = Vector3Add(q, Vector3Scale(rp.forward, along));
            if (!clear(g.x, g.z, 8) || !t.inside(g.x, g.z, 6) || !flat(g.x, g.z, 0.94f)) continue;
            float y = 1e9f;
            for (float dx : {-3.0f, 3.0f})
              for (float dz : {-2.0f, 2.0f}) y = std::min(y, t.heightAt(g.x + dx, g.z + dz));
            put("tent", place({g.x, y - 0.05f, g.z}, faceYaw(Vector3Scale(rp.right, -side)) + (u(rng) - 0.5f) * 0.4f), g);
          }
          break;
        }
      }
      // A caravan: camels in line astern, crossing the sand beside the road.
      for (float s = 500 + 600 * u(rng); s < c.length - 150; s += 1500 + 1500 * u(rng)) {
        float side = u(rng) < 0.5f ? -1.0f : 1.0f, off = hw + 22 + 22 * u(rng);
        int n = 4 + int(u(rng) * 3);
        for (int k = 0; k < n; k++) {
          float at = s + 3.4f * float(k);
          Vector3 q = beside(at, side, off + 1.5f * std::sin(0.6f * float(k)));
          if (!t.inside(q.x, q.z, 3) || !clear(q.x, q.z, 12) || !flat(q.x, q.z, 0.86f)) continue;
          Vector3 p = ground(q.x, q.z);
          if (p.y < t.waterY + 0.6f) continue;
          put("camel", place(p, alongYaw(road.at(at).forward), 1.0f), p);
        }
      }
      break;
    }
  }
}

// Waterfalls: wherever the ground by the road is steep and high enough,
// water comes down it, white at its edges, into a pool with mist over it.
// Each follows the slope from the top of the steep ground straight down.
std::vector<Scenery::Fall> waterfalls(const Course& c, const Road& road, const Terrain& t, const Biome& B, TiledSoup& soup, uint32_t seed) {
  std::mt19937 rng(seed + 631);
  std::uniform_real_distribution<float> u(0, 1);
  const float hw = road.width / 2;
  const Color foam = hex(0xf2f7f6), fall = mix3(B.waterTop, hex(0xeaf6f6), 0.62f);
  std::vector<Scenery::Fall> made;
  for (float s = 60 + 80 * u(rng); s < c.length - 30; s += 22) {
    RoadPoint rp = road.at(s);
    if (t.form.bridgeAt(s, 25)) continue;
    bool done = false;
    for (float side : {-1.0f, 1.0f}) {
      for (float off = hw + 9; off < hw + 75 && !done; off += 5) {
        Vector3 q = Vector3Add(rp.pos, Vector3Scale(rp.right, side * off));
        if (!t.inside(q.x, q.z, 8) || t.normalAt(q.x, q.z).y > 0.74f || t.gullyAt(q.x, q.z) > 0.05f) continue;
        // Up to the top of the steep ground, then down it.
        Vector3 p{q.x, 0, q.z};
        for (int k = 0; k < 24; k++) {
          Vector3 n = t.normalAt(p.x, p.z);
          float len = std::hypot(n.x, n.z);
          if (n.y > 0.8f || len < 1e-4f || !t.inside(p.x - 1.5f * n.x / len, p.z - 1.5f * n.z / len, 6)) break;
          p.x -= 1.5f * n.x / len, p.z -= 1.5f * n.z / len;
        }
        std::vector<Vector3> path;
        Vector3 dir0{};
        for (int k = 0; k < 70; k++) {
          Vector3 n = t.normalAt(p.x, p.z);
          float len = std::hypot(n.x, n.z);
          p.y = t.heightAt(p.x, p.z);
          path.push_back(p);
          if (k == 2) dir0 = {n.x / std::max(len, 1e-4f), 0, n.z / std::max(len, 1e-4f)};
          if ((k > 2 && n.y > 0.93f) || len < 1e-4f || p.y < t.waterY + 0.4f || t.roadDistAt(p.x, p.z) < hw + 3.2f) break;
          p.x += 1.5f * n.x / len, p.z += 1.5f * n.z / len;
          if (!t.inside(p.x, p.z, 4)) break;
        }
        if (path.size() < 6 || path.front().y - path.back().y < 9) continue;
        // The ribbon: three strips across, lifted clear of the rock, widening as it falls.
        const Vector3 across{-dir0.z, 0, dir0.x};
        auto at = [&](size_t i, float o) {
          float w = 1.0f + 0.9f * float(i) / float(path.size());
          Vector3 v = Vector3Add(path[i], Vector3Scale(across, o * w));
          float y = t.heightAt(v.x, v.z);
          for (float d : {-1.3f, 1.3f}) y = std::max({y, t.heightAt(v.x + d, v.z), t.heightAt(v.x, v.z + d)});
          v.y = std::max(y, path[i].y) + 0.45f;
          return v;
        };
        for (size_t i = 0; i + 1 < path.size(); i++) {
          Soup piece;
          float var = (i % 2 ? 0.97f : 1.03f);
          piece.quad(at(i, -1), at(i + 1, -1), at(i + 1, -0.4f), at(i, -0.4f), shade(foam, var));
          piece.quad(at(i, -0.4f), at(i + 1, -0.4f), at(i + 1, 0.4f), at(i, 0.4f), shade(fall, var));
          piece.quad(at(i, 0.4f), at(i + 1, 0.4f), at(i + 1, 1), at(i, 1), shade(foam, 2 - var));
          putBoth(soup, path[i], piece);
        }
        // The pool it falls into, and the mist off it.
        Vector3 foot = path.back();
        foot.y = t.heightAt(foot.x, foot.z) + 0.3f;
        Soup pool;
        for (int k = 0; k < 8; k++) {
          float a0 = float(k) * 0.7854f, a1 = float(k + 1) * 0.7854f;
          pool.tri(foot, {foot.x + 3.6f * std::cos(a1), foot.y, foot.z + 3.6f * std::sin(a1)},
                   {foot.x + 3.6f * std::cos(a0), foot.y, foot.z + 3.6f * std::sin(a0)}, k % 2 ? foam : B.waterTop);
        }
        putBoth(soup, foot, pool);
        putModel(soup, "mist", place(foot, u(rng) * 6.283f, 1.5f + 0.8f * u(rng)), foot, 1, true);
        made.push_back({path.front(), foot}), done = true;
      }
      if (done) break;
    }
    if (done) s += 140 + 160 * u(rng);
  }
  return made;
}

// Trail-centre furniture: a trailhead board, waymarkers in the trail's
// grade colour, rocks along the edges, boardwalk over wet ground.
void trailFurniture(const Course& c, const Road& road, const Terrain& t, const Biome& B, TiledSoup& soup, uint32_t seed) {
  std::mt19937 rng(seed + 313);
  std::uniform_real_distribution<float> u(0, 1);
  const float hw = road.width / 2;
  auto put = [&](const std::string& name, Matrix m, Vector3 p) { putModel(soup, name, m, p); };
  auto beside = [&](float s, float side, float off) {
    RoadPoint rp = road.at(s);
    return Vector3Add(rp.pos, Vector3Scale(rp.right, side * off));
  };
  {
    Vector3 p = beside(12, -1, hw + 3);
    if (t.inside(p.x, p.z, 3)) {
      p.y = t.heightAt(p.x, p.z);
      put("trailhead", place(p, alongYaw(road.at(12).right) + PI), p);
    }
  }
  for (float s = 60; s < c.length - 20; s += 220) {
    int grade = trailGrade(c, s, 400);
    Vector3 p = beside(s, 1, hw + 0.7f);
    if (!t.inside(p.x, p.z, 2) || t.form.bridgeAt(s, 3)) continue;
    p.y = std::min(t.heightAt(p.x, p.z), road.at(s).pos.y);
    put("trailpost_" + std::to_string(grade), place(p, faceYaw(Vector3Negate(road.at(s).right))), p);
  }
  // Rocks along the trail's edges.
  for (float s = road.first() + 2; s < road.last() - 2; s += 5) {
    if (u(rng) > 0.35f) continue;
    float side = u(rng) < 0.5f ? -1.0f : 1.0f;
    Vector3 p = beside(s, side, 0.55f + 0.9f * u(rng));
    if (!t.inside(p.x, p.z, 2) || t.form.bridgeAt(s, 2)) continue;
    p.y = t.heightAt(p.x, p.z) - 0.05f;
    put(B.rocks.pick(u(rng)), place(p, u(rng) * 6.283f, 0.18f + 0.22f * u(rng)), p);
  }
  // Boardwalk where the trail passes low, wet ground (and on the moor and
  // in the woods, the odd stretch anyway).
  bool boggy = B.id == BiomeId::Moor || B.id == BiomeId::Autumn;
  float plankUntil = -1;
  for (float s = 0; s < c.length; s += 2) {
    RoadPoint rp = road.at(s);
    float l = t.heightAt(rp.pos.x - rp.right.x * (hw + 2), rp.pos.z - rp.right.z * (hw + 2));
    float r = t.heightAt(rp.pos.x + rp.right.x * (hw + 2), rp.pos.z + rp.right.z * (hw + 2));
    bool wet = std::min(l, r) < t.waterY + 0.4f;
    if (boggy && s > plankUntil + 300 && rp.hairpin < 0.05f && u(rng) < 0.02f) plankUntil = s + 24 + 30 * u(rng);
    if ((!wet && s > plankUntil) || t.form.bridgeAt(s, 1) || obstacleAt(c, s, 2)) continue;
    if (!t.inside(rp.pos.x, rp.pos.z, hw + 1)) continue;
    Vector3 p = rp.pos;
    p.y += 0.06f;
    // (The model is 2 m wide: two planks' width is plenty for singletrack.)
    put("boardwalk", MatrixMultiply(MatrixScale(1.05f, 1.05f, 0.42f), place(p, alongYaw(rp.forward))), p);
  }
}

// The trail's obstacles (obstacle.h): each one's model laid along the
// trail, pitched with it; the rollers heaped up out of the trail's own
// dirt; and a warning post a few seconds before each.
void trailObstacles(const Course& c, const Road& road, const Terrain& t, const Biome& B, TiledSoup& soup) {
  // An obstacle is wider than the worn line it sits across, but no wider
  // than the gap in the trees (kTrailClear): the models, made 2.2 m wide,
  // are narrowed to fit, and a roller's hump is this far across each way.
  const float hw = kObstacleHalf;
  for (const Obstacle& o : c.obstacles) {
    Vector3 p0 = road.at(o.at).pos, p1 = road.at(o.at + o.length).pos;
    if (!t.inside(p0.x, p0.z, 3) || !t.inside(p1.x, p1.z, 3)) continue;
    // The model's +X down the trail, +Y square to it, +Z to the rider's right.
    Vector3 fwd = Vector3Normalize(Vector3Subtract(p1, p0));
    Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, {0, 1, 0}));
    Vector3 up = Vector3CrossProduct(right, fwd);
    Matrix m = MatrixIdentity();
    m.m0 = fwd.x, m.m1 = fwd.y, m.m2 = fwd.z;
    m.m4 = up.x, m.m5 = up.y, m.m6 = up.z;
    m.m8 = right.x, m.m9 = right.y, m.m10 = right.z;
    m.m12 = p0.x, m.m13 = p0.y + 0.04f, m.m14 = p0.z;  // on the trail's surface
    Matrix narrow = MatrixMultiply(MatrixScale(1, 1, kObstacleHalf / 1.1f), m);
    if (o.kind == ObstacleKind::Rollers) {
      // Humps of packed dirt across the whole trail, their sides spilling
      // out past its edges; the worn line runs on over the top.
      Color dirt = trailDirt(B), worn = trailWorn(B);
      Soup s;
      auto at = [&](float x, float z, float y) { return Vector3Transform({x, y, z}, m); };
      for (int i = 0; i < int(o.length); i++) {
        float x0 = float(i), x1 = float(i + 1);
        float h0 = obstacleLift(o.kind, x0), h1 = obstacleLift(o.kind, x1);
        if (i == 0) h0 = -0.03f;
        if (i + 1 == int(o.length)) h1 = -0.03f;
        // Painted light: the faces that tip towards the sky are brightest.
        float tip = 1.06f - 0.5f * std::fabs(h1 - h0), var = 0.97f + 0.06f * hash01(i, int(o.at), 3);
        const float in = kTrailLine / 2 + 0.03f, out = hw + 0.6f;
        s.quad(at(x0, -hw, h0), at(x1, -hw, h1), at(x1, -in, h1), at(x0, -in, h0), shade(dirt, tip * var));
        s.quad(at(x0, -in, h0), at(x1, -in, h1), at(x1, in, h1), at(x0, in, h0), shade(worn, tip * var));
        s.quad(at(x0, in, h0), at(x1, in, h1), at(x1, hw, h1), at(x0, hw, h0), shade(dirt, tip * var * 0.97f));
        for (float side : {-1.0f, 1.0f}) {  // the sides, down to the ground
          Vector3 a = at(x0, side * hw, h0), b = at(x1, side * hw, h1), e = at(x1, side * out, -0.12f), f = at(x0, side * out, -0.12f);
          if (side < 0) s.quad(f, e, b, a, shade(dirt, 0.84f * var));
          else s.quad(a, b, e, f, shade(dirt, 0.84f * var));
        }
      }
      putBoth(soup, p0, s);
    } else {
      std::string name = obstacleModel(o.kind);
      if (o.kind == ObstacleKind::RockRoll && B.id == BiomeId::Canyon) name += "_red";
      putModel(soup, name, narrow, p0);
    }
    // The warning: on the left, where the waymarkers aren't.
    const float ws = o.at - 26;
    RoadPoint rp = road.at(ws);
    Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, -0.8f));
    if (!t.inside(p.x, p.z, 2) || t.form.bridgeAt(ws, 3)) continue;
    p.y = std::min(t.heightAt(p.x, p.z), rp.pos.y);
    putModel(soup, "trail_warn", place(p, faceYaw(Vector3Negate(rp.forward))), p);
  }
}

// A bridge over a stream's gully: the deck the road lies on, a parapet
// each side, and arches down to piers standing in the gully. Stone for a
// road; for a trail, timber with a handrail on trestles.
void bridgeOver(const Bridge& b, const Road& road, const Terrain& t, const Biome& B, bool trail, TiledSoup& out) {
  const float hw = road.width / 2;
  const float ow = trail ? 0.62f : hw + 0.95f;            // the deck's edge
  const float slab = trail ? 0.3f : 0.9f;                 // the deck's thickness at its thinnest
  const float wallH = trail ? 1.0f : 0.95f, wallT = trail ? 0.1f : 0.4f;
  Color stone = trail ? hex(0x8a6a48) : mix3(B.rockA, hex(0xcfc6b4), B.id == BiomeId::Coast ? 0.7f : 0.35f);
  Color dark = shade(stone, 0.72f), cap = shade(stone, 1.12f);
  // Bays of about 13 m between piers.
  const float len = b.to - b.from;
  const int bays = std::max(1, int(std::lround(len / (trail ? 6.0f : 13.0f))));
  const float bay = len / float(bays);
  const float rise = trail ? 0.0f : std::min(3.2f, bay * 0.3f);  // how far the arch springs below its crown
  auto soffit = [&](float s) {  // the underside's depth below the road
    float f = (s - b.from) / bay;
    f -= std::floor(f);
    return slab + rise * (1 - std::sqrt(std::max(0.0f, 1 - (2 * f - 1) * (2 * f - 1))));
  };
  auto at = [&](float s, float off, float y) {
    RoadPoint rp = road.at(s);
    Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, off));
    p.y += y;
    return p;
  };
  const float step = trail ? 1.5f : 1.625f;
  const int n = std::max(1, int(std::ceil(len / step)));
  for (int i = 0; i < n; i++) {
    float s0 = b.from + len * float(i) / float(n), s1 = b.from + len * float(i + 1) / float(n);
    Soup s;
    float u0 = soffit(s0 + 0.01f), u1 = soffit(s1 - 0.01f);
    for (float side : {-1.0f, 1.0f}) {
      // (A trail's deck is planks right across: there's no dirt on it.)
      float e = side * ow, in = side * (ow - wallT), k = trail ? 0.0f : side * hw;
      // The deck beside the road, the parapet (inner face, top, outer face), and the side down to the arch.
      s.quad(at(s0, k, 0.02f), at(s1, k, 0.02f), at(s1, in, 0.02f), at(s0, in, 0.02f), stone);
      if (trail) {
        // A handrail on posts.
        s.quad(at(s0, in, wallH - 0.12f), at(s1, in, wallH - 0.12f), at(s1, in, wallH), at(s0, in, wallH), cap);
        s.quad(at(s0, e, wallH - 0.12f), at(s1, e, wallH - 0.12f), at(s1, e, wallH), at(s0, e, wallH), cap);
        s.quad(at(s0, in, wallH), at(s1, in, wallH), at(s1, e, wallH), at(s0, e, wallH), cap);
        s.quad(at(s0, in, 0), at(s0 + 0.12f, in, 0), at(s0 + 0.12f, in, wallH), at(s0, in, wallH), stone);
        s.quad(at(s0, e, 0), at(s0 + 0.12f, e, 0), at(s0 + 0.12f, e, wallH), at(s0, e, wallH), stone);
      } else {
        s.quad(at(s0, in, 0), at(s1, in, 0), at(s1, in, wallH), at(s0, in, wallH), stone);
        s.quad(at(s0, in, wallH), at(s1, in, wallH), at(s1, e, wallH), at(s0, e, wallH), cap);
      }
      s.quad(at(s0, e, trail ? 0.02f : wallH), at(s1, e, trail ? 0.02f : wallH), at(s1, e, -u1), at(s0, e, -u0),
             shade(stone, side > 0 ? 0.95f : 0.88f));
    }
    s.quad(at(s0, -ow, -u0), at(s1, -ow, -u1), at(s1, ow, -u1), at(s0, ow, -u0), dark);
    putBoth(out, road.at(s0).pos, s);
  }
  // The parapets' ends.
  if (!trail)
    for (float e : {b.from, b.to})
      for (float side : {-1.0f, 1.0f}) {
        Soup s;
        s.quad(at(e, side * (ow - wallT), 0), at(e, side * ow, 0), at(e, side * ow, wallH), at(e, side * (ow - wallT), wallH), cap);
        putBoth(out, road.at(e).pos, s);
      }
  // Piers between the bays (the ends rest on the banks).
  for (int k = 1; k < bays; k++) {
    float sp = b.from + bay * float(k), th = trail ? 0.22f : 1.1f;
    float top = slab + rise;
    float low = 1e9f;
    for (float o : {-ow, 0.0f, ow})
      for (float ds : {-th, th}) {
        Vector3 p = at(sp + ds, o, 0);
        low = std::min(low, t.heightAt(p.x, p.z) - p.y);
      }
    low -= 0.6f;
    if (low > -top) continue;  // the ground is right under the deck here
    Soup s;
    auto pier = [&](float o0, float o1) {
      s.quad(at(sp - th, o0, -top), at(sp - th, o1, -top), at(sp - th, o1, low), at(sp - th, o0, low), shade(stone, 0.8f));
      s.quad(at(sp + th, o0, -top), at(sp + th, o1, -top), at(sp + th, o1, low), at(sp + th, o0, low), shade(stone, 0.8f));
      s.quad(at(sp - th, o0, -top), at(sp + th, o0, -top), at(sp + th, o0, low), at(sp - th, o0, low), shade(stone, 0.9f));
      s.quad(at(sp - th, o1, -top), at(sp + th, o1, -top), at(sp + th, o1, low), at(sp - th, o1, low), shade(stone, 0.9f));
    };
    if (trail) pier(-ow, -ow + 0.3f), pier(ow - 0.3f, ow);  // a trestle: a post each side
    else pier(-ow, ow);
    putBoth(out, road.at(sp).pos, s);
  }
}

// A village: houses close along both sides of the street, set back a
// little further here and there, with the odd one behind.
void village(const Stretch& st, const Road& road, const Terrain& t, const Biome& B, TiledSoup& soup, std::mt19937& rng) {
  std::uniform_real_distribution<float> u(0, 1);
  const float hw = road.width / 2;
  for (float side : {-1.0f, 1.0f})
    for (float s = st.from + 45 + 10 * u(rng); s < st.to - 45; s += 13 + 9 * u(rng)) {
      if (u(rng) < 0.14f) continue;  // a gap: a garden, a lane
      RoadPoint rp = road.at(s);
      if (rp.hairpin > 0.05f || t.form.bridgeAt(s, 12)) continue;
      for (int row = 0; row < 2; row++) {
        if (row == 1 && u(rng) > 0.3f) break;
        float off = hw + 8.5f + 3.5f * u(rng) + 17 * row;
        Vector3 q = Vector3Add(rp.pos, Vector3Scale(rp.right, side * off));
        if (!t.inside(q.x, q.z, 8) || t.roadDistAt(q.x, q.z) < hw + 7 || t.normalAt(q.x, q.z).y < 0.9f || t.gullyAt(q.x, q.z) > 0.01f) continue;
        float y = 1e9f;
        for (float dx : {-3.5f, 3.5f})
          for (float dz : {-3.0f, 3.0f}) y = std::min(y, t.heightAt(q.x + dx, q.z + dz));
        if (y < t.waterY + 1) continue;
        putModel(soup, B.house.pick(u(rng)), place({q.x, y - 0.2f, q.z}, faceYaw(Vector3Scale(rp.right, -side)) + (u(rng) - 0.5f) * 0.25f), q,
                 0.9f + 0.2f * u(rng));
      }
    }
}
}  // namespace

// A long low model (a row of a crop: +X along it) laid on sloping ground:
// turned along dir and tipped to the land's fall along its length (half
// of it is `half` metres) and across its width, so neither end is left in
// the air or under the ground.
Matrix layAlong(const Terrain& t, Vector3 p, Vector3 dir, float half, float halfWidth) {
  Vector3 side{-dir.z, 0, dir.x};
  auto at = [&](Vector3 d, float k) { return Vector3{p.x + d.x * k, t.heightAt(p.x + d.x * k, p.z + d.z * k), p.z + d.z * k}; };
  Vector3 a = at(dir, half), b = at(dir, -half);
  Vector3 x = Vector3Normalize(Vector3Subtract(a, b));
  Vector3 z = Vector3Normalize(Vector3Subtract(at(side, halfWidth), at(side, -halfWidth)));
  Vector3 y = Vector3Normalize(Vector3CrossProduct(z, x));
  z = Vector3CrossProduct(x, y);
  // Between the ends' height and the middle's, where the land bends.
  float lift = ((a.y + b.y) / 2 - t.heightAt(p.x, p.z)) / 2;
  Matrix m = MatrixIdentity();
  m.m0 = x.x, m.m1 = x.y, m.m2 = x.z;
  m.m4 = y.x, m.m5 = y.y, m.m6 = y.z;
  m.m8 = z.x, m.m9 = z.y, m.m10 = z.z;
  m.m12 = p.x, m.m13 = p.y + lift, m.m14 = p.z;
  return m;
}

void Scenery::upload() {
  UploadQueue q;
  queueUpload(q);
  q.run(0);
}

void Scenery::queueUpload(UploadQueue& q) {
  soup.queueUpload(tiles, q, false);  // full detail is streamed in round the rider
  for (int k = 0; k < 2; k++) part("cloud_" + std::to_string(k)).queueUpload(clouds[k], q);
}

void Scenery::unload() {
  unloadTiles(tiles);
  for (auto& m : clouds) UnloadMesh(m), m = Mesh{};
}

Scenery buildScenery(const Course& c, const Road& road, const Terrain& t, bool trim, float treeDensity) {
  Scenery out;
  TiledSoup& soup = out.soup;
  const uint32_t seed = c.seed + 101;
  const float hw = road.width / 2;
  std::mt19937 rng(seed);
  std::uniform_real_distribution<float> u(0, 1);

  const Biome& B = biome(c.biome);
  const Landform& F = t.form;
  const bool trail = c.bike == Bike::Mtb;
  gPlaced = &out.placed;
  if (trail) trailSurface(road, t, B, soup);
  else roadSurface(road, t, soup);

  auto ground = [&](float x, float z) { return Vector3{x, t.heightAt(x, z), z}; };
  auto clear = [&](float x, float z, float m) { return t.roadDistAt(x, z) > hw + m; };
  auto dry = [&](Vector3 p) { return p.y > t.waterY + 0.6f; };
  auto put = [&](const std::string& name, Matrix m, Vector3 p, float tint = 1, bool sway = false) {
    putModel(soup, name, m, p, tint, sway);
  };

  // Plants and rocks near the road, where the camera rides, are the full
  // models; further off, the same shapes in a few triangles each.
  // A model without a "_far" twin is the same everywhere.
  auto lod = [&](const std::string& name, float x, float z) {
    return t.roadDistAt(x, z) < hw + kFullDetail || !hasPart(name + "_far") ? name : name + "_far";
  };

  // A named route's landmarks keep the trees off their ground.
  std::vector<Vector3> clearings;  // x, z and (in y) the radius
  for (const Landmark& lm : c.plan.landmarks) {
    if (lm.over) continue;
    RoadPoint rp = road.at(lm.at);
    Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, float(lm.side) * (hw + lm.off)));
    clearings.push_back({p.x, lm.pad + 3, p.z});
  }
  // A tree of the biome's kind for this height, unless (on a trail) its
  // trunk or low boughs would be in the rider's way.
  auto plant = [&](Vector3 p, float r, float sc, const std::function<std::string(const std::string&, float, float)>& pick) {
    // (The city stands by the road: its trees are in the parks, the Woods stretches, and beyond.)
    if (B.city && t.roadDistAt(p.x, p.z) < 140 && F.weight(Setting::Woods, t.roadSAt(p.x, p.z)) <= 0) return;
    for (const Scenery::Shrine& sh : out.shrines)  // (not through a temple's roof)
      if (std::hypot(p.x - sh.pos.x, p.z - sh.pos.z) < (sh.pagoda ? 9.0f : 15.0f)) return;
    for (const Vector3& cl : clearings)  // (nor a route's landmark: y is the clearing's radius)
      if (std::hypot(p.x - cl.x, p.z - cl.z) < cl.y) return;
    bool lowland = p.y < t.treeLine - 140 || p.y < t.waterY + 40;
    std::string kind;
    if (B.id == BiomeId::Alpine)
      kind = lowland && r < 0.35f ? "tree_" + std::to_string(int(r * 10) % 3) : "pine_" + std::to_string(int(r * 97) % 3);
    else if (B.id == BiomeId::Rainforest)  // a giant here and there, standing through the canopy
      kind = r < 0.09f ? B.highTrees.pick(std::fmod(r * 13, 1.0f)) : B.trees.pick(std::fmod(r * 7, 1.0f));
    else if (B.id == BiomeId::Coast || B.fjord)  // (the fjord's: broadleaves by the water, pines above)
      kind = p.y < t.waterY + 25 ? B.trees.pick(std::fmod(r * 7, 1.0f)) : B.highTrees.pick(std::fmod(r * 13, 1.0f));
    else
      kind = (lowland ? r < 0.7f : r < 0.3f) ? B.trees.pick(std::fmod(r * 7, 1.0f)) : B.highTrees.pick(std::fmod(r * 13, 1.0f));
    if (p.y > t.treeLine - 30) sc *= 0.75f;  // stunted high up
    if (trail && t.roadDistAt(p.x, p.z) < 9) {
      float d = trailDist(road, t, p.x, p.z), g = girth(kind, sc);
      if (d < kTrailClear + g) return;
      if (d < 12) out.trees.push_back({p, g});
    }
    put(pick(kind, p.x, p.z), place({p.x, p.y - 0.15f, p.z}, r * 6.283f, sc), p, 0.92f + 0.16f * r, true);
  };

  if (B.id == BiomeId::Sakura) out.shrines = shrineSites(c, road, t, seed);

  // Trees: forests in patches, thinning out to nothing at the tree line.
  for (float z = t.minZ; z < t.maxZ; z += 5.5f)
    for (float x = t.minX; x < t.maxX; x += 5.5f) {
      int ix = int(std::lround(x)), iz = int(std::lround(z));
      float px = x + (hash01(ix, iz, seed) - 0.5f) * 5, pz = z + (hash01(ix, iz, seed + 1) - 0.5f) * 5;
      if (!t.inside(px, pz, 2.5f) || (!trail && !clear(px, pz, 3.5f))) continue;
      Vector3 p = ground(px, pz);
      if (!dry(p) || t.normalAt(px, pz).y < 0.6f || t.gullyAt(px, pz) > 0.6f) continue;  // (not in a stream)
      if (B.lavender) {  // not in the rows of lavender and vines
        float edge;
        int crop = fieldAt(px, pz, c.seed, true, &edge);
        if ((crop == 4 || crop == 1) && edge < 0.45f) continue;
      }
      float forest = smoothstep(-0.15f, 0.2f, fbm(px * 0.008f, pz * 0.008f, seed + 2, 3));
      float alt = 1.0f - smoothstep(t.treeLine - 25, t.treeLine, p.y);
      float density = B.forest * (trail ? 1.25f : 1.0f);
      float want = std::min(1.0f, (forest * 0.85f + 0.02f) * density);
      // In the desert, trees only where their roots reach water: thick round an oasis, none on the sand.
      const bool oasis = B.oasis > 0;
      if (oasis) want = 0.5f * smoothstep(t.waterY + B.oasis, t.waterY + B.oasis * 0.5f, p.y);
      // The road's setting here: woods close in on it whatever the
      // patches say; a ridge, a village street and the drop below a
      // balcony road are kept open for the view.
      float rd = t.roadDistAt(px, pz);
      if (rd < 170 && !oasis) {
        const Stretch* st = nullptr;
        float rs = t.roadSAt(px, pz), near = 1 - smoothstep(100, 170, rd);
        if (float w = F.weight(Setting::Woods, rs)) want = std::max(want, 0.78f * w * near);
        else if (float w2 = F.weight(Setting::Ridge, rs) + F.weight(Setting::Village, rs)) want *= 1 - 0.8f * w2 * near;
        else if (float w3 = F.weight(Setting::Balcony, rs, &st)) {
          RoadPoint rp = road.at(rs);
          float lat = (px - rp.pos.x) * rp.right.x + (pz - rp.pos.z) * rp.right.z;
          if (lat * float(st->side) < 0) want *= 1 - 0.7f * w3 * near;
        }
      }
      if (t.volcano.in(px, pz) > 0.34f) want = 0;  // bare lava up the cone
      if (hash01(ix, iz, seed + 3) > want * alt * treeDensity) continue;
      float r = hash01(ix, iz, seed + 4), sc = 0.75f + 0.6f * hash01(ix, iz, seed + 5);
      // A closed canopy looks the same from far off with fewer, wider crowns: it keeps the jungle inside the budget.
      if (B.id == BiomeId::Rainforest && t.roadDistAt(px, pz) >= hw + kFullDetail) {
        if (hash01(ix, iz, seed + 41) > 0.55f) continue;
        sc *= 1.3f;
      }
      plant(p, r, sc, lod);
    }

  // Singletrack runs through the trees, not past them: more of them right
  // beside it wherever there's forest, and in the woods a wall of trunks
  // a couple of metres either side, with ferns, grass, stumps and stones
  // crowding the worn line.
  if (trail) {
    std::mt19937 trng(seed + 555);
    auto woodsAt = [&](float s) { return F.weight(Setting::Woods, s); };
    auto openAt = [&](float s) { return F.weight(Setting::Ridge, s) + F.weight(Setting::Village, s); };
    auto forestAt = [&](float x, float z) {
      return smoothstep(-0.15f, 0.2f, fbm(x * 0.008f, z * 0.008f, seed + 2, 3)) * std::min(1.0f, B.forest);
    };
    auto full = [](const std::string& name, float, float) { return name; };
    for (float s = road.first() + 3; s < road.last() - 3; s += 1.25f)
      for (float side : {-1.0f, 1.0f}) {
        float r0 = u(trng), r1 = u(trng), r2 = u(trng), r3 = u(trng);
        if (F.bridgeAt(s, 3)) continue;
        RoadPoint rp = road.at(s);
        float off = kTrailClear + 0.3f + 6.5f * r1 * r1;
        float px = rp.pos.x + rp.right.x * side * off, pz = rp.pos.z + rp.right.z * side * off;
        if (!t.inside(px, pz, 2.5f)) continue;
        Vector3 p = ground(px, pz);
        if (!dry(p) || t.normalAt(px, pz).y < 0.6f || t.gullyAt(px, pz) > 0.6f) continue;
        float alt = 1.0f - smoothstep(t.treeLine - 25, t.treeLine, p.y);
        float want = std::max(0.16f * forestAt(px, pz), 0.5f * woodsAt(s)) * (1 - 0.8f * openAt(s));
        if (r0 > want * alt * treeDensity) continue;
        plant(p, r2, 0.75f + 0.6f * r3, full);
      }

    // Green things where the grass is green; dry grass on sand, snow and rock.
    const bool lush = !B.snowy && !B.terraces && B.grassA.g > B.grassA.r;
    const std::string fern = B.id == BiomeId::Autumn ? "bracken_" : "fern_", tuft = lush ? "tuft_" : "drygrass_";
    const float thin = std::min(1.0f, treeDensity);
    for (float s = road.first() + 2; s < road.last() - 2; s += 0.8f)
      for (float side : {-1.0f, 1.0f}) {
        float r0 = u(trng), r1 = u(trng), r2 = u(trng), r3 = u(trng);
        if (F.bridgeAt(s, 1.5f)) continue;
        RoadPoint rp = road.at(s);
        float off = 0.5f + 2.6f * r1 * r1;
        float px = rp.pos.x + rp.right.x * side * off, pz = rp.pos.z + rp.right.z * side * off;
        if (!t.inside(px, pz, 2.5f)) continue;
        float woody = std::max(woodsAt(s), forestAt(px, pz));
        if (r0 > (0.34f + 0.36f * woody) * thin) continue;
        Vector3 p = ground(px, pz);
        if (!dry(p) || t.gullyAt(px, pz) > 0.6f) continue;
        if (trailDist(road, t, px, pz) < 0.45f) continue;  // (another leg of the trail)
        bool onObstacle = false;
        for (const Obstacle& o : c.obstacles) onObstacle |= s > o.at - 1 && s < o.at + o.length + 1 && off < kObstacleHalf + 0.5f;
        if (onObstacle) continue;
        // A berm's face is bare.
        if (rp.hairpin > 0.1f && side * float(rp.outside) > 0 && off < 2.2f) continue;
        std::string name;
        float sc = 0.9f + 0.7f * r3;
        int v = int(r3 * 977) % 2;
        if (lush && r2 < 0.62f * woody) name = fern + std::to_string(v);
        else if (r2 < 0.86f) name = tuft + std::to_string(v), sc *= 0.8f + 0.5f * (1 - woody);
        else if (r2 < 0.93f) {
          // A stone: the few-triangle one does, at this size.
          name = B.rocks.pick(r3), sc = 0.12f + 0.2f * r3, p.y -= 0.04f;
          if (hasPart(name + "_far")) name += "_far";
        }
        else if (off < 1.4f) continue;
        else if (r2 < 0.965f && lush) name = "bush_" + std::to_string(v), sc = 0.5f + 0.4f * r3;
        else if (r2 < 0.985f && woody > 0.4f && !B.terraces) name = "stump", sc = 0.7f + 0.5f * r3;
        else continue;
        // (Too small to need a far stand-in.)
        soup.at(p).append(part(name), place(p, r1 * 40, sc), 0.92f + 0.16f * r0, false);
        out.undergrowth++;
      }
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
      put(lod(B.rocks.pick(std::fmod(r * 31, 1.0f)), px, pz), place({p.x, p.y - 0.2f, p.z}, r * 6.283f, 0.5f + 1.8f * r * r), p);
    }

  // Flowers on the verges, a bush now and then.
  for (float z = t.minZ; z < t.maxZ; z += 4)
    for (float x = t.minX; x < t.maxX; x += 4) {
      int ix = int(x), iz = int(z);
      float px = x + (hash01(ix, iz, seed + 10) - 0.5f) * 3.5f, pz = z + (hash01(ix, iz, seed + 11) - 0.5f) * 3.5f;
      if (!t.inside(px, pz, 2) || !clear(px, pz, 1.8f)) continue;
      if (treeDensity < 1 && hash01(ix, iz, seed + 13) > treeDensity) continue;  // Low: thinner
      Vector3 p = ground(px, pz);
      if (!dry(p) || t.normalAt(px, pz).y < 0.8f || (p.y > t.treeLine + 15 && !B.heath && !B.snowy)) continue;
      if (t.gullyAt(px, pz) > 0.6f) continue;
      float verge = 1 - smoothstep(hw + 2, hw + 25, t.roadDistAt(px, pz));
      float r = hash01(ix, iz, seed + 12);
      if (B.id == BiomeId::Alpine) {
        if (r < 0.006f + 0.13f * verge)
          put(lod("flowers_" + std::to_string(int(r * 1000) % 2), px, pz), place(p, r * 40, 1.2f), p);
        else if (r > 0.965f)
          put(lod("bush_" + std::to_string(int(r * 1000) % 2), px, pz), place(p, r * 40, 0.8f + r), p, 1, true);
        continue;
      }
      // Other biomes: their own ground cover, thicker for heather and scrub,
      // sparse for the odd things (toadstools, sledges, hay bales).
      const bool ferns = B.cover.name == "junglefern";
      bool carpet = B.heath || B.cover.name == "scrub" || B.cover.name == "marram" || ferns || B.cover.name == "savgrass" ||
                    B.cover.name == "lupin" || B.cover.name == "poppy" || B.cover.name == "azalea";
      float want = carpet ? 0.015f + 0.08f * verge + (B.heath || ferns ? 0.08f : 0.03f) : 0.002f + 0.012f * verge;
      if (B.cover.name == "haybale" && verge > 0.3f) want = 0;  // in the fields, not the verge
      if (B.cover.empty()) want = 0;
      if (r < want) {
        float sc = B.cover.name == "haybale" ? 1.0f : 0.8f + 0.6f * std::fmod(r * 97, 1.0f);
        put(lod(B.cover.pick(std::fmod(r * 1000, 1.0f)), px, pz), place(p, r * 40, sc), p, 1, carpet);
      } else if (r > 0.985f && !B.snowy && !B.terraces && !B.dunes && !B.city) {
        put(lod("bush_" + std::to_string(int(r * 1000) % 2), px, pz), place(p, r * 40, 0.8f + r), p, 1, true);
      }
    }

  // Hamlets by the road: a chalet or three on level ground, cows nearby.
  for (float s = 250 + 400 * u(rng); s < c.length - 100; s += 900 + 900 * u(rng)) {
    RoadPoint rp = road.at(s);
    float side = u(rng) < 0.5f ? -1.0f : 1.0f;
    int houses = 1 + int(u(rng) * 3);
    for (int k = 0; k < houses; k++) {
      Vector3 q = Vector3Add(rp.pos, Vector3Add(Vector3Scale(rp.right, side * (hw + 12 + 8 * u(rng))),
                                                Vector3Scale(rp.forward, (k - houses / 2.0f) * 14)));
      if (!t.inside(q.x, q.z, 8) || !clear(q.x, q.z, 8) || t.normalAt(q.x, q.z).y < 0.82f || t.gullyAt(q.x, q.z) > 0.01f) continue;
      float y = 1e9f;
      for (float dx : {-3.5f, 3.5f})
        for (float dz : {-3.0f, 3.0f}) y = std::min(y, t.heightAt(q.x + dx, q.z + dz));
      if (y < t.waterY + 1 || (y > t.treeLine && !B.heath)) continue;
      put(B.house.pick(u(rng)), place({q.x, y - 0.2f, q.z}, faceYaw(Vector3Scale(rp.right, -side)) + (u(rng) - 0.5f) * 0.3f), q);
    }
    if (B.animal.empty()) continue;
    for (int k = 0; k < 5; k++) {
      Vector3 q = Vector3Add(rp.pos, Vector3Add(Vector3Scale(rp.right, -side * (hw + 12 + 30 * u(rng))),
                                                Vector3Scale(rp.forward, (u(rng) - 0.5f) * 60)));
      if (!t.inside(q.x, q.z, 3) || !clear(q.x, q.z, 4) || t.normalAt(q.x, q.z).y < 0.85f || t.gullyAt(q.x, q.z) > 0.3f) continue;
      Vector3 p = ground(q.x, q.z);
      if (dry(p) && (p.y < t.treeLine - 20 || B.heath)) put(B.animal.pick(u(rng)), place(p, u(rng) * 6.283f, B.animalScale), p);
    }
  }

  // Villages along their streets, and a bridge over every stream.
  for (const Stretch& st : F.stretches)
    if (st.kind == Setting::Village) village(st, road, t, B, soup, rng);
  for (const Bridge& b : F.bridges) bridgeOver(b, road, t, B, trail, soup);

  // A named route's stage: its landmarks, its runs of things along the
  // road, the banner it starts under and the finish line with its crowd.
  if (c.plan.on) {
    const Curation& plan = c.plan;
    for (const Landmark& lm : plan.landmarks) {
      if (!hasPart(lm.model)) continue;
      RoadPoint rp = road.at(lm.at);
      if (lm.over) {
        put(lm.model, place(rp.pos, faceYaw(rp.right) + lm.turn * DEG2RAD, lm.scale), rp.pos);
        continue;
      }
      Vector3 q = Vector3Add(rp.pos, Vector3Scale(rp.right, float(lm.side) * (hw + lm.off)));
      if (!t.inside(q.x, q.z, 4)) continue;
      // On the lowest of the ground under it, so no corner hangs in the air.
      float y = t.heightAt(q.x, q.z);
      for (int j = 0; j < 6; j++) y = std::min(y, t.heightAt(q.x + 0.5f * lm.pad * std::cos(j * 1.047f), q.z + 0.5f * lm.pad * std::sin(j * 1.047f)));
      put(lm.model, place({q.x, y - 0.15f, q.z}, faceYaw(Vector3Scale(rp.right, -float(lm.side))) + lm.turn * DEG2RAD, lm.scale), q);
    }
    for (const PropRow& row : plan.rows) {
      if (row.models.empty() || row.every <= 0) continue;
      int k = 0;
      for (float s = row.from; s <= row.to; s += row.every)
        for (int side : {-1, 1}) {
          if ((row.side != 0 && side != row.side) || (row.over && side > 0)) continue;
          const std::string& name = row.models[size_t(k++) % row.models.size()];
          float at = s + (u(rng) - 0.5f) * 2 * row.jitter;
          RoadPoint rp = road.at(at);
          float size = row.scale * (1 + (u(rng) - 0.5f) * 2 * row.vary);
          if (row.over) {
            if (hasPart(name) && !F.bridgeAt(at, 3) && rp.hairpin < 0.05f) put(name, place(rp.pos, faceYaw(rp.right) + row.turn * DEG2RAD, size), rp.pos);
            continue;
          }
          Vector3 q = Vector3Add(rp.pos, Vector3Scale(rp.right, float(side) * (hw + row.off + u(rng) * row.jitter)));
          if (!hasPart(name) || !t.inside(q.x, q.z, 3) || F.bridgeAt(at, 3) || !clear(q.x, q.z, std::min(row.off, 0.3f))) continue;
          Vector3 p = ground(q.x, q.z);
          if (!dry(p)) continue;
          Vector3 in = Vector3Scale(rp.right, -float(side));
          float yaw = row.face == PropRow::Road ? faceYaw(in) : row.face == PropRow::Away ? faceYaw(Vector3Negate(in))
                    : row.face == PropRow::Along ? alongYaw(rp.forward) : u(rng) * 6.283f;
          put(row.plant ? lod(name, q.x, q.z) : name, place({p.x, p.y - (row.plant ? 0.15f : 0.05f), p.z}, yaw + row.turn * DEG2RAD, size), p, 1, row.plant);
        }
    }
    if (plan.start && hasPart("route_start")) {
      RoadPoint rp = road.at(8);
      put("route_start", place(rp.pos, faceYaw(rp.right), trail ? 0.42f : 1.0f), rp.pos);
    }
    if (plan.finish >= 0) {
      const float fin = std::min(plan.finish, c.length - 2);
      RoadPoint rp = road.at(fin);
      if (hasPart("route_finish")) put("route_finish", place(rp.pos, faceYaw(rp.right), trail ? 0.42f : 1.0f), rp.pos);
      // The crowd: thicker towards the line, behind barriers on a road.
      for (float s = std::max(5.0f, fin - 160); s < fin + 14; s += 1.1f) {
        float near = smoothstep(fin - 160, fin - 30, s);
        for (int side = -1; side <= 1; side += 2) {
          if (u(rng) > 0.12f + 0.7f * near) continue;
          RoadPoint q = road.at(s);
          if (F.bridgeAt(s, 2)) continue;
          Vector3 p = Vector3Add(Vector3Add(q.pos, Vector3Scale(q.right, float(side) * (hw + (trail ? 1.3f : 1.5f) + u(rng) * (1 + 2.2f * near)))),
                                 Vector3Scale(q.forward, (u(rng) - 0.5f) * 0.8f));
          p.y = t.heightAt(p.x, p.z);
          static const int kFans[] = {0, 1, 2, 4, 5, 0, 1, 2, 4, 5, 0, 1, 2, 4, 5, 3};
          put("fan_" + std::to_string(kFans[int(u(rng) * 16) % 16]),
              place(p, alongYaw(Vector3Scale(q.right, float(-side))) + (u(rng) - 0.5f) * 0.8f, 0.95f + 0.12f * u(rng)), p);
        }
      }
      if (!trail)
        for (float s = fin - 72; s <= fin + 12; s += 4)
          for (int side = -1; side <= 1; side += 2) {
            RoadPoint q = road.at(s);
            Vector3 p = Vector3Add(q.pos, Vector3Scale(q.right, float(side) * (hw + 0.7f)));
            p.y = q.pos.y - 0.05f;
            put("barrier", place(p, alongYaw(q.forward)), p);
          }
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
        // (Over singletrack, a small one: just wide enough to ride through.)
        put(seg.effort ? "gantry_red" : "gantry_blue", place(rp.pos, faceYaw(rp.right), trail ? 0.42f : 1.0f), rp.pos);
      }
      prevEffort = seg.effort;
      a += seg.length;
    }
  }

  // Armco round the outside of every hairpin.
  for (size_t i = 0; i < road.pts.size(); i += 4) {
    const RoadPoint& rp = road.pts[i];
    if (rp.hairpin < 0.55f || rp.outside == 0) continue;
    // (A trail's berm is banked up outside the worn line: its boards hold the top of it.)
    Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, float(rp.outside) * (trail ? 1.15f : hw + 0.7f)));
    if (!t.inside(p.x, p.z, 2)) continue;
    p.y = rp.pos.y - 0.05f;
    if (trail) {
      if (i % 8) continue;  // a timber edge every other few metres round the berm
      p.y += 0.42f * rp.hairpin;
      put("bermboard", place(p, alongYaw(rp.forward)), p);
    } else {
      put("barrier", place(p, alongYaw(rp.forward)), p);
    }
  }

  // A climb gets its kilometre stones, fans, camper vans, marmots and arch.
  if (c.isClimb()) {
    const float top = c.summitAt();
    for (int k = 1; k <= 9; k++) {
      float s = top - 1000.0f * k;
      if (s < 5) break;
      RoadPoint rp = road.at(s);
      // (On a bridge, the stone stands on the deck's edge.)
      Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, hw + (F.bridgeAt(s, 2) ? 0.3f : 0.9f)));
      p.y = F.bridgeAt(s, 2) ? rp.pos.y : std::min(t.heightAt(p.x, p.z), rp.pos.y);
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
    for (int g = 0; g < (B.id == BiomeId::Alpine ? 3 : 0); g++) {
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

  biomeExtras(c, road, t, B, soup, seed, out.herds, out.shrines);
  if (B.falls) out.falls = waterfalls(c, road, t, B, soup, seed);
  if (trail) trailFurniture(c, road, t, B, soup, seed);
  if (trail) trailObstacles(c, road, t, B, soup);

  // Clouds drifting across the block.
  for (int k = 0; k < B.clouds; k++) {
    Scenery::Cloud cl;
    cl.kind = k % 2;
    float lo = t.waterY + 60, hi = std::max(t.peakY + 30, lo + 80);
    cl.pos = {t.minX + (t.maxX - t.minX) * u(rng), lo + (hi - lo) * u(rng), t.minZ + (t.maxZ - t.minZ) * u(rng)};
    cl.scale = 1.6f + 2.2f * u(rng);
    cl.yaw = u(rng) * 6.283f;
    cl.speed = 0.6f + 0.8f * u(rng);
    out.cloudList.push_back(cl);
  }
  // The budget: full detail out from the road as far as it fits.
  if (trim) out.nearReach = soup.trimNear(kNearBudget, kNearReachMin, kNearReach, [&](float x, float z) { return t.roadDistAt(x, z); });
  (void)hex;
  gPlaced = nullptr;
  return out;
}
