// Cycle trainer: ride workouts as mountains on a smart trainer.
//
//   trainer                         menus, then ride
//   trainer --shot out.png [--secs N] [--mode climb|rolling|intervals|random|classic|
//           sweetspot|pyramid|overunders|3030|tempo|sprints|endurance|recovery|ramp|custom]
//           [--seed S] [--bike road|mtb] [--biome mixed|alpine|autumn|canyon|winter|coast|tuscany|moor]
//           [--view follow|overview|menu|results] [--camera diorama|chase|cockpit] [--zoom Z] [--size WxH]
//   trainer --bench [secs]          ride a climb unattended and print frame times
//   trainer --windowed              a window instead of fullscreen
//   trainer ... --quality low|medium|high  render quality for this run (the Graphics screen's is kept; --low is low)
//   trainer ... --shading flat|smooth  the hills' shading for this run (the Graphics screen's is kept)
//   trainer ... --fps               start with the frame-time panel (F1) showing
//   trainer ... --difficulty PCT    how much of each uphill to feel (default 100)
//   trainer ... --trainer-mode M    hills (default), erg or resistance
//   trainer ... --lod auto|near|far  level of detail: as normal, or all full / all far stand-ins
//   trainer ... --ghost             (--shot, --bench) ride with a made-up ghost a little faster
//   trainer --no-update             don't look for a newer release
//   trainer --no-sound              don't open the sound card
//   trainer --version               print the version
//   trainer --fake                  don't look for a Bluetooth trainer
//   trainer --ble-scan [secs]       list Bluetooth devices nearby, then exit
//   trainer --ble-test [ADDRESS]    try the trainer: power, cadence, heart rate, grade, resistance
//   trainer --hr-test [ADDRESS]     try a heart rate strap connected to the computer itself
//
// The game rides with the first FTMS trainer (a Zwift Hub) it finds over
// Bluetooth, and the fake trainer until then; if the real one drops out the
// rider has no power until it's back. Heart rate comes from a strap it
// finds itself, or else from the trainer.
// Riding keys: Up/Down fake-trainer power, +/- difficulty, C camera, O overview,
// mouse wheel zoom, Space pause, M mute, F1 frame rate, Esc back to the menus.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

#include "bests.h"
#include "ble.h"
#include "ble_tool.h"
#include "heart_rate.h"
#include "biome.h"
#include "camera.h"
#include "course.h"
#include "control.h"
#include "ftms.h"
#include "frame_stats.h"
#include "gpu_timer.h"
#include "guidance.h"
#include "ghost.h"
#include "hud.h"
#include "menu.h"
#include "workout_file.h"
#include "noise.h"
#include "paths.h"
#include "profile.h"
#include "raylib.h"
#include "raymath.h"
#include "graphics.h"
#include "renderer.h"
#include "fit.h"
#include "ftp.h"
#include "results.h"
#include "training.h"
#include "strava_queue.h"
#include "ride_keep.h"
#include "ride_log.h"
#include "ride.h"
#include "rider.h"
#include "rlgl.h"
#include "sheet.h"
#include "sound.h"
#include "sound_settings.h"
#include "stage.h"
#include "updater.h"
#include "view.h"
#include "workout.h"

namespace {

using Clock = std::chrono::steady_clock;
bool pressedAny(std::initializer_list<int> keys) {
  for (int k : keys)
    if (IsKeyPressed(k) || IsKeyPressedRepeat(k)) return true;
  return false;
}
float msSince(Clock::time_point t) { return std::chrono::duration<float, std::milli>(Clock::now() - t).count(); }

struct Args {
  std::string shot, mode = "climb", view = "follow", bike = "road", biome = "mixed", lod = "auto";
  std::string camera;  // --camera: the profile's if not given
  float secs = 0, zoom = 1, bench = 0, at = -1;
  int difficulty = 100;
  std::string trainerMode = "hills";  // --trainer-mode hills|erg|resistance
  std::string shading;                // --shading flat|smooth: the land's, over the setting
  unsigned seed = 0;
  int w = 0, h = 0;
  std::string quality;  // --quality: the saved one if not given (Medium for --shot)
  bool windowed = false, noUpdate = false, fps = false, fake = false, noSound = false, ghost = false;
  int screen = 0;  // which menu screen a --view menu shot shows
  std::string model;   // --view models: which models (all of them if empty)
  float yaw = 25, pitch = 24;
};

Args parse(int argc, char** argv) {
  Args a;
  for (int i = 1; i < argc; i++) {
    std::string s = argv[i];
    auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (s == "--shot") a.shot = next();
    else if (s == "--secs") a.secs = std::stof(next());
    else if (s == "--at") a.at = std::stof(next());
    else if (s == "--mode") a.mode = next();
    else if (s == "--seed") a.seed = unsigned(std::stoul(next()));
    else if (s == "--bike") a.bike = next();
    else if (s == "--biome") a.biome = next();
    else if (s == "--view") a.view = next();
    else if (s == "--camera") a.camera = next();
    else if (s == "--zoom") a.zoom = std::stof(next());
    else if (s == "--size") std::sscanf(next().c_str(), "%dx%d", &a.w, &a.h);
    else if (s == "--windowed") a.windowed = true;
    else if (s == "--low") a.quality = "low";
    else if (s == "--quality") a.quality = next();
    else if (s == "--no-update") a.noUpdate = true;
    else if (s == "--fps") a.fps = true;
    else if (s == "--fake") a.fake = true;
    else if (s == "--no-sound") a.noSound = true;
    else if (s == "--ghost") a.ghost = true;
    else if (s == "--screen") a.screen = std::stoi(next());
    else if (s == "--model") a.model = next();
    else if (s == "--yaw") a.yaw = std::stof(next());
    else if (s == "--pitch") a.pitch = std::stof(next());
    else if (s == "--lod") a.lod = next();
    else if (s == "--difficulty") a.difficulty = std::stoi(next());
    else if (s == "--trainer-mode") a.trainerMode = next();
    else if (s == "--shading") a.shading = next();
    else if (s == "--bench") a.bench = (i + 1 < argc && argv[i + 1][0] != '-') ? std::stof(next()) : 30;
  }
  return a;
}

// Where the camera sits relative to what it looks at.
Vector3 cameraOffset(float dist, float yawDeg, float pitchDeg) {
  float yaw = yawDeg * DEG2RAD, pitch = pitchDeg * DEG2RAD;
  return {dist * std::sin(yaw) * std::cos(pitch), dist * std::sin(pitch), -dist * std::cos(yaw) * std::cos(pitch)};
}

float wrapDeg(float a) {
  while (a > 180) a -= 360;
  while (a < -180) a += 360;
  return a;
}

// Follows the rider from the side, from the downhill side of the road.
struct CameraRig {
  Vector3 target{};
  float yaw = 22;  // degrees
  int side = 1;
  bool snapped = false;

