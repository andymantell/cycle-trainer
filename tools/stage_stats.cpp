// How much geometry the game's stages make and what a frame draws of it,
// without a window. Builds the first stages of each kind of ride, in each
// biome, on each bike, and prints vertex counts: the most a stage has on
// the GPU at once, and what the riding camera and the zoomed-out view
// (fly-out, overview, menus) would draw in a frame, scene and shadow
// passes together. "before" is the same stage the old way: all of it
// uploaded in full, and full detail drawn at every distance.
//
//   ./build/stage_stats [stages per ride, default 1] [seed, default 7]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "biome.h"
#include "profile.h"
#include "raymath.h"
#include "stage.h"
#include "view.h"

namespace {

struct Count {
  long ride = 0, block = 0;  // vertices a frame draws, riding and zoomed out
  long resident = 0;         // the most full detail streamed in at once, riding the stage
};

// The riding camera at distance s along the road (as main.cpp's rig puts
// it at zoom 1): 100 m off, from the side, looking down 36 degrees.
Camera3D ridingCamera(const Stage& st, float s) {
  RoadPoint rp = st.road.at(s);
  Vector3 dir = Vector3Normalize(Vector3Subtract(rp.right, Vector3Scale(rp.forward, 0.4f)));
  float pitch = 36 * DEG2RAD, d = 100;
  Camera3D c{};
  c.target = Vector3Lerp(rp.pos, st.road.at(s + 12).pos, 0.35f);
  c.target.y += 1;
  c.position = Vector3Add(c.target, {dir.x * d * std::cos(pitch), d * std::sin(pitch), dir.z * d * std::cos(pitch)});
  c.up = {0, 1, 0};
  c.fovy = 18;
  c.projection = CAMERA_PERSPECTIVE;
  return c;
}

Camera3D blockCamera(const Stage& st) {
  const Terrain& t = *st.terrain;
  Vector3 centre{(t.minX + t.maxX) / 2, (t.baseY + t.peakY) / 2, (t.minZ + t.maxZ) / 2};
  float size = std::max(t.maxX - t.minX, t.maxZ - t.minZ), d = size * 2.5f, yaw = 25 * DEG2RAD, pitch = 42 * DEG2RAD;
  Camera3D c{};
  c.target = centre;
  c.position = Vector3Add(centre, {d * std::sin(yaw) * std::cos(pitch), d * std::sin(pitch), -d * std::cos(yaw) * std::cos(pitch)});
  c.up = {0, 1, 0};
  c.fovy = 18;
  c.projection = CAMERA_PERSPECTIVE;
  return c;
}

// The renderer's shadow camera for a view.
Matrix shadowViewProj(Vector3 centre, float extent, Vector3 sunDir) {
  Camera3D sun{};
  float back = std::max(700.0f, extent * 1.2f);
  sun.target = centre;
  sun.position = Vector3Add(centre, Vector3Scale(Vector3Normalize(sunDir), back));
  sun.up = {0, 1, 0};
  sun.fovy = extent;
  sun.projection = CAMERA_ORTHOGRAPHIC;
  return viewProjOf(sun, 1.0f, 1.0, back * 2.2);
}

// What one frame draws, scene pass plus shadow pass, the way drawStage
// in main.cpp does. old: the way it was before far stand-ins (full detail
// at every distance; the view culling was already there).
long frame(const Stage& st, const std::vector<Tile>& land, const std::vector<Tile>& props, const Camera3D& cam,
           float radius, float shadowExtent, bool old) {
  TileView v;
  v.target = cam.target;
  v.viewRadius = radius;
  v.eye = cam.position;
  v.camViewProj = viewProjOf(cam, 16.0f / 9.0f);
  v.forceNear = old;
  v.viewProj = v.camViewProj;
  long n = drawnVertices(land, v, false) + drawnVertices(props, v, true);
  v.shadow = true;
  v.viewProj = shadowViewProj(cam.target, shadowExtent, biome(st.course.biome).light.sunDir);
  return n + drawnVertices(land, v, false) + drawnVertices(props, v, true);
}

Count frames(const Stage& st, bool old) {
  std::vector<Tile> land = st.terrain->layout(), props = st.scenery.soup.layout();
  Count c;
  // Riding: the busiest of several points along the stage.
  for (int k = 1; k < 10; k++) {
    Camera3D cam = ridingCamera(st, st.course.length * float(k) / 10);
    float radius = Vector3Distance(cam.position, cam.target) * 0.55f + 120;
    c.ride = std::max(c.ride, frame(st, land, props, cam, radius, 180, old));
  }
  // Full detail on the GPU riding along (Stage::streamNear's rule).
  for (float s = 0; s <= st.course.length; s += 50) {
    Vector3 f = st.road.at(s).pos;
    long n = 0;
    for (auto& t : props) {
      float dx = std::max({t.box.min.x - f.x, 0.0f, f.x - t.box.max.x}), dz = std::max({t.box.min.z - f.z, 0.0f, f.z - t.box.max.z});
      if (std::sqrt(dx * dx + dz * dz) < kStreamIn) n += t.mesh.vertexCount;
    }
    c.resident = std::max(c.resident, n);
  }
  const Terrain& t = *st.terrain;
  c.block = frame(st, land, props, blockCamera(st), 1e9f, std::max(t.maxX - t.minX, t.maxZ - t.minZ) * 1.4f, old);
  return c;
}

}  // namespace

