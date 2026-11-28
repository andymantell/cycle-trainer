#include "sheet.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <sstream>
#include <vector>

#include "meshes.h"
#include "profile.h"
#include "raymath.h"
#include "ride.h"
#include "rider.h"

namespace {
// The whole set, in rows of things of about the same size.
const char* kAll =
    "pine_0,pine_1,pine_2,tree_0,tree_1,tree_2,chalet;"
    "rock_0,rock_1,rock_2,bush_0,bush_1,cow,camper,barrier;"
    "fan_0,fan_1,fan_2,fan_3,fan_4,fan_5,rider,marker_3,marmot,flowers_0,flowers_1;"
    "summit_arch,gantry_red,gantry_blue,cloud_0,cloud_1";

struct Box {
  Vector3 lo{FLT_MAX, FLT_MAX, FLT_MAX}, hi{-FLT_MAX, -FLT_MAX, -FLT_MAX};
  void add(Vector3 p) { lo = Vector3Min(lo, p), hi = Vector3Max(hi, p); }
};
Box boundsOf(const Soup& s) {
  Box b;
  for (auto& p : s.pos) b.add(p);
  return b;
}
std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> out;
  std::stringstream ss(s);
  for (std::string item; std::getline(ss, item, sep);)
    if (!item.empty()) out.push_back(item);
  return out;
}
}  // namespace

void modelSheet(Renderer& renderer, const std::string& models, float yawDeg, float pitchDeg, float zoom,
                const std::string& out) {
  Soup soup;
  Box all;
  std::vector<Vector3> riders, bikers;
  float z = 0;
  for (auto& row : split(models.empty() ? kAll : models, ';')) {
    // Lay the row out along X, each model given the room it needs.
    std::vector<std::string> names = split(row, ',');
    float x = 0, depth = 0;
    std::vector<std::pair<std::string, float>> placed;
    for (auto& n : names) {
      bool person = n == "rider" || n == "mtb";
      Box b = person ? Box{{-0.9f, 0, -0.3f}, {0.9f, 1.8f, 0.3f}} : boundsOf(part(n));
      float half = std::max((b.hi.x - b.lo.x) / 2, 0.5f) + 0.5f;
      x += half;
      placed.push_back({n, x - (b.hi.x + b.lo.x) / 2});
      x += half;
      depth = std::max(depth, b.hi.z - b.lo.z);
    }
    z += depth / 2 + 0.6f;
    for (auto& [n, px] : placed) {
      Vector3 p{px - x / 2, 0, z};
      if (n == "rider" || n == "mtb") {
        (n == "rider" ? riders : bikers).push_back(p);
        all.add({p.x - 0.9f, 0, p.z}), all.add({p.x + 0.9f, 1.8f, p.z});
        continue;
      }
      const Soup& s = part(n);
      size_t first = soup.pos.size();
      soup.append(s, MatrixTranslate(p.x, p.y, p.z));
      for (size_t i = first; i < soup.pos.size(); i++) all.add(soup.pos[i]);
    }
    z += depth / 2 + 0.6f;
  }
  const Color lawn{124, 176, 88, 255};
  soup.quad({-400, 0, -400}, {-400, 0, 400}, {400, 0, 400}, {400, 0, -400}, lawn);
  Mesh mesh = soup.upload();

  Rider rider, biker;
  if (!riders.empty()) rider.load(kJerseys[0], Bike::Road);
  if (!bikers.empty()) biker.load(kJerseys[2], Bike::Mtb);
  Ride ride;
  ride.crank = 1.1f;
  ride.wheel = 0.4f;

  Camera3D cam{};
  cam.up = {0, 1, 0};
  cam.fovy = 18;
  cam.projection = CAMERA_PERSPECTIVE;
  cam.target = Vector3Scale(Vector3Add(all.lo, all.hi), 0.5f);
  float radius = Vector3Distance(all.lo, all.hi) / 2;
  float dist = radius / std::tan(cam.fovy * DEG2RAD / 2) * 0.85f * zoom;
  float yaw = yawDeg * DEG2RAD, pitch = pitchDeg * DEG2RAD;
  cam.position = Vector3Add(cam.target, {dist * std::sin(yaw) * std::cos(pitch), dist * std::sin(pitch),
                                         dist * std::cos(yaw) * std::cos(pitch)});
  Light light;
  Lens lens;
  lens.bandHalf = 2;  // no tilt-shift blur: the whole sheet sharp
  for (int frame = 0; frame < 3; frame++) {
    BeginDrawing();
    renderer.frame(cam, cam.target, radius * 2.6f, light, lens, 0, [&](Material& m, Pass) {
      DrawMesh(mesh, m, MatrixIdentity());
      for (auto& p : riders) rider.draw(m, MatrixTranslate(p.x, p.y + 0.03f, p.z), ride);
      for (auto& p : bikers) biker.draw(m, MatrixTranslate(p.x, p.y + 0.03f, p.z), ride);
    });
    EndDrawing();
  }
  TakeScreenshot(out.c_str());
  UnloadMesh(mesh);
  if (!riders.empty()) rider.unload();
  if (!bikers.empty()) biker.unload();
}
