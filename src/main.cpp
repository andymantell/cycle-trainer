// Cycle trainer: ride workouts as mountains on a smart trainer.
//
//   trainer                         menus, then ride
//   trainer --shot out.png [--secs N] [--mode climb|rolling|intervals|random|classic|
//           sweetspot|pyramid|overunders|3030|tempo|sprints|endurance|recovery|ramp]
//           [--seed S] [--bike road|mtb] [--biome mixed|alpine|autumn|canyon|winter|coast|tuscany|moor]
//           [--view follow|overview|menu|results] [--camera diorama|chase|cockpit] [--zoom Z] [--size WxH]
//   trainer --bench [secs]          ride a climb unattended and print frame times
//   trainer --windowed | --low      a window instead of fullscreen; cheaper shadows
//   trainer ... --difficulty PCT    how much of each uphill to feel (default 100)
//   trainer ... --trainer-mode M    hills (default), erg or resistance
//   trainer ... --lod auto|near|far  level of detail: as normal, or all full / all far stand-ins
//   trainer --no-update             don't look for a newer release
//   trainer --no-sound              don't open the sound card
//   trainer --version               print the version
//   trainer --fake                  don't look for a Bluetooth trainer
//   trainer --ble-scan [secs]       list Bluetooth devices nearby, then exit
//   trainer --ble-test [ADDRESS]    try the trainer: power, cadence, grade, resistance
//
// The game rides with the first FTMS trainer (a Zwift Hub) it finds over
// Bluetooth, and the fake trainer until then; if the real one drops out the
// rider has no power until it's back.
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

#include "ble.h"
#include "ble_tool.h"
#include "biome.h"
#include "camera.h"
#include "course.h"
#include "control.h"
#include "ftms.h"
#include "guidance.h"
#include "hud.h"
#include "menu.h"
#include "noise.h"
#include "paths.h"
#include "profile.h"
#include "raylib.h"
#include "raymath.h"
#include "renderer.h"
#include "fit.h"
#include "ftp.h"
#include "results.h"
#include "training.h"
#include "strava_queue.h"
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
  float secs = 0, zoom = 1, bench = 0;
  int difficulty = 100;
  std::string trainerMode = "hills";  // --trainer-mode hills|erg|resistance
  unsigned seed = 0;
  int w = 0, h = 0;
  bool windowed = false, low = false, noUpdate = false, fake = false, noSound = false;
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
    else if (s == "--mode") a.mode = next();
    else if (s == "--seed") a.seed = unsigned(std::stoul(next()));
    else if (s == "--bike") a.bike = next();
    else if (s == "--biome") a.biome = next();
    else if (s == "--view") a.view = next();
    else if (s == "--camera") a.camera = next();
    else if (s == "--zoom") a.zoom = std::stof(next());
    else if (s == "--size") std::sscanf(next().c_str(), "%dx%d", &a.w, &a.h);
    else if (s == "--windowed") a.windowed = true;
    else if (s == "--low") a.low = true;
    else if (s == "--no-update") a.noUpdate = true;
    else if (s == "--fake") a.fake = true;
    else if (s == "--no-sound") a.noSound = true;
    else if (s == "--screen") a.screen = std::stoi(next());
    else if (s == "--model") a.model = next();
    else if (s == "--yaw") a.yaw = std::stof(next());
    else if (s == "--pitch") a.pitch = std::stof(next());
    else if (s == "--lod") a.lod = next();
    else if (s == "--difficulty") a.difficulty = std::stoi(next());
    else if (s == "--trainer-mode") a.trainerMode = next();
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
  float lodDistance = kLodDistance, sceneryReach = 1e9f;
  bool drawRider = true;
};

// Triangles sent to the GPU, per pass, since the last reset (for --bench).
long gDrawn[2] = {0, 0};