int main(int argc, char** argv) {
  int perRide = argc > 1 ? std::atoi(argv[1]) : 1;
  unsigned seed = argc > 2 ? unsigned(std::atoi(argv[2])) : 7;
  preloadParts();
  const char* modes[] = {"climb", "rolling", "intervals", "random"};
  struct Totals {
    long stage = 0, ride = 0, block = 0, worstStage = 0, worstRide = 0, worstBlock = 0;
    void add(long s, Count c) {
      stage += s, ride += c.ride, block += c.block;
      worstStage = std::max(worstStage, s), worstRide = std::max(worstRide, c.ride), worstBlock = std::max(worstBlock, c.block);
    }
  } before, after;
  int n = 0;
  std::printf("vertices: per stage on the GPU, and drawn per frame riding / zoomed out (scene + shadow)\n");
  std::printf("%-10s %-4s %-8s %2s | %9s %9s %9s | %9s %9s %9s %5s\n", "ride", "bike", "biome", "#", "before", "riding",
              "zoomed", "after", "riding", "zoomed", "reach");
  for (int card = 0; card < 4; card++)
    for (int bike = 0; bike < 2; bike++)
      for (int b = 0; b < kBiomeCount; b++) {
        WorkoutSpec spec = defaultSpec(cardMode(card));
        spec.seed = seed;
        spec.bike = bike;
        spec.scenery = b + 1;
        Journey j(spec, false);
        for (int i = 0; i < perRide; i++) {
          Course course = j.nextCourse();
          auto old = buildStage(course, i, false);
          auto now = buildStage(course, i, true);
          long so = long(old->terrain->vertexCount() + old->scenery.soup.nearVertexCount());
          Count co = frames(*old, true), cn = frames(*now, false);
          // On the GPU now: the land, the far layer, and the full detail round the rider.
          long sn = long(now->terrain->vertexCount() + now->scenery.soup.farVertexCount()) + cn.resident;
          std::printf("%-10s %-4s %-8s %2d | %9ld %9ld %9ld | %9ld %9ld %9ld %5.0f\n", modes[card], bike ? "mtb" : "road",
                      biome(BiomeId(b)).key, i + 1, so, co.ride, co.block, sn, cn.ride, cn.block, now->scenery.nearReach);
          std::fflush(stdout);
          before.add(so, co), after.add(sn, cn), n++;
        }
      }
  auto line = [n](const char* name, const Totals& t) {
    std::printf("%-7s per stage avg %5.2fM worst %5.2fM | riding frame avg %5.2fM worst %5.2fM | zoomed-out frame avg %5.2fM worst %5.2fM\n",
                name, t.stage / n / 1e6, t.worstStage / 1e6, t.ride / n / 1e6, t.worstRide / 1e6, t.block / n / 1e6,
                t.worstBlock / 1e6);
  };
  std::printf("%d stages (vertices; triangles are a third)\n", n);
  line("before", before);
  line("after", after);
}