  void follow(const Stage& st, Vector3 riderPos, float s, float dt) {
    RoadPoint rp = st.road.at(s);
    Vector3 want = Vector3Lerp(riderPos, st.road.at(s + 12).pos, 0.35f);
    want.y += 1.0f;
    // Look from whichever side is lower; change sides only when the other
    // is clearly lower.
    auto groundAt = [&](int sd) {
      Vector3 p = Vector3Add(rp.pos, Vector3Scale(rp.right, sd * 45.0f));
      return st.terrain->heightAt(p.x, p.z);
    };
    if (groundAt(-side) < groundAt(side) - 12) side = -side;
    Vector3 dir = Vector3Normalize(Vector3Subtract(Vector3Scale(rp.right, float(side)), Vector3Scale(rp.forward, 0.4f)));
    float wantYaw = std::atan2(dir.x, -dir.z) * RAD2DEG;
    if (!snapped) {
      target = want;
      yaw = wantYaw;
      snapped = true;
    }
    target = Vector3Lerp(target, want, 1 - std::exp(-dt * 3.0f));
    yaw += wrapDeg(wantYaw - yaw) * (1 - std::exp(-dt * 0.35f));
  }
};

struct BlockView {
  Vector3 centre;
  float size;
};
BlockView blockOf(const Stage& st) {
  const Terrain& t = *st.terrain;
  return {{(t.minX + t.maxX) / 2, (t.baseY + t.peakY) / 2, (t.minZ + t.maxZ) / 2},
          std::max(t.maxX - t.minX, t.maxZ - t.minZ)};
}

// What the camera changes about what a frame draws.
struct ViewTuning {
  float lodDistance = kLodDistance, sceneryReach = 1e9f, farShadow = kFarShadowDistance;
  bool drawRider = true;
};

// Triangles sent to the GPU, per pass, since the last reset (for --bench).
long gDrawn[2] = {0, 0};

// The ghost rider, when there's one to draw this frame.
struct GhostDraw {
  bool on = false;
  const Rider* rider = nullptr;
  Ride ride;
  Matrix bike = MatrixIdentity();
};

void drawStage(Stage& st, Renderer& r, Material& mat, Pass pass, const Camera3D& cam, float viewRadius, float clock,
               const Rider* rider, const Ride* ride, Matrix bike, const std::string& lod, const ViewTuning& tune,
               const GhostDraw& ghost) {
  // A tile is drawn if it is near enough and some of it is inside this
  // pass's view (the camera's, or the box the sun's shadow map covers);
  // close to the camera in full, further off as its far stand-ins.
  TileView v;
  v.viewProj = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
  v.camViewProj = viewProjOf(cam, float(GetScreenWidth()) / float(GetScreenHeight()));
  v.shadow = pass == Pass::Shadow;
  v.target = cam.target;
  v.viewRadius = viewRadius;
  v.eye = cam.position;
  v.lodDistance = tune.lodDistance;
  v.sceneryReach = tune.sceneryReach;
  v.farShadow = tune.farShadow;
  v.forceFar = lod == "far";
  v.forceNear = lod == "near";
  auto draw = [&](const std::vector<Tile>& tiles, bool scenery) {
    for (auto& tile : tiles)
      if (const Mesh* m = tileMesh(tile, v, scenery)) {
        gDrawn[pass == Pass::Scene] += m->triangleCount;
        DrawMesh(*m, mat, MatrixIdentity());
      }
  };
  const bool smoothLand = pass == Pass::Scene && st.terrain->smooth;
  if (smoothLand) r.setSmooth(true);
  draw(st.terrain->tiles, false);
  if (pass == Pass::Scene) {
    // The land out to the horizon: only in view of the camera (no shadows
    // out there), however far away.
    for (auto& tile : st.terrain->skirt)
      if (boxInView(tile.box, v.viewProj, 2.0f)) {
        gDrawn[1] += tile.mesh.triangleCount;
        DrawMesh(tile.mesh, mat, MatrixIdentity());
      }
  }
  if (smoothLand) r.setSmooth(false);
  draw(st.scenery.tiles, true);
  if (pass == Pass::Scene) {
    r.setWater(!st.terrain->frozen);  // ice doesn't ripple
    DrawMesh(st.terrain->water, mat, MatrixIdentity());
    r.setWater(false);
  }
  const Terrain& t = *st.terrain;
  for (auto& cl : st.scenery.cloudList) {
    float span = t.maxX - t.minX;
    float x = t.minX + std::fmod(cl.pos.x - t.minX + clock * cl.speed + span * 10, span);
    Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(cl.scale, cl.scale * 0.8f, cl.scale), MatrixRotateY(cl.yaw)),
                              MatrixTranslate(x, cl.pos.y, cl.pos.z));
    DrawMesh(st.scenery.clouds[cl.kind], mat, m);
  }
  // First person: the rider's shadow on the road, but not the rider (the
  // camera is in their head).
  if (rider && ride && (pass == Pass::Shadow || tune.drawRider)) rider->draw(mat, bike, *ride);
  // The ghost last, see-through over everything else, and casting no shadow.
  if (ghost.on && ghost.rider && pass == Pass::Scene) {
    r.setGhost(0.42f);
    ghost.rider->draw(mat, ghost.bike, ghost.ride);
    r.setGhost(0);
  }
}

// How far ahead of the ghost (or behind), under the ride totals.
// And where it is on the stage's profile along the bottom (laid out as Hud::draw lays it).
void drawGhostChip(const Hud& hud, const GhostTrace& g, const Ride& ride, const Course& c, float stageStart) {
  const float k = GetScreenHeight() / 1080.0f, W = float(GetScreenWidth()), H = float(GetScreenHeight());
  float gs = g.distanceAt(ride.time) - stageStart;
  if (ride.time < g.seconds() && gs >= 0 && gs <= c.length && !c.height.empty()) {
    Rectangle pr{W * 0.18f, H - 150 * k, W * 0.64f, 118 * k};
    float lo = *std::min_element(c.height.begin(), c.height.end()), hi = std::max(lo + 30, c.top());
    float base = pr.y + pr.height - 10 * k, span = pr.height - 34 * k;
    Vector2 at{pr.x + pr.width * gs / c.length, base - (c.heightAt(gs) - lo) / (hi - lo) * span};
    DrawCircleV(at, 9 * k, WHITE);
    DrawCircleV(at, 6.5f * k, Color{150, 205, 245, 255});
  }
  bool ok = false;
  float ahead = aheadBy(g, ride.distance, ride.time, &ok);
  std::string text;
  Color col = kSoft;
  if (!ok) {
    // Past the end of the ghost's ride: it finished, or it hasn't got this far yet.
    text = ride.time >= g.seconds() ? "Ghost finished in " + clockText(g.seconds()) : "Your ghost hasn't got here yet";
  } else if (std::fabs(ahead) < 1) {
    text = "Level with your ghost";
    col = kInk;
  } else {
    text = clockText(std::fabs(ahead)) + (ahead > 0 ? " ahead of your ghost" : " behind your ghost");
    col = ahead > 0 ? Color{40, 140, 70, 255} : Color{200, 60, 50, 255};
  }
  Rectangle r{28 * k, 266 * k, 420 * k, 48 * k};
  hud.panel(r);
  DrawCircleV({r.x + 30 * k, r.y + r.height / 2}, 11 * k, Color{150, 205, 245, 255});
  hud.text(text, r.x + 54 * k, r.y + 10 * k, 26 * k, col);
}

// How thick the summit crowd is at s: building over the last 450 m, where
// the fans stand, and thinning on the way down.
float crowdAt(const Course& c, float s) {
  if (!c.isClimb()) return 0;
  float top = c.summitAt();
  return s < top ? smoothstep(top - 480, top - 30, s) : 1 - smoothstep(top, top + 150, s);
}

// The interval cues for the stage being ridden.
struct StageCues {
  sfx::CueTracker tracker;
  std::vector<bool> efforts;
  std::vector<float> targets, ends;
  bool climb = false;
  void stage(const Course& c) {
    efforts.clear(), targets.clear(), ends.clear();
    float at = 0;
    for (auto& seg : c.segments) efforts.push_back(seg.effort), targets.push_back(seg.target), ends.push_back(at += seg.length);
    climb = c.isClimb();
    tracker.newStage();
  }
  void update(float s, float v) {
    std::vector<sfx::Cue> out;
    tracker.update(efforts, targets, ends, s, v, out);
    for (sfx::Cue q : out) {
      // A big climb's end is the summit, which has its own fanfare.
      if (climb && (q == sfx::Cue::EndCountdown || q == sfx::Cue::EffortEnd)) continue;
      sound::cue(q);
    }
  }
};

}  // namespace

