// Cycle trainer: climb a mountain on a smart trainer.
//
//   trainer [course.json] [--shot out.png --secs N] [--start metres]
//           [--view follow|overview|intro] [--size WxH]
//
// Keys: Up/Down power, O overview, mouse wheel zoom, Space pause,
// R restart, F fullscreen, F1 frame rate.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "course.h"
#include "hud.h"
#include "noise.h"
#include "raylib.h"
#include "raymath.h"
#include "renderer.h"
#include "ride.h"
#include "rider.h"
#include "rlgl.h"
#include "road.h"
#include "scenery.h"
#include "terrain.h"

namespace {

struct Args {
  std::string course = std::string(TRAINER_ROOT) + "/courses/col_des_marmottes.json";
  std::string shot;
  float secs = 0, start = 0, zoom = 1;
  std::string view = "intro";
  int w = 1280, h = 720;
};

Args parse(int argc, char** argv) {
  Args a;
  for (int i = 1; i < argc; i++) {
    std::string s = argv[i];
    auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (s == "--shot") a.shot = next(), a.view = "follow";
    else if (s == "--secs") a.secs = std::stof(next());
    else if (s == "--start") a.start = std::stof(next());
    else if (s == "--view") a.view = next();
    else if (s == "--zoom") a.zoom = std::stof(next());
    else if (s == "--size") std::sscanf(next().c_str(), "%dx%d", &a.w, &a.h);
    else a.course = s;
  }
  if (!a.shot.empty() && a.w == 1280) a.w = 1920, a.h = 1080;
  return a;
}

// Where the camera sits relative to what it looks at: in front of the
// mountain face (-Z), high, turned a little so the slope reads in depth.
Vector3 cameraOffset(float dist, float yawDeg, float pitchDeg) {
  float yaw = yawDeg * DEG2RAD, pitch = pitchDeg * DEG2RAD;
  return {dist * std::sin(yaw) * std::cos(pitch), dist * std::sin(pitch), -dist * std::cos(yaw) * std::cos(pitch)};
}

}  // namespace