void drawStage(Stage& st, Renderer& r, Material& mat, Pass pass, const Camera3D& cam, float viewRadius, float clock,
               const Rider* rider, const Ride* ride, Matrix bike, const std::string& lod, const ViewTuning& tune) {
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
  v.forceFar = lod == "far";
  v.forceNear = lod == "near";
  auto draw = [&](const std::vector<Tile>& tiles, bool scenery) {
    for (auto& tile : tiles)
      if (const Mesh* m = tileMesh(tile, v, scenery)) {
        gDrawn[pass == Pass::Scene] += m->triangleCount;
        DrawMesh(*m, mat, MatrixIdentity());
      }
  };
  draw(st.terrain->tiles, false);
  draw(st.scenery.tiles, true);
  if (pass == Pass::Scene) {
    // The land out to the horizon: only in view of the camera (no shadows
    // out there), however far away.
    for (auto& tile : st.terrain->skirt)
      if (boxInView(tile.box, v.viewProj, 2.0f)) {
        gDrawn[1] += tile.mesh.triangleCount;
        DrawMesh(tile.mesh, mat, MatrixIdentity());
      }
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
  if (!renderer.init(GetScreenWidth(), GetScreenHeight(), args.low ? 0 : 1)) {
    std::fprintf(stderr, "trainer: this graphics driver can't draw the game (%s didn't load)\n", renderer.problem().c_str());
    CloseWindow();
    return 3;
  }
  Profiles profiles;
  profiles.load();
  if (!profiles.problem.empty()) hud.toast("Profiles", profiles.problem, 12);
  sfx::Mix mix = loadSoundSettings(profiles.dir());
  if (!shotMode && !args.noSound) sound::start(mix);
  // Look for a newer release while the menus are up (see updater.h).
  update::Updater updater;
  if (!shotMode && !bench && !args.noUpdate) {
    const char* api = std::getenv("CYCLE_TRAINER_API");  // a stand-in GitHub, for testing
    updater.start(trainerVersion(), exePath(), api ? api : "");
  }
  bool restart = false;
  // The real trainer, found and connected in the background.
  std::unique_ptr<FtmsTrainer> hub;
  if (!shotMode && !bench && !args.fake) {
    hub = std::make_unique<FtmsTrainer>(makeBlueZ(), FtmsTrainer::Options{});
    hub->start();
  }
  bool hubLive = false;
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
    backdropF = buildStageAsync(j.nextCourse(), 0);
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
  RideParams params;
  CameraRig rig;
  CamMode camMode = CamMode::Diorama;  // the profile's, or --camera's
  RoadRig roadRig;                     // chase and first person
  Camera3D cam{};
  cam.up = {0, 1, 0};
  cam.fovy = 18;
  cam.projection = CAMERA_PERSPECTIVE;
  float zoom = args.zoom, clock = 0, intro = 0, trans = -1, loadT = 0;
  bool paused = false, overview = args.view == "overview", showFps = false;
  int lastSeg = -1;
  bool summitShown = false;
  std::vector<float> frameMs;
  auto tLoad = Clock::now();

  int rideCard = -1;  // which ride-screen card the ride came from, for saving a difficulty change
  // How this ride uses the trainer (control.h), and what +/- change in each way.
  TrainerMode tmode = TrainerMode::Hills;
  int resistancePct = 30;
  int ergPct = 100;  // ERG: every target as a share of the plan
  bool young = false;
  int gear = 0;  // the virtual gear, 1..kGears; 0 when gears are off (see control.h)
  // Mid-workout guidance (guidance.h).
  PowerAverage power3s;
  CadenceHint cadenceHint;
  DrinkPrompt drink;
  StepTimer stepTimer;
  WorkoutSpec rideSpec;  // what the ride was asked to be
  FtpChange ftpChange;   // what it did to the rider's FTP (ftp.h)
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
    log.start(long(std::time(nullptr)), m.classic ? "Col des Marmottes" : modeName(m.spec.mode), p.ftp);
    fake.target = std::round(p.ftp * 0.85f / 5) * 5;
    fake.ftp = p.ftp;
    if (riderLoaded) rider.unload();
    rider.load(kJerseys[p.jersey], Bike(m.spec.bike));
    riderLoaded = true;
    if (stage) stage->unload(), stage.reset();
    if (next) next->unload(), next.reset();
    ride = Ride{};
    ride.v = 4;
    fakeSeconds = 0;
    if (nextF.valid()) nextF.wait();
    nextF = buildStageAsync(journey->nextCourse(), 0);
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
    const char* modes[] = {"climb", "rolling", "intervals", "random", "classic", "sweetspot", "pyramid", "overunders", "3030", "tempo", "sprints", "endurance", "recovery", "ramp"};
    for (int i = 0; i < kRideCards; i++)
      if (args.mode == modes[i]) m.spec = defaultSpec(cardMode(i)), m.card = i;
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

  // The ride's over: keep it, then show what it came to.
  auto endRide = [&]() {
    Profile& p = profiles.list[size_t(profiles.last)];
    if (p.id.empty()) profiles.save();  // gives it an id for its ride folder
    RideSummary sum = log.summary(ride);
    bool keep = worthKeeping(sum);
    // A ramp test sets the FTP; any other ride can raise it. Not on the
    // fake trainer, whose power is made up.
    ftpChange = {};
    if (realRide(fakeSeconds)) ftpChange = ftpAfterRide(p.ftp, sum, log.samples(), rideSpec);
    sum.ftpEstimate = float(ftpChange.found);
    if (keep && ftpChange.changed()) {
      std::printf("FTP %d W -> %d W%s\n", ftpChange.from, ftpChange.to, ftpChange.ramp ? " (ramp test)" : "");
      p.ftp = float(ftpChange.to);
      profiles.save();
    }
    results.ftp = keep ? ftpChange.line() : "";
    if (keep && !saveRide(profiles.ridesDir(p), sum)) std::printf("couldn't save the ride to %s\n", profiles.ridesDir(p).c_str());
    if (keep) {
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
    results.open(sum, log.samples(), p.name, diff, keep);
    {
      // How the week's going, and (adults) what this ride added.
      auto all = loadRides(profiles.ridesDir(p));
      const char* fake = std::getenv("TRAINER_NOW");
      long now = fake ? std::atol(fake) : long(std::time(nullptr));
      auto wk = recentWeeks(all, p.ftp, now, 1, p.weeklyGoal);
      results.week = weekProgressText(wk.back().rides, p.weeklyGoal, weekStreak(all, now, p.weeklyGoal));
      if (!p.young()) results.load = rideLoad(sum, p.ftp);
    }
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
    ride.s = std::max(0.0f, over);
    stage->streamNear(stage->road.at(ride.s).pos, 0);  // normally already done too
    lastSeg = -1;
    summitShown = false;
    if (stage->index > 0) sound::cue(sfx::Cue::StageDone);
    cues.stage(stage->course);
    nextF = buildStageAsync(journey->nextCourse(), stage->index + 1);
  };

  int frames = 0, shotFrames = 0;
  while (!WindowShouldClose() && !menu.quit && !restart) {
    float dt = shotMode ? 1.0f / 60 : std::min(GetFrameTime(), 0.05f);
    State frameState = state;  // for the menu sounds: not the key that ended a ride
    clock += dt;
    // Ride the real trainer while it's there, the fake one otherwise.
    if (hub && hub->live() != hubLive) {
      hubLive = !hubLive;
      haveSent = false;
      if (hubLive) hubSeen = true;
      if (hubLive) hud.toast(hub->name() + " connected", "Pedal to ride", 3);
      else hud.toast("Trainer disconnected", "No power until it's back", 4);
      std::printf("%s\n", hub->status().c_str());
    }
    const PowerSource source = powerSource(hubLive, hubSeen);
    Trainer& trainer = source == PowerSource::Trainer ? static_cast<Trainer&>(*hub)
                       : source == PowerSource::Fake ? static_cast<Trainer&>(fake) : silent;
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
      if (shotMode) {
        // Ride the first N seconds without drawing, building stages as needed.
        for (float t = 0; t < args.secs; t += 1.0f / 60) {
          ride.step(stage->course, fake.watts(stage->course, ride), 1.0f / 60, params);
          log.update(ride, stage->course.startElevation + stage->course.heightAt(ride.s));
          power3s.add(ride.power, 1.0f / 60);
          if (const Segment* sg = stage->course.segmentAt(ride.s)) stepTimer.elapsed(*sg, ride.time);
          if (ride.s > stage->course.length) adoptNext();
        }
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
        if (ride.distance < 50) state = State::Menu;  // barely started: nothing to keep
        else confirmEnd = true;
      }
    }
    if (state == State::Riding) {
      zoom = Clamp(zoom * std::pow(0.9f, GetMouseWheelMove()), 0.35f, 4.0f);
      if (!paused && !confirmEnd && !shotMode) {
        ride.step(stage->course, trainer.watts(stage->course, ride), dt, params, trainer.cadence());
        if (source == PowerSource::Fake) fakeSeconds += dt;
        power3s.add(ride.power, dt);
      }
      log.update(ride, stage->course.startElevation + stage->course.heightAt(ride.s));
      intro = std::min(1.0f, intro + dt / 5.0f);
      if (!paused && !confirmEnd && trans < 0) cues.update(ride.s, ride.v);
      // Full detail round the rider, sent a few tiles a frame as they come
      // into range; then, with what's left of the frame's budget, the next
      // stage once it's built: all of it but full detail, then full detail
      // round its start.
      long left = kUploadBudget - stage->streamNear(stage->road.at(ride.s).pos, shotMode ? 0 : kUploadBudget);
      if (!next && nextF.valid() && nextF.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        next = nextF.get();
      if (next && left > 0 && !next->uploadSome(left)) left = 0;
      if (next && left > 0) next->streamNear(next->road.at(0).pos, left);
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
        hud.toast("Summit!", sub, 6);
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
        lens.depth = lerpDepth(dioramaDepth(Vector3Distance(cam.position, cam.target)), roadDepth(camMode), blend);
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
    ClearBackground(light.skyTop);
    if (view) {
      float viewRadius = Vector3Distance(cam.position, cam.target) * 0.55f + 120;
      float shadowExtent = Lerp(blockOf(*view).size * 1.4f, 180.0f * zoom, blend);
      Vector3 shadowCentre = cam.target;
      bool withRider = state == State::Riding;
      ViewTuning tune;
      if (withRider && onTheRoad(camMode)) {
        // From the road the camera sees to the horizon: the land all the
        // way (no view radius), the scenery to where the haze has it, full
        // detail only as far as a wide lens needs it, and shadows round
        // the road ahead.
        viewRadius = 1e9f;
        tune.lodDistance = lodDistanceFor(cam.fovy);
        tune.sceneryReach = Lerp(1e9f, kRoadSceneryReach, blend);
        tune.drawRider = !(camMode == CamMode::Cockpit && blend > 0.9f);
        Vector3 fwd = Vector3Subtract(cam.target, cam.position);
        fwd.y = 0;
        Vector3 ahead = Vector3Add(cam.position, Vector3Scale(Vector3Normalize(fwd), 70));
        shadowCentre = Vector3Lerp(cam.target, ahead, blend);
        shadowExtent = Lerp(blockOf(*view).size * 1.4f, 220.0f, blend);
      }
      renderer.frame(cam, shadowCentre, shadowExtent, light, lens, clock, [&](Material& m, Pass pass) {
        drawStage(*view, renderer, m, pass, cam, blend > 0.98f ? viewRadius : 1e9f, clock,
                  withRider ? &rider : nullptr, withRider ? &ride : nullptr, bike, args.lod, tune);
      });
    } else {
      DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), light.skyTop, light.skyHorizon);
    }
    if (state == State::Menu) {
      MenuResult m = menu.frame();
      if (m.start) startRide(m);
      float k = GetScreenHeight() / 1080.0f;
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
        // (Only hills use the difficulty; the other modes have their own +/-.)
        if (f != Feel::Unsaid && rideCard >= 0 && rideCard < kRideCards && tmode == TrainerMode::Hills) {
          int& d = p.rides[size_t(rideCard)].difficulty;
          d = nextDifficulty(int(std::lround(params.difficulty * 100)), f);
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
      hud.draw(stage->course, ride, stage->index, showFps || bench ? float(GetFPS()) : 0, params.difficulty, ftp, note,
               &guide);
      if (confirmEnd) {
        float k = GetScreenHeight() / 1080.0f, W = float(GetScreenWidth()), H = float(GetScreenHeight());
        hud.panel({W / 2 - 380 * k, H / 2 - 90 * k, 760 * k, 180 * k});
        hud.text(rampTest ? "End the test?" : "End the ride?", W / 2, H / 2 - 70 * k, 56 * k, kInk, 1);
        hud.text(rampTest ? "Enter: end and see your FTP     Esc: keep going" : "Enter: end and see how it went     Esc: keep riding",
                 W / 2, H / 2 + 20 * k, 28 * k, kSoft, 1);
      }
    }
    EndDrawing();
    frames++;
    if (bench && state == State::Riding) {
      if (frameMs.empty()) gDrawn[0] = gDrawn[1] = 0;
      frameMs.push_back(GetFrameTime() * 1000);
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
    std::printf("bench: %.0fk triangles a frame in the shadow pass, %.0fk in the scene\n",
                double(gDrawn[0]) / double(frameMs.size()) / 1000, double(gDrawn[1]) / double(frameMs.size()) / 1000);
    std::printf("bench: %zu frames at %dx%d, average %.1f ms (%.0f fps), median %.1f ms, 95th %.1f ms, worst %.1f ms\n",
                v.size(), GetScreenWidth(), GetScreenHeight(), avg, 1000 / avg, v[v.size() / 2],
                v[size_t(float(v.size()) * 0.95f)], v.back());
  }
  if (nextF.valid()) nextF.wait();
  if (backdropF.valid()) backdropF.wait();
  if (stage) stage->unload();
  if (next) next->unload();
  if (backdrop) backdrop->unload();
  if (riderLoaded) rider.unload();
  hud.unload();
  renderer.unload();
  sound::stop();
  CloseWindow();
  return restart ? 42 : 0;
}