int main(int argc, char** argv) {
  auto t0 = Clock::now();
  for (int i = 1; i < argc; i++)
    if (std::string(argv[i]) == "--version") return std::printf("%s\n", trainerVersion()), 0;
  // The Bluetooth checks, without a window.
  for (int i = 1; i < argc; i++) {
    std::string s = argv[i];
    bool more = i + 1 < argc && argv[i + 1][0] != '-';
    if (s == "--ble-scan") return bleScan(more ? std::atoi(argv[i + 1]) : 15);
    if (s == "--ble-test") return bleTest(more ? argv[i + 1] : "");
    if (s == "--hr-test") return hrTest(more ? argv[i + 1] : "");
  }
  Args args = parse(argc, argv);
  bool shotMode = !args.shot.empty(), bench = args.bench > 0;
  SetTraceLogLevel(LOG_WARNING);
  unsigned flags = 0;
  if (!shotMode && !bench) flags |= FLAG_VSYNC_HINT;
  bool fullscreen = !shotMode && !args.windowed;
  if (!fullscreen) flags |= FLAG_WINDOW_RESIZABLE;
  SetConfigFlags(flags);
  int w = args.w, h = args.h;
  if (w == 0) w = shotMode ? 1920 : 1280, h = shotMode ? 1080 : 720;
  InitWindow(w, h, "Cycle Trainer");
  if (fullscreen) {
    int m = GetCurrentMonitor();
    SetWindowSize(GetMonitorWidth(m), GetMonitorHeight(m));
    ToggleFullscreen();
  }
  SetExitKey(KEY_NULL);
  SetTargetFPS(bench ? 0 : 60);
  rlSetClipPlanes(1.0, 20000.0);
  float tWindow = msSince(t0);

  auto tp = Clock::now();
  preloadParts();
  Hud hud;
  hud.load();
  Renderer renderer;
  // A graphics driver that can't run the game: stop with an error, so the
  // launcher goes back to the version before if this one is new (run.sh).
  if (!IsWindowReady()) return std::fprintf(stderr, "trainer: couldn't open a window\n"), 3;
  if (!renderer.init(GetScreenWidth(), GetScreenHeight())) {
    std::fprintf(stderr, "trainer: this graphics driver can't draw the game (%s didn't load)\n", renderer.problem().c_str());
    CloseWindow();
    return 3;
  }
  Profiles profiles;
  profiles.load();
  if (!profiles.problem.empty()) hud.toast("Profiles", profiles.problem, 12);
  sfx::Mix mix = loadSoundSettings(profiles.dir());
  // Render quality: the machine's (the Graphics screen), or --quality for
  // this run; screenshots are Medium unless told, so they don't depend on
  // the machine they're taken on.
  GraphicsSettings graphics = shotMode ? GraphicsSettings{} : loadGraphicsSettings(profiles.dir());
  Quality& quality = graphics.quality;
  if (!args.quality.empty() && !parseQuality(args.quality, quality))
    std::fprintf(stderr, "trainer: --quality %s: not low, medium or high; using %s\n", args.quality.c_str(), qualityName(quality));
  // The land's shading (flat unless set), or --shading for this run; each
  // stage keeps the shading it was built with.
  if (!args.shading.empty()) graphics.smooth = args.shading == "smooth";
  Quality appliedQuality = quality;
  GraphicsPreset gfx = presetFor(quality);
  if (!renderer.setQuality(gfx.shadowMap, gfx.renderScale))
    hud.toast("Graphics", "This graphics card couldn't make the larger shadow map", 8);
  // A ride the last run never ended (it crashed, the power went, or the
  // window was closed mid-ride): file it now, from its journal.
  if (!shotMode && !bench) {
    int n = recoverRides(profiles);
    if (n > 0) hud.toast(n == 1 ? "Ride recovered" : "Rides recovered", "The game stopped mid-ride last time: what was ridden is saved", 10);
  }
  if (!shotMode && !args.noSound) sound::start(mix);
  // Look for a newer release while the menus are up (see updater.h).
  update::Updater updater;
  const bool lookForUpdates = !shotMode && !bench && !args.noUpdate;
  double lookedAt = 0;  // GetTime() when the last look began
  auto lookForUpdate = [&] {
    const char* api = std::getenv("CYCLE_TRAINER_API");  // a stand-in GitHub, for testing
    updater.start(trainerVersion(), exePath(), api ? api : "");
    lookedAt = GetTime();
  };
  if (lookForUpdates) lookForUpdate();
  bool restart = false;
  // The real trainer, found and connected in the background.
  std::unique_ptr<FtmsTrainer> hub;
  if (!shotMode && !bench && !args.fake) {
    FtmsTrainer::Options o;
    o.prefer = profiles.trainer;  // with two trainers in range, the one ridden last time
    hub = std::make_unique<FtmsTrainer>(makeBlueZ(), o);
    hub->start();
  }
  // A heart rate strap of its own, if there is one (a strap paired to the
  // Hub comes through the hub instead).
  std::unique_ptr<HeartRateMonitor> strap;
  if (!shotMode && !bench && !args.fake) {
    strap = std::make_unique<HeartRateMonitor>(makeBlueZ(), HeartRateMonitor::Options{});
    strap->start();
  }
  bool hubLive = false, strapLive = false;
  bool hubSeen = false;   // a real trainer has been ridden this run: no more fake power (see powerSource)
  float fakeSeconds = 0;  // of this ride, ridden on the fake trainer: such a ride stays off Strava
  // No power: what a real trainer that has dropped out reads as.
  struct : Trainer {
    std::string name() const override { return "No trainer"; }
    float watts(const Course&, const Ride&) override { return 0; }
    float cadence() const override { return 0; }
  } silent;
  TrainerAsk sent;        // what the trainer was last asked
  bool haveSent = false;  // false: ask again, whatever it was
  std::printf("version %s, data from %s\n", trainerVersion(), dataRoot().c_str());
  std::printf("startup: window %.0f ms, models and shaders %.0f ms\n", tWindow, msSince(tp));

  if (shotMode && args.view == "models") {
    modelSheet(renderer, args.model, args.yaw, args.pitch, args.zoom, args.shot);
    renderer.unload();
    hud.unload();
    CloseWindow();
    return 0;
  }

  Light light;
  Lens lens;
  Menu menu(profiles, hud);
  menu.setSound(&mix, profiles.dir());
  menu.setGraphics(&graphics, profiles.dir());
  menu.setTrainer(hub.get());
  StageCues cues;
  menu.show(args.screen);
  enum class State { Menu, Loading, Riding, Results } state = State::Menu;
  RideLog log;
  ResultsScreen results(hud);
  bool confirmEnd = false;  // Esc mid-ride asks first
  StravaQueue strava;

  // A diorama to sit behind the menus, built while they're up.
  std::unique_ptr<Stage> backdrop;
  std::future<std::unique_ptr<Stage>> backdropF;
  if (!bench && (!shotMode || args.view == "menu" || args.view == "results")) {
    WorkoutSpec show = defaultSpec(Mode::Climb);
    show.seed = args.seed ? args.seed : unsigned(std::time(nullptr)) % 100000;
    Journey j(show, false);
    j.nextCourse();  // the approach; the climb after it makes the better picture
    backdropF = buildStageAsync(j.nextCourse(), 0, gfx.treeDensity, graphics.smooth);
  }

  // The ride.
  std::unique_ptr<Journey> journey;
  std::unique_ptr<Stage> stage;
  std::future<std::unique_ptr<Stage>> nextF;  // building on a worker thread
  std::unique_ptr<Stage> next;                // built, going up to the GPU a slice a frame
  Rider rider;
  bool riderLoaded = false;
  Ride ride;
  FakeTrainer fake;
  fake.heart = shotMode;  // pictures show a heart rate; real rides only a real one
  RideParams params;
  CameraRig rig;
  CamMode camMode = CamMode::Diorama;  // the profile's, or --camera's
  RoadRig roadRig;                     // chase and first person
  Camera3D cam{};
  cam.up = {0, 1, 0};
  cam.fovy = 18;
  cam.projection = CAMERA_PERSPECTIVE;
  float zoom = args.zoom, clock = 0, intro = 0, trans = -1, loadT = 0;
  bool paused = false, overview = args.view == "overview", showFps = args.fps;
  int lastSeg = -1;
  bool summitShown = false;
  std::vector<float> frameMs, gpuMs;
  // F1's frame-time panel (and --bench): CPU and GPU time a frame.
  FrameStats frameStats;
  GpuTimer gpuTimer;
  if (!gpuTimer.init()) std::printf("No GPU timer queries: the frame panel shows CPU time only\n");
  double frameStart = GetTime();
  long drawnBefore[2] = {0, 0};
  auto tLoad = Clock::now();

  int rideCard = -1;  // which ride-screen card the ride came from, for saving a difficulty change
  // How this ride uses the trainer (control.h), and what +/- change in each way.
  TrainerMode tmode = TrainerMode::Hills;
  int resistancePct = 30;
  int ergPct = 100;  // ERG: every target as a share of the plan
  bool structured = false;  // a session with target powers: the feel answer steps its intensity
  int intensity = 100;      // that session's intensity (WorkoutSpec::intensity)
  bool young = false;
  int gear = 0;  // the virtual gear, 1..kGears; 0 when gears are off (see control.h)
  // Mid-workout guidance (guidance.h).
  PowerAverage power3s;
  CadenceHint cadenceHint;
  DrinkPrompt drink;
  StepTimer stepTimer;
  WorkoutSpec rideSpec;  // what the ride was asked to be
  FtpChange ftpChange;   // what it did to the rider's FTP (ftp.h)
  // Personal bests and the ghost (bests.h, ghost.h). The ghost is this
  // route's fastest ride, placed by the ride's own clock.
  Bests bests;
  std::string route;
  GhostTrace ghost;
  Rider ghostRider;
  bool ghostLoaded = false;
  GhostDraw ghostDraw;
  float ghostCrank = 0, ghostToastAt = -100;
  int ghostSide = 0;         // +1 ahead of it, -1 behind, 0 not yet said
  float stageStart = 0;      // the ride's distance at the start of this stage
  float firstStageLength = 0;
  std::vector<ClimbTime> climbs;  // the climbs topped this ride
  float climbStart = -1, climbFrom = -1;  // this stage's climb: where its timing starts, and when it did
  auto startRide = [&](const MenuResult& m) {
    journey = std::make_unique<Journey>(m.spec, m.classic);
    const Profile& p = profiles.list[size_t(profiles.last)];
    params.mass = p.mass();
    young = p.young();
    tmode = young ? TrainerMode::Hills : TrainerMode(std::clamp(m.spec.control, 0, 2));
    if (tmode == TrainerMode::Erg && !hasTargets(m.spec.mode)) tmode = TrainerMode::Hills;
    gear = p.gears && tmode == TrainerMode::Hills ? kNeutralGear : 0;
    camMode = CamMode(std::clamp(p.camera, 0, kCamModes - 1));
    if (!args.camera.empty() && !camFromKey(args.camera, &camMode)) std::printf("--camera: no such camera %s\n", args.camera.c_str());
    resistancePct = std::clamp(m.spec.resistance, 0, 100);
    ergPct = 100;
    structured = !m.classic && hasIntensity(m.spec.mode);
    intensity = std::clamp(m.spec.intensity, kMinIntensity, kMaxIntensity);
    // The difficulty scales the hills the trainer makes; in the other modes
    // the road rides as made.
    params.difficulty = tmode == TrainerMode::Hills ? float(m.spec.difficulty) / 100.0f : 1.0f;
    params.crr = bikeCrr(Bike(m.spec.bike));
    params.cda = bikeCda(Bike(m.spec.bike));
    rideCard = m.card;
    rideSpec = m.spec;
    if (m.classic) rideSpec.mode = Mode::Rolling;
    ftpChange = {};
    confirmEnd = false;
    log.start(long(std::time(nullptr)), m.classic ? "Col des Marmottes" : rideName(m.spec), p.ftp);
    // Written to disk as it's ridden, in case the game never gets to end it
    // (see recoverRides).
    if (!shotMode && !bench) {
      if (p.id.empty()) profiles.save();  // gives it an id for its ride folder
      log.journal(journalPath(profiles, p));
    }
    fake.target = std::round(p.ftp * 0.85f / 5) * 5;
    fake.ftp = p.ftp;
    if (riderLoaded) rider.unload();
    rider.load(kJerseys[p.jersey], Bike(m.spec.bike));
    riderLoaded = true;
    route = routeKey(m.spec, m.classic);
    bests = Bests{};
    ghost = GhostTrace{};
    if (!p.id.empty()) {
      std::string dir = profiles.ridesDir(p);
      bests = loadBests(dir);
      if (!std::filesystem::exists(dir + "/bests.json")) seedBests(bests, loadRides(dir));
      ghost = loadGhost(dir, route);
    }
    if (ghostLoaded) ghostRider.unload(), ghostLoaded = false;
    if (!ghost.empty() || (args.ghost && (shotMode || bench))) {
      // Pale kit; it rides nearer the middle of the road, so the two can
      // be side by side.
      ghostRider.load(Jersey{"Ghost", {225, 236, 250, 255}, {140, 196, 240, 255}}, Bike(m.spec.bike));
      ghostRider.laneOffset = 0.1f;
      ghostRider.trailOffset = -0.6f;
      ghostLoaded = true;
    }
    climbs.clear();
    climbStart = climbFrom = -1;
    stageStart = firstStageLength = 0;
    ghostSide = 0, ghostToastAt = -100;
    if (stage) stage->unload(), stage.reset();
    if (next) next->unload(), next.reset();
    ride = Ride{};
    ride.v = 4;
    fakeSeconds = 0;
    if (nextF.valid()) nextF.wait();
    nextF = buildStageAsync(journey->nextCourse(), 0, gfx.treeDensity, graphics.smooth);
    tLoad = Clock::now();
    state = State::Loading;
    intro = 0;
    rig.snapped = roadRig.snapped = false;
    lastSeg = -1;
    summitShown = false;
    power3s.reset();
    cadenceHint = CadenceHint{};
    drink = DrinkPrompt{};
    stepTimer = StepTimer{};
  };
  if ((shotMode && args.view != "menu") || bench) {
    MenuResult m;
    m.start = true;
    const char* modes[] = {"climb", "rolling", "intervals", "random", "classic", "sweetspot", "pyramid", "overunders", "3030", "tempo", "sprints", "endurance", "recovery", "ramp", "custom"};
    for (int i = 0; i < kRideCards; i++)
      if (args.mode == modes[i]) m.spec = defaultSpec(cardMode(i)), m.card = i;
    if (m.card == kCustomCard) {  // the first workout file there is
      WorkoutList wl = findWorkouts({userWorkoutsDir(), dataRoot() + "/workouts"});
      if (!wl.files.empty()) m.spec.title = wl.files[0].name, m.spec.steps = wl.files[0].steps;
    }
    m.classic = args.mode == "classic";
    m.spec.seed = args.seed ? args.seed : 7;
    m.spec.difficulty = std::clamp(args.difficulty, 0, 150);
    m.spec.control = args.trainerMode == "erg" ? 1 : args.trainerMode == "resistance" ? 2 : 0;
    m.spec.bike = args.bike == "mtb" ? 1 : 0;
    BiomeId b;
    m.spec.scenery = biomeFromKey(args.biome, &b) ? int(b) + 1 : 0;
    m.spec.ftp = profiles.list[0].ftp;
    m.spec.mass = profiles.list[0].mass();
    profiles.last = 0;
    startRide(m);
  }

  // What the "how did that feel?" answer steps, and where it stands: a
  // session's intensity (with any ERG +/- this ride folded in), or the
  // hills' difficulty. A fixed-resistance free ride keeps its own +/-.
  auto feelAdjust = [&]() {
    if (rideSpec.mode == Mode::RampTest) return Adjust::Nothing;  // it goes to the rider's limit either way
    return structured ? Adjust::Intensity : tmode == TrainerMode::Hills ? Adjust::Difficulty : Adjust::Nothing;
  };
  auto feelNow = [&]() {
    return structured ? int(std::lround(intensity * ergPct / 100.0)) : int(std::lround(params.difficulty * 100));
  };

  // The ride's over: keep it, then show what it came to.
  auto endRide = [&]() {
    Profile& p = profiles.list[size_t(profiles.last)];
    if (p.id.empty() && !shotMode) profiles.save();  // gives it an id for its ride folder
    RideSummary sum = log.summary(ride);
    bool keep = worthKeeping(sum);
    const bool store = storeRide(keep, shotMode);  // a --shot shows the results without keeping anything
    // A ramp test sets the FTP; any other ride can raise it. Not on the
    // fake trainer, whose power is made up.
    ftpChange = {};
    if (realRide(fakeSeconds)) ftpChange = ftpAfterRide(p.ftp, sum, log.samples(), rideSpec);
    sum.ftpEstimate = float(ftpChange.found);
    if (keep && ftpChange.changed()) {
      std::printf("FTP %d W -> %d W%s\n", ftpChange.from, ftpChange.to, ftpChange.ramp ? " (ramp test)" : "");
      p.ftp = float(ftpChange.to);
      if (store) profiles.save();
    }
    results.ftp = keep ? ftpChange.line() : "";
    if (store && !saveRide(profiles.ridesDir(p), sum)) std::printf("couldn't save the ride to %s\n", profiles.ridesDir(p).c_str());
    if (store) {
      // The FIT file: beside the rides, or waiting for Strava if this rider uploads.
      bool upload = p.strava.connected() && p.strava.enabled && profiles.app.stravaReady() && realRide(fakeSeconds);
      std::string dir = upload ? pendingDir(profiles, p) : profiles.ridesDir(p);
      std::error_code ec;
      std::filesystem::create_directories(dir, ec);
      std::string fit = dir + "/" + std::to_string(sum.start) + ".fit";
      if (!writeFit(fit, log.samples(), sum)) std::printf("couldn't write %s\n", fit.c_str());
      if (upload) strava.nudge();
    }
    int diff = int(std::lround(params.difficulty * 100));
    // Personal bests and the ghost, from rides a real trainer powered
    // (a --shot shows them without keeping them).
    std::vector<std::string> said;
    int newBests = 0;
    if (keep && (realRide(fakeSeconds) || shotMode)) {
      std::string dir = profiles.ridesDir(p);
      for (const NewBest& nb : updateBests(bests, sum, log.samples(), climbs))
        said.push_back(nb.what + " " + nb.now + (nb.was.empty() ? "" : " (was " + nb.was + ")"));
      newBests = int(said.size());
      GhostTrace now = traceFrom(log.samples(), route, sum.start, diff, journey && journey->classic ? firstStageLength : 0);
      if (!ghost.empty()) {
        float t = now.length() >= ghost.length() - now.step / 2 ? now.timeAt(std::min(ghost.length(), now.length())) : -1;
        if (t >= 0 && t < ghost.seconds() - 0.5f) said.push_back("Beat your ghost by " + clockText(ghost.seconds() - t));
        else if (t >= 0) said.push_back("Your ghost was " + clockText(std::max(1.0f, t - ghost.seconds())) + " faster");
      }
      if (!shotMode) {
        if (!saveBests(dir, bests)) std::printf("couldn't save the bests to %s\n", dir.c_str());
        recordGhost(dir, now, ghost);
      }
    }
    results.open(sum, log.samples(), p.name, feelAdjust(), feelNow(), keep);
    {
      // How the week's going, and (adults) what this ride added.
      auto all = loadRides(profiles.ridesDir(p));
      if (keep && !store) all.push_back(sum);  // not saved, but the picture counts it as a saved one would be
      const char* fake = std::getenv("TRAINER_NOW");
      long now = fake ? std::atol(fake) : long(std::time(nullptr));
      auto wk = recentWeeks(all, p.ftp, now, 1, p.weeklyGoal);
      results.week = weekProgressText(wk.back().rides, p.weeklyGoal, weekStreak(all, now, p.weeklyGoal));
      if (!p.young()) results.load = rideLoad(sum, p.ftp);
      if (p.young()) {
        // Stickers for turning up, and whether tomorrow is a rest day (rewards.h).
        results.young = true;
        if (keep) {
          results.stickers = newStickers(all, p.weeklyGoal);
          results.weekNote = thisWeek(all, now, p.weeklyGoal).message;
        } else {
          results.weekNote = "Ride for a minute or more and it counts towards your stickers";
        }
      }
    }
    log.finish();  // filed (or too short to keep): the journal has done its job
    results.bests = said;
    results.newBests = newBests;
    sound::cue(sfx::Cue::RideEnd);
    confirmEnd = false;
    state = State::Results;
  };

  // Swap to the stage that's been building, keeping the rider's overrun.
  auto adoptNext = [&]() {
    float over = stage ? ride.s - stage->course.length : 0;
    auto tUnload = Clock::now();
    if (stage) stage->unload();
    float unloadMs = msSince(tUnload);
    if (!next) next = nextF.get();
    next->upload();  // normally already done, a slice a frame; this finishes any rest
    stage = std::move(next);
    std::printf("stage %d: %s, %.1f km, built in %.0f ms, %ld vertices uploaded over %d frames (worst %.1f ms), old stage freed in %.1f ms\n",
                stage->index + 1, stage->course.name.c_str(), stage->course.length / 1000, stage->buildMs,
                stage->uploadVerts, stage->uploadFrames, stage->uploadWorstMs, unloadMs);
    if (getenv("TRAINER_LAND")) {  // what the road passes through, for finding places to look at
      const Landform& f = stage->terrain->form;
      std::printf("  land: open %.2f relief %.2f\n", f.open, f.relief);
      for (auto& st : f.stretches) std::printf("  %s %.0f-%.0f side %d size %.2f\n", settingName(st.kind), st.from, st.to, st.side, st.size);
      for (auto& b : f.bridges) std::printf("  bridge %.0f (%.0f-%.0f) depth %.1f\n", b.at, b.from, b.to, b.depth);
    }
    ride.s = std::max(0.0f, over);
    stageStart = ride.distance - ride.s;
    if (stage->index == 0) firstStageLength = stage->course.length;
    climbStart = stage->course.isClimb() ? climbStartAt(stage->course) : -1;
    climbFrom = -1;
    stage->streamNear(stage->road.at(ride.s).pos, 0, gfx.streamScale);  // normally already done too
    lastSeg = -1;
    summitShown = false;
    if (stage->index > 0) sound::cue(sfx::Cue::StageDone);
    cues.stage(stage->course);
    nextF = buildStageAsync(journey->nextCourse(), stage->index + 1, gfx.treeDensity, graphics.smooth);
  };

  // Climb timing: from the low point before the summit to the top.
  auto timeClimb = [&]() {
    if (climbStart >= 0 && climbFrom < 0 && ride.s >= climbStart) climbFrom = ride.time;
  };
  // At the summit: the time up, and whether it's a personal best.
  auto topClimb = [&](NewBest* nb) {
    if (climbFrom < 0) return false;
    const Course& c = stage->course;
    ClimbTime t;
    t.key = climbKey(c);
    t.name = c.name;
    t.seconds = ride.time - climbFrom;
    t.metres = c.top() - c.heightAt(climbStart);
    t.difficulty = int(std::lround(params.difficulty * 100));
    t.when = log.startTime();
    climbs.push_back(t);
    climbFrom = -1;
    return (realRide(fakeSeconds) || shotMode) && beatsClimb(bests, t, nb);
  };

  int frames = 0, shotFrames = 0;
  while (!WindowShouldClose() && !menu.quit && !restart) {
    const bool timing = (showFps || bench) && state == State::Riding;
    float dt = shotMode ? 1.0f / 60 : std::min(GetFrameTime(), 0.05f);
    State frameState = state;  // for the menu sounds: not the key that ended a ride
    clock += dt;
    // Ride the real trainer while it's there, the fake one otherwise.
    if (hub && hub->live() != hubLive) {
      hubLive = !hubLive;
      haveSent = false;
      if (hubLive) hubSeen = true;
      if (hubLive && hub->address() != profiles.trainer) profiles.trainer = hub->address(), profiles.save();
      if (hubLive) hud.toast(hub->name() + " connected", "Pedal to ride", 3);
      else hud.toast("Trainer disconnected", "No power until it's back", 4);
      std::printf("%s\n", hub->status().c_str());
    }
    const PowerSource source = powerSource(hubLive, hubSeen);
    Trainer& trainer = source == PowerSource::Trainer ? static_cast<Trainer&>(*hub)
                       : source == PowerSource::Fake ? static_cast<Trainer&>(fake) : silent;
    if (strap && strap->live() != strapLive) {
      strapLive = !strapLive;
      if (strapLive) hud.toast(strap->name() + " connected", "Heart rate on", 3);
      std::printf("%s\n", strap->status().c_str());
    }
    ride.heartRate = float(pickHeartRate(strap ? strap->bpm() : 0, trainer.heartRate()));
    if (hubLive) {
      const bool riding = state == State::Riding && stage;
      ControlInput ci;
      ci.mode = riding ? tmode : TrainerMode::Hills;  // menus and results: a flat road
      ci.course = riding ? &stage->course : nullptr;
      ci.s = ride.s;
      ci.difficulty = params.difficulty;
      ci.ftp = profiles.list[size_t(profiles.last)].ftp * float(ergPct) / 100.0f;
      ci.resistance = float(resistancePct) / 100.0f;
      ci.paused = paused || confirmEnd;
      ci.young = young;
      ci.gear = gear;
      ftms::Features f = hub->features();
      ci.ergSupported = f.target == 0 || f.powerTarget();  // 0: it didn't say
      TrainerAsk a = trainerAsk(ci);
      if (!haveSent || a.differs(sent)) {
        if (a.kind == TrainerAsk::Power) hub->setTargetPower(a.watts);
        else if (a.kind == TrainerAsk::Level) hub->setResistance(a.level);
        else hub->setGrade(a.grade, a.gear);
        sent = a, haveSent = true;
      }
    }
    if (IsWindowResized()) renderer.resize(GetScreenWidth(), GetScreenHeight());
    if (quality != appliedQuality) {
      // Changed on the Graphics screen: the picture changes now, behind the
      // menu; the tree density with the next stage built.
      appliedQuality = quality;
      gfx = presetFor(quality);
      if (!renderer.setQuality(gfx.shadowMap, gfx.renderScale))
        hud.toast("Graphics", "This graphics card couldn't make the larger shadow map", 8);
    }
    if (backdropF.valid() &&
        (shotMode || backdropF.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
      backdrop = backdropF.get();
      if (shotMode) backdrop->upload();
    }
    if (backdrop) backdrop->uploadSome(kUploadBudget);

    if (state == State::Loading && nextF.valid() &&
        (shotMode || bench || nextF.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
      adoptNext();
      std::printf("first stage ready %.0f ms after choosing\n", msSince(tLoad));
      state = State::Riding;
      intro = (shotMode || bench) ? 1.0f : 0.0f;
      if (args.ghost && (shotMode || bench) && ghost.empty()) {
        // A made-up ghost for --shot and --bench: the fake trainer a little
        // harder up the first stage.
        FakeTrainer quick = fake;
        quick.target *= 1.08f;
        Ride g;
        g.v = 4;
        RideLog gl;
        gl.start(0, "");
        while (g.s < stage->course.length && g.time < 4 * 3600) {
          g.step(stage->course, quick.watts(stage->course, g), 1.0f / 30, params);
          gl.update(g, 0);
        }
        ghost = traceFrom(gl.samples(), route, 0, 100);
      }
      if (shotMode) {
        // Ride the first N seconds without drawing, building stages as needed.
        for (float t = 0; t < args.secs; t += 1.0f / 60) {
          ride.step(stage->course, fake.watts(stage->course, ride), 1.0f / 60, params);
          ride.heartRate = float(fake.heartRate());
          log.update(ride, stage->course.startElevation + stage->course.heightAt(ride.s));
          power3s.add(ride.power, 1.0f / 60);
          if (const Segment* sg = stage->course.segmentAt(ride.s)) stepTimer.elapsed(*sg, ride.time);
          timeClimb();
          if (stage->course.isClimb() && !summitShown && ride.s > stage->course.summitAt()) summitShown = true, topClimb(nullptr);
          if (ride.s > stage->course.length) adoptNext();
        }
        // --at: then put the rider that far along the stage, to look at a place.
        if (args.at >= 0) ride.s = std::min(args.at, stage->course.length - 1);
        if (args.view == "results") endRide();
      }
    }

    if (state == State::Riding) {
      // Up and Down: with virtual gears on, shift (and the fake trainer
      // pushes 10 W more or less, as a rider would in a bigger gear);
      // otherwise the fake trainer's power alone.
      int du = (IsKeyPressed(KEY_UP) ? 1 : 0) - (IsKeyPressed(KEY_DOWN) ? 1 : 0);
      if (du != 0 && gear > 0 && !shotMode) {
        int was = gear;
        gear = std::clamp(gear + du, 1, kGears);
        if (gear != was) sound::cue(sfx::Cue::UiToggle);
      }
      if (du > 0) fake.target += 10;
      if (du < 0) fake.target = std::max(0.0f, fake.target - 10);
      if (IsKeyPressed(KEY_O)) overview = !overview;
      // C: the next camera (diorama, chase, first person), kept for this
      // profile's next ride.
      if (IsKeyPressed(KEY_C) && !shotMode) {
        camMode = nextCam(camMode);
        roadRig.snapped = false;
        sound::cue(sfx::Cue::UiToggle);
        hud.toast(std::string("Camera: ") + camName(camMode), "C for the next one", 2);
        Profile& p = profiles.list[size_t(profiles.last)];
        p.camera = int(camMode);
        profiles.save();
      }
      // + and -, any time: the difficulty in steps of 10%, kept for this
      // profile's next ride of the same kind; in ERG every target power, 5%
      // at a time, for this ride; in resistance mode the resistance, kept.
      int dd = (pressedAny({KEY_EQUAL, KEY_KP_ADD}) ? 1 : 0) - (pressedAny({KEY_MINUS, KEY_KP_SUBTRACT}) ? 1 : 0);
      if (dd != 0 && !shotMode && tmode == TrainerMode::Erg) {
        ergPct = std::clamp(ergPct + dd * 5, 50, 150);
        fake.ftp = profiles.list[size_t(profiles.last)].ftp * float(ergPct) / 100.0f;
        sound::cue(dd > 0 ? sfx::Cue::Harder : sfx::Cue::Easier);
        hud.toast("Target power " + std::to_string(ergPct) + "%",
                  ergPct < 100 ? "Every target a little easier" : ergPct > 100 ? "Every target a little harder" : "Targets as planned", 2);
      } else if (dd != 0 && !shotMode && tmode == TrainerMode::Resistance) {
        resistancePct = std::clamp(resistancePct + dd * 5, 0, 100);
        sound::cue(dd > 0 ? sfx::Cue::Harder : sfx::Cue::Easier);
        hud.toast("Resistance " + std::to_string(resistancePct) + "%", dd > 0 ? "Harder to turn" : "Easier to turn", 2);
        Profile& p = profiles.list[size_t(profiles.last)];
        if (rideCard >= 0 && rideCard < kRideCards) {
          p.rides[size_t(rideCard)].resistance = resistancePct;
          profiles.save();
        }
      } else if (dd != 0 && !shotMode) {
        int pct = std::clamp(int(std::lround(params.difficulty * 10)) * 10 + dd * 10, 0, 150);
        params.difficulty = float(pct) / 100.0f;
        sound::cue(dd > 0 ? sfx::Cue::Harder : sfx::Cue::Easier);
        hud.toast("Difficulty " + std::to_string(pct) + "%",
                  pct < 100 ? "Hills feel easier" : pct > 100 ? "Hills feel harder" : "Hills as they are", 2);
        Profile& p = profiles.list[size_t(profiles.last)];
        if (rideCard >= 0 && rideCard < kRideCards) {
          p.rides[size_t(rideCard)].difficulty = pct;
          profiles.save();
        }
      }
      if (IsKeyPressed(KEY_SPACE)) paused = !paused, sound::cue(sfx::Cue::UiToggle);
      if (IsKeyPressed(KEY_F1)) showFps = !showFps;
      if (IsKeyPressed(KEY_M)) {
        mix.muted = !mix.muted;
        saveSoundSettings(profiles.dir(), mix);
        hud.toast(mix.muted ? "Sound off" : "Sound on", "M to turn it " + std::string(mix.muted ? "back on" : "off"), 2);
      }
      if (confirmEnd) {
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsKeyPressed(KEY_Y)) endRide();
        else if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_N)) confirmEnd = false;
      } else if (IsKeyPressed(KEY_ESCAPE)) {
        if (ride.distance < 50) state = State::Menu, log.finish();  // barely started: nothing to keep
        else confirmEnd = true;
      }
    }
    if (state == State::Riding) {
      zoom = Clamp(zoom * std::pow(0.9f, GetMouseWheelMove()), 0.35f, 4.0f);
      if (!paused && !confirmEnd && !shotMode) {
        ride.step(stage->course, trainer.watts(stage->course, ride), dt, params, trainer.cadence());
        if (source == PowerSource::Fake) fakeSeconds += dt, log.markFake();
        power3s.add(ride.power, dt);
      }
      log.update(ride, stage->course.startElevation + stage->course.heightAt(ride.s));
      timeClimb();
      // Passing the ghost, or being passed: said once each way, not too often.
      if (!ghost.empty() && !shotMode) {
        bool ok = false;
        float ahead = aheadBy(ghost, ride.distance, ride.time, &ok);
        int side = !ok ? 0 : ahead > 1.5f ? 1 : ahead < -1.5f ? -1 : ghostSide;
        if (ok && side != ghostSide && ride.time > 15) {
          if (ghostSide != 0 && ride.time - ghostToastAt > 20) {
            hud.toast(side > 0 ? "You passed your ghost!" : "Your ghost went past", side > 0 ? "Keep it up" : "Chase it down", 3);
            ghostToastAt = ride.time;
          }
          ghostSide = side;
        }
      }
      intro = std::min(1.0f, intro + dt / 5.0f);
      if (!paused && !confirmEnd && trans < 0) cues.update(ride.s, ride.v);
      // Full detail round the rider, sent a few tiles a frame as they come
      // into range; then, with what's left of the frame's budget, the next
      // stage once it's built: all of it but full detail, then full detail
      // round its start.
      long left = kUploadBudget - stage->streamNear(stage->road.at(ride.s).pos, shotMode ? 0 : kUploadBudget, gfx.streamScale);
      if (!next && nextF.valid() && nextF.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        next = nextF.get();
      if (next && left > 0 && !next->uploadSome(left)) left = 0;
      if (next && left > 0) next->streamNear(next->road.at(0).pos, left, gfx.streamScale);
      // Off the end of the stage: fly out, swap, fly in.
      if (ride.s > stage->course.length && trans < 0 && next && next->uploaded && next->nearPending == 0) trans = 0;
      ride.s = std::min(ride.s, stage->road.last() - 20);
      if (trans >= 0) {
        float before = trans;
        trans += dt / 3.2f;
        if (before < 0.5f && trans >= 0.5f) adoptNext(), rig.snapped = roadRig.snapped = false;
        if (trans >= 1) trans = -1;
      }
      // Passing messages: a new part of the workout, a summit.
      const Segment* seg = stage->course.segmentAt(ride.s);
      int segIdx = seg ? int(seg - stage->course.segments.data()) : -1;
      if (seg && segIdx != lastSeg && ride.s < stage->course.length) {
        bool fresh = lastSeg >= 0 && seg->label != stage->course.segments[size_t(lastSeg)].label;
        if (fresh || ride.distance < 50) {
          char sub[96];
          std::snprintf(sub, sizeof sub, "%.1f km at %.0f%%", seg->length / 1000, seg->grade);
          hud.toast(seg->label.empty() ? stage->course.name : seg->label, sub, 4);
        }
        lastSeg = segIdx;
      }
      if (stage->course.isClimb() && !summitShown && ride.s > stage->course.summitAt()) {
        summitShown = true;
        char sub[96];
        std::snprintf(sub, sizeof sub, "%s  \xC2\xB7  %d m", stage->course.name.c_str(),
                      int(std::lround(stage->course.startElevation + stage->course.top())));
        NewBest nb;
        if (topClimb(&nb)) {
          std::snprintf(sub, sizeof sub, "%s  \xC2\xB7  %s, was %s", nb.what.c_str(), nb.now.c_str(), nb.was.c_str());
          hud.toast("Summit! New best", sub, 7);
        } else {
          hud.toast("Summit!", sub, 6);
        }
        sound::cue(sfx::Cue::Summit);
      }
      // Every quarter of an hour, a reminder to drink, once nothing else is
      // on screen and (mostly) not mid-effort.
      if (!paused && !confirmEnd && !shotMode && !hud.toastShowing() && drink.update(ride.time, seg && seg->effort)) {
        if (young) hud.toast("Time for a drink!", "Grab your bottle and have a few sips", 5);
        else hud.toast("Time for a drink", "A few sips now keeps you going", 5);
        sound::cue(sfx::Cue::UiSelect);
      }
    }

    // Camera: a slow turn round the backdrop in the menus; the rider when riding.
    Stage* view = state == State::Riding ? stage.get() : (backdrop && backdrop->uploaded ? backdrop.get() : nullptr);
    Matrix bike = MatrixIdentity();
    Vector3 riderPos{};
    float blend = 0;
    if (view) {
      BlockView bv = blockOf(*view);
      Vector3 target = bv.centre;
      float far = bv.size * 2.5f;
      float dist = far, yaw = 25 + clock * 3, pitch = 40;
      if (state == State::Riding) {
        bike = rider.pose(stage->road, stage->course, ride);
        riderPos = {bike.m12, bike.m13, bike.m14};
        // The ghost, where it was at this time on its ride: drawn only on
        // this stage, within sight, and until it finishes.
        ghostDraw.on = false;
        if (ghostLoaded && !ghost.empty() && ride.time < ghost.seconds()) {
          float gs = ghost.distanceAt(ride.time) - stageStart;
          if (gs >= 0 && gs < stage->road.last() - 20 && std::fabs(gs - ride.s) < 400) {
            Ride& g = ghostDraw.ride;
            g.s = gs;
            g.v = ghost.speedAt(ride.time);
            if (!paused && !confirmEnd) ghostCrank += dt * (g.v > 0.5f ? 85.0f / 60.0f * 2 * PI : 0);
            g.crank = ghostCrank;
            g.wheel = gs / 0.34f;
            ghostDraw.rider = &ghostRider;
            ghostDraw.bike = ghostRider.pose(stage->road, stage->course, g);
            ghostDraw.on = true;
          }
        }
        rig.follow(*stage, riderPos, ride.s, (frames == 0 || shotMode) ? 10.0f : dt);
        blend = overview ? 0.0f : smoothstep(0.0f, 1.0f, intro);
        if (trans >= 0) blend *= smoothstep(0.0f, 1.0f, std::fabs(trans - 0.5f) * 2);
        target = Vector3Lerp(bv.centre, rig.target, blend);
        dist = far + (100 * zoom - far) * blend;
        yaw = 25 + wrapDeg(rig.yaw - 25) * blend;
        pitch = 36 + 6 * (1 - blend);
      }
      cam.target = target;
      cam.position = Vector3Add(target, cameraOffset(dist, yaw, pitch));
      cam.fovy = kDioramaFov;
      lens.depth = DepthRange{1, 60000, 0, 0};  // the diorama's, from the camera's distance
      bool road = state == State::Riding && onTheRoad(camMode);
      if (road) {
        // Chase or first person: from the whole block (the overview, the
        // fly-in, a stage change) down to the road.
        roadRig.follow(roadShot(camMode, stage->road, ride.s, riderPos, zoom,
                                [&](float x, float z) { return stage->terrain->heightAt(x, z); }),
                       camMode, (frames == 0 || shotMode) ? 10.0f : dt);
        Vector3 overEye = Vector3Add(bv.centre, cameraOffset(far, 25, 42));
        cam.position = Vector3Lerp(overEye, roadRig.shot.eye, blend);
        cam.target = Vector3Lerp(bv.centre, roadRig.shot.target, blend);
        cam.fovy = Lerp(kDioramaFov, roadRig.shot.fovy, blend);
        DepthRange rd = roadDepth(camMode);
        rd.fogEnd = gfx.roadFogEnd;
        lens.depth = lerpDepth(dioramaDepth(Vector3Distance(cam.position, cam.target)), rd, blend);
      }
      int sw = GetScreenWidth(), sh = GetScreenHeight();
      Vector2 sp = state == State::Riding ? GetWorldToScreenEx(riderPos, cam, sw, sh) : Vector2{0, sh * 0.55f};
      lens.focusY = Clamp(Lerp(0.55f, sp.y / float(sh), blend), 0.15f, 0.85f);
      // No tilt-shift from the road: the lens opens out to nothing.
      lens.bandHalf = Lerp(0.16f, road ? 1.2f : 0.06f, blend);
      lens.radius = Lerp(7.0f, road ? 0.0f : 9.0f, blend);
      lens.fade = trans >= 0 ? smoothstep(0.3f, 0.5f, 0.5f - std::fabs(trans - 0.5f)) : 0.0f;
    }

    if (view) {
      light = biome(view->course.biome).light;
      const Terrain& t = *view->terrain;
      renderer.setHorizon({t.centreX, t.centreZ}, t.horizonStart, t.horizonEnd);
    }

    // Sound: what's around, the bike if riding, and the keys in the menus.
    {
      sfx::Scene sc;
      if (view) sc.biome = int(view->course.biome);
      if (state == State::Riding) {
        sc.riding = true;
        sc.paused = paused || confirmEnd;
        sc.mtb = stage->course.bike == Bike::Mtb;
        sc.speed = ride.v, sc.cadence = ride.cadence, sc.power = ride.power;
        sc.grade = stage->course.gradeAt(ride.s);
        sc.crowd = crowdAt(stage->course, ride.s);
      }
      sound::scene(sc);
      sound::mix(mix);
      if (frameState == state && (state == State::Menu || state == State::Results)) {
        if (pressedAny({KEY_UP, KEY_DOWN, KEY_TAB})) sound::cue(sfx::Cue::UiMove);
        if (pressedAny({KEY_LEFT, KEY_RIGHT})) sound::cue(sfx::Cue::UiToggle);
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
          sound::cue(sfx::Cue::UiSelect);
        if (IsKeyPressed(KEY_ESCAPE)) sound::cue(sfx::Cue::UiBack);
      }
    }
    if (!shotMode && !bench) strava.poll(profiles);
    BeginDrawing();
    if (timing) gpuTimer.begin();
    ClearBackground(light.skyTop);
    if (view) {
      float viewRadius = Vector3Distance(cam.position, cam.target) * 0.55f + 120;
      float shadowExtent = Lerp(blockOf(*view).size * 1.4f, 180.0f * zoom, blend);
      Vector3 shadowCentre = cam.target;
      bool withRider = state == State::Riding;
      ViewTuning tune;
      tune.lodDistance = kLodDistance * gfx.lodScale;
      tune.farShadow = gfx.farShadowDistance;
      if (withRider && onTheRoad(camMode)) {
        // From the road the camera sees to the horizon: the land all the
        // way (no view radius), the scenery to where the haze has it, full
        // detail only as far as a wide lens needs it, and shadows round
        // the road ahead.
        viewRadius = 1e9f;
        tune.lodDistance = lodDistanceFor(cam.fovy) * gfx.lodScale;
        tune.sceneryReach = Lerp(1e9f, gfx.roadSceneryReach, blend);
        tune.drawRider = !(camMode == CamMode::Cockpit && blend > 0.9f);
        Vector3 fwd = Vector3Subtract(cam.target, cam.position);
        fwd.y = 0;
        Vector3 ahead = Vector3Add(cam.position, Vector3Scale(Vector3Normalize(fwd), 70));
        shadowCentre = Vector3Lerp(cam.target, ahead, blend);
        shadowExtent = Lerp(blockOf(*view).size * 1.4f, 220.0f, blend);
      }
      renderer.frame(cam, shadowCentre, shadowExtent, light, lens, clock, [&](Material& m, Pass pass) {
        drawStage(*view, renderer, m, pass, cam, blend > 0.98f ? viewRadius : 1e9f, clock,
                  withRider ? &rider : nullptr, withRider ? &ride : nullptr, bike, args.lod, tune,
                  withRider ? ghostDraw : GhostDraw{});
      });
    } else {
      DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), light.skyTop, light.skyHorizon);
    }
    if (state == State::Menu) {
      MenuResult m = menu.frame();
      if (m.start) startRide(m);
      float k = GetScreenHeight() / 1080.0f;
      // Look again now and then: only here, never during a ride.
      if (lookForUpdates && update::checkAgain(updater.state(), GetTime() - lookedAt)) lookForUpdate();
      std::string note = updater.message();  // top left, clear of the menus' key hints
      hud.text(note.empty() ? trainerVersion() : std::string(trainerVersion()) + "  \xC2\xB7  " + note, 24 * k,
               20 * k, 24 * k, kSoft);
      // The launcher (run.sh) starts the game again on exit code 42.
      if (updater.state() == update::Updater::State::Installed && IsKeyPressed(KEY_F5)) restart = true;
    } else if (state == State::Loading) {
      float k = GetScreenHeight() / 1080.0f;
      loadT += dt;
      std::string msg = "Building your mountain";
      for (int i = 0; i < int(loadT * 3) % 4; i++) msg += ".";
      hud.panel({GetScreenWidth() / 2 - 300 * k, GetScreenHeight() / 2 - 50 * k, 600 * k, 100 * k});
      hud.text(msg, GetScreenWidth() / 2.0f - hud.measure("Building your mountain", 40 * k) / 2,
               GetScreenHeight() / 2 - 24 * k, 40 * k, kInk);
    } else if (state == State::Results) {
      results.strava = strava.status(profiles.list[size_t(profiles.last)]);
      {
        const Profile& rp = profiles.list[size_t(profiles.last)];
        if (!realRide(fakeSeconds) && rp.strava.connected() && rp.strava.enabled)
          results.strava = "Not sent to Strava: some of this ride was on the fake trainer";
      }
      if (results.frame()) {
        // Keep the answer with the ride, and set next time's difficulty.
        Profile& p = profiles.list[size_t(profiles.last)];
        Feel f = results.feel();
        RideSummary sum = log.summary(ride);
        sum.feel = f;
        sum.ftpEstimate = float(ftpChange.found);
        if (f != Feel::Unsaid && worthKeeping(sum)) saveRide(profiles.ridesDir(p), sum, true);
        if (f != Feel::Unsaid && rideCard >= 0 && rideCard < kRideCards) {
          WorkoutSpec& w = p.rides[size_t(rideCard)];
          if (feelAdjust() == Adjust::Intensity) w.intensity = nextIntensity(feelNow(), f);
          else if (feelAdjust() == Adjust::Difficulty) w.difficulty = nextDifficulty(feelNow(), f);
        }
        profiles.save();
        state = State::Menu;
        menu.show(3);  // back to the ride screen
      }
    } else if (blend > 0.5f) {
      const float ftp = profiles.list[size_t(profiles.last)].ftp * float(ergPct) / 100.0f;
      std::string note;
      if (tmode == TrainerMode::Erg) {
        const Segment* seg = stage->course.segmentAt(ride.s);
        bool holding = seg && seg->target > 0 && (!hubLive || sent.kind == TrainerAsk::Power);
        note = holding ? "ERG: the trainer holds the power" : seg && seg->target < 0 ? "ERG off for the sprint" : "ERG off: riding the hills";
        if (ergPct != 100) note += "  \xC2\xB7  " + std::to_string(ergPct) + "%";
        cadenceHint.update(ride.cadence, holding && ride.power > 0 && !paused, dt);
      } else if (tmode == TrainerMode::Resistance) {
        note = "Fixed resistance " + std::to_string(resistancePct) + "%";
      } else if (gear > 0) {
        note = "Gear " + std::to_string(gear) + " of " + std::to_string(kGears);
        if (std::fabs(params.difficulty - 1) > 0.01f)
          note += "  \xC2\xB7  difficulty " + std::to_string(int(std::lround(params.difficulty * 100))) + "%";
      }
      if (structured && intensity != 100)
        note += (note.empty() ? "" : "  \xC2\xB7  ") + std::string("intensity ") + std::to_string(intensity) + "%";
      const bool rampTest = rideSpec.mode == Mode::RampTest;
      if (rampTest) note = "Ramp test: Esc when you can't hold it" + (note.empty() ? "" : "  \xC2\xB7  " + note);
      HudGuide guide;
      guide.power = power3s.value();
      guide.zone = powerZone(guide.power, profiles.list[size_t(profiles.last)].ftp);
      guide.young = young;
      guide.cadenceHint = tmode == TrainerMode::Erg && cadenceHint.showing;
      if (const Segment* seg = stage->course.segmentAt(ride.s); seg && seg->target != 0) {
        Pace pace;
        pace.speed = ride.v;
        pace.watts = guide.power;
        pace.ftp = ftp;
        pace.mass = params.mass, pace.crr = params.crr, pace.cda = params.cda, pace.difficulty = params.difficulty;
        guide.step = stepAt({&stage->course, next ? &next->course : nullptr}, ride.s, pace);
        guide.step.progress = StepTimer::progress(stepTimer.elapsed(*seg, ride.time), guide.step.left);
      }
      hud.draw(stage->course, ride, stage->index, params.difficulty, ftp, note, &guide);
      if (showFps) hud.framePanel(frameLines(frameStats.summary(GetMonitorRefreshRate(GetCurrentMonitor()))));
      if (!ghost.empty()) drawGhostChip(hud, ghost, ride, stage->course, stageStart);
      if (confirmEnd) {
        float k = GetScreenHeight() / 1080.0f, W = float(GetScreenWidth()), H = float(GetScreenHeight());
        hud.panel({W / 2 - 380 * k, H / 2 - 90 * k, 760 * k, 180 * k});
        hud.text(rampTest ? "End the test?" : "End the ride?", W / 2, H / 2 - 70 * k, 56 * k, kInk, 1);
        hud.text(rampTest ? "Enter: end and see your FTP     Esc: keep going" : "Enter: end and see how it went     Esc: keep riding",
                 W / 2, H / 2 + 20 * k, 28 * k, kSoft, 1);
      }
    }
    if (timing) {
      rlDrawRenderBatchActive();  // the HUD's 2D batch, so the GPU time covers it
      gpuTimer.end();
    }
    double cpuEnd = GetTime();
    EndDrawing();
    frames++;
    {
      double now = GetTime();
      if (timing) {
        FrameSample f;
        f.frameMs = float((now - frameStart) * 1000);
        f.cpuMs = float((cpuEnd - frameStart) * 1000);
        f.gpuMs = gpuTimer.lastMs();
        f.shadowTris = gDrawn[0] - drawnBefore[0], f.sceneTris = gDrawn[1] - drawnBefore[1];
        frameStats.add(f);
      } else {
        frameStats.clear();
      }
      frameStart = now;
      drawnBefore[0] = gDrawn[0], drawnBefore[1] = gDrawn[1];
    }
    if (bench && state == State::Riding) {
      if (frameMs.empty()) gDrawn[0] = gDrawn[1] = drawnBefore[0] = drawnBefore[1] = 0;
      frameMs.push_back(GetFrameTime() * 1000);
      if (gpuTimer.lastMs() >= 0) gpuMs.push_back(gpuTimer.lastMs());
      if (ride.time > args.bench) break;
    }
    if (shotMode && state != State::Loading && ++shotFrames == 3) {
      TakeScreenshot(args.shot.c_str());
      break;
    }
  }

  if (bench && frameMs.size() > 40) {
    std::vector<float> v(frameMs.begin() + 30, frameMs.end());
    std::sort(v.begin(), v.end());
    float avg = 0;
    for (float x : v) avg += x;
    avg /= float(v.size());
    std::printf("bench: %s quality\n", qualityName(quality));
    std::printf("bench: %.0fk triangles a frame in the shadow pass, %.0fk in the scene\n",
                double(gDrawn[0]) / double(frameMs.size()) / 1000, double(gDrawn[1]) / double(frameMs.size()) / 1000);
    std::printf("bench: %zu frames at %dx%d, average %.1f ms (%.0f fps), median %.1f ms, 95th %.1f ms, worst %.1f ms\n",
                v.size(), GetScreenWidth(), GetScreenHeight(), avg, 1000 / avg, v[v.size() / 2],
                v[size_t(float(v.size()) * 0.95f)], v.back());
    if (gpuMs.size() > 40) {
      std::vector<float> g(gpuMs.begin() + 30, gpuMs.end());
      std::sort(g.begin(), g.end());
      float gavg = 0;
      for (float x : g) gavg += x;
      gavg /= float(g.size());
      std::printf("bench: GPU %.1f ms a frame on average, median %.1f ms, 95th %.1f ms\n", gavg, g[g.size() / 2],
                  g[size_t(float(g.size()) * 0.95f)]);
    }
  }
  if (nextF.valid()) nextF.wait();
  if (backdropF.valid()) backdropF.wait();
  if (stage) stage->unload();
  if (next) next->unload();
  if (backdrop) backdrop->unload();
  if (riderLoaded) rider.unload();
  if (ghostLoaded) ghostRider.unload();
  gpuTimer.unload();
  hud.unload();
  renderer.unload();
  sound::stop();
  CloseWindow();
  return restart ? 42 : 0;
}