int main(int argc, char** argv) {
  Args args = parse(argc, argv);
  bool shotMode = !args.shot.empty();
  SetConfigFlags(FLAG_MSAA_4X_HINT | (shotMode ? 0 : FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT));
  InitWindow(args.w, args.h, "Cycle Trainer");
  SetTargetFPS(60);
  rlSetClipPlanes(1.0, 8000.0);

  Course course = loadCourse(args.course);
  Road road = buildRoad(course);
  Terrain terrain(course, road);
  Scenery scenery = buildScenery(course, road, terrain);
  Rider rider;
  rider.load();
  Hud hud;
  hud.load();
  Renderer renderer;
  renderer.init(GetScreenWidth(), GetScreenHeight());
  Light light;
  Lens lens;

  Ride ride;
  ride.s = args.start;
  ride.v = 4.5f;
  ride.cadence = 85;
  FakeTrainer fake;
  bool paused = false, overview = args.view == "overview", showFps = false;
  float zoom = args.zoom, clock = 0;
  float intro = args.view == "intro" ? 0.0f : 1.0f;

  Vector3 blockCentre{(terrain.minX + terrain.maxX) / 2, (terrain.baseY + terrain.peakY) / 2,
                      (terrain.minZ + terrain.maxZ) / 2};
  float blockSize = std::max(terrain.maxX - terrain.minX, terrain.maxZ - terrain.minZ);
  Camera3D cam{};
  cam.up = {0, 1, 0};
  cam.fovy = 18;
  cam.projection = CAMERA_PERSPECTIVE;
  Vector3 smoothTarget = road.at(ride.s).pos;

  // In shot mode, ride the first N seconds without drawing.
  if (shotMode)
    for (float t = 0; t < args.secs; t += 1.0f / 60) {
      ride.step(course, fake.watts(course, ride), 1.0f / 60);
      clock += 1.0f / 60;
    }

  int frames = 0;
  while (!WindowShouldClose()) {
    float dt = shotMode ? 1.0f / 60 : std::min(GetFrameTime(), 0.05f);
    if (IsKeyPressed(KEY_UP)) fake.target += 10;
    if (IsKeyPressed(KEY_DOWN)) fake.target = std::max(0.0f, fake.target - 10);
    if (IsKeyPressed(KEY_O)) overview = !overview;
    if (IsKeyPressed(KEY_SPACE)) paused = !paused;
    if (IsKeyPressed(KEY_F1)) showFps = !showFps;
    if (IsKeyPressed(KEY_F)) ToggleFullscreen();
    if (IsKeyPressed(KEY_R)) ride = Ride{}, ride.v = 4.5f;
    zoom = Clamp(zoom * std::pow(0.9f, GetMouseWheelMove()), 0.35f, 4.0f);
    if (!paused && !shotMode) {
      ride.step(course, fake.watts(course, ride), dt);
      clock += dt;
    }
    intro = std::min(1.0f, intro + dt / 6.0f);

    // Camera: follow the rider, looking a little ahead, or take in the block.
    Matrix bike = rider.pose(road, course, ride);
    Vector3 riderPos{bike.m12, bike.m13, bike.m14};
    Vector3 ahead = road.at(ride.s + 12).pos;
    Vector3 followTarget = Vector3Lerp(riderPos, ahead, 0.35f);
    followTarget.y += 1.0f;
    if (frames == 0 || shotMode) smoothTarget = followTarget;
    smoothTarget = Vector3Lerp(smoothTarget, followTarget, 1 - std::exp(-dt * 3.0f));
    float followDist = 125 * zoom, overDist = blockSize * 3.5f;
    float blend = overview ? 0.0f : smoothstep(0.0f, 1.0f, intro);
    Vector3 target = Vector3Lerp(blockCentre, smoothTarget, blend);
    float dist = overDist + (followDist - overDist) * blend;
    float yaw = 22 + 8 * (1 - blend) + 3 * std::sin(clock * 0.05f), pitch = 36 + 6 * (1 - blend);
    cam.target = target;
    cam.position = Vector3Add(target, cameraOffset(dist, yaw, pitch));

    // Tilt-shift focus on the rider; the band widens for the wide view.
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    Vector2 sp = GetWorldToScreenEx(riderPos, cam, sw, sh);
    lens.focusY = Clamp(Lerp(0.55f, sp.y / float(sh), blend), 0.15f, 0.85f);
    lens.bandHalf = Lerp(0.16f, 0.06f, blend);
    lens.maxRadius = Lerp(7.0f, 10.0f, blend);

    float viewRadius = dist * 0.55f + 120;
    float shadowExtent = Lerp(blockSize * 1.5f, 180.0f * zoom, blend);
    Vector3 shadowCentre = Vector3Lerp(blockCentre, smoothTarget, blend);
    auto draw = [&](Material& mat) {
      for (auto& tile : terrain.tiles) {
        Vector3 c = Vector3Scale(Vector3Add(tile.box.min, tile.box.max), 0.5f);
        if (blend > 0.98f && Vector2Distance({c.x, c.z}, {target.x, target.z}) > viewRadius + 60) continue;
        DrawMesh(tile.mesh, mat, MatrixIdentity());
      }
      for (auto& tile : scenery.tiles) {
        Vector3 c = Vector3Scale(Vector3Add(tile.box.min, tile.box.max), 0.5f);
        if (blend > 0.98f && Vector2Distance({c.x, c.z}, {target.x, target.z}) > viewRadius + 60) continue;
        DrawMesh(tile.mesh, mat, MatrixIdentity());
      }
      for (auto& cl : scenery.cloudList) {
        float span = terrain.maxX - terrain.minX;
        float x = terrain.minX + std::fmod(cl.pos.x - terrain.minX + clock * cl.speed + span * 10, span);
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(cl.scale, cl.scale * 0.8f, cl.scale), MatrixRotateY(cl.yaw)),
                                  MatrixTranslate(x, cl.pos.y, cl.pos.z));
        DrawMesh(scenery.clouds[cl.kind], mat, m);
      }
      rider.draw(mat, bike, ride);
    };

    BeginDrawing();
    ClearBackground(BLACK);
    renderer.frame(cam, shadowCentre, shadowExtent, light, lens, draw);
    if (blend > 0.5f) hud.draw(course, ride, showFps ? float(GetFPS()) : 0);
    EndDrawing();
    frames++;
    if (shotMode && frames == 3) {
      TakeScreenshot(args.shot.c_str());
      break;
    }
  }

  rider.unload();
  hud.unload();
  renderer.unload();
  CloseWindow();
  return 0;
}
