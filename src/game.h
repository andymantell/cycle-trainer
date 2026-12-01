#pragma once
// The game: the menus, a ride and its results, one frame at a time.
//
// What used to be one long main(): Game holds everything a run keeps, and
// its parts live in their own files:
//   game.cpp          starting up, starting and ending a ride, stage swaps, climb timing, shutting down
//   game_frame.cpp    a frame: the trainer, the riding keys, riding, sound, frame timing
//   game_camera.cpp   where the camera is, and drawing the world
//   game_screens.cpp  what goes over the world: menus, loading, results, the riding HUD
//   game_bench.cpp    the benchmark: riding its tour, timing it, the report
// main.cpp starts it and runs the frames; stage_draw.* draws a stage.

#include <chrono>
#include <cmath>
#include <future>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include "args.h"
#include "benchmark.h"
#include "bests.h"
#include "camera.h"
#include "control.h"
#include "course.h"
#include "frame_stats.h"
#include "ftms.h"
#include "ftp.h"
#include "ghost.h"
#include "gpu_timer.h"
#include "graphics.h"
#include "guidance.h"
#include "heart_rate.h"
#include "hr_zones.h"
#include "hud.h"
#include "menu.h"
#include "noise.h"
#include "obstacle.h"
#include "profile.h"
#include "raylib.h"
#include "raymath.h"
#include "renderer.h"
#include "results.h"
#include "ride.h"
#include "ride_log.h"
#include "rider.h"
#include "sound.h"
#include "stage.h"
#include "temps.h"
#include "stage_draw.h"
#include "strava_queue.h"
#include "title_ride.h"
#include "updater.h"
#include "workout.h"

using Clock = std::chrono::steady_clock;
inline float msSince(Clock::time_point t) { return std::chrono::duration<float, std::milli>(Clock::now() - t).count(); }
inline bool pressedAny(std::initializer_list<int> keys) {
  for (int k : keys)
    if (IsKeyPressed(k) || IsKeyPressedRepeat(k)) return true;
  return false;
}

// Where the camera sits relative to what it looks at.
inline Vector3 cameraOffset(float dist, float yawDeg, float pitchDeg) {
  float yaw = yawDeg * DEG2RAD, pitch = pitchDeg * DEG2RAD;
  return {dist * std::sin(yaw) * std::cos(pitch), dist * std::sin(pitch), -dist * std::cos(yaw) * std::cos(pitch)};
}

inline float wrapDeg(float a) {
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
  void follow(const Stage& st, Vector3 riderPos, float s, float dt);
};

// The interval cues for the stage being ridden.
struct StageCues {
  sfx::CueTracker tracker;
  std::vector<bool> efforts;
  std::vector<float> targets, ends;
  bool climb = false;
  const Course* course = nullptr;
  ObstacleWatch obstacles;  // the wheels meeting something on a trail
  void stage(const Course& c);
  void update(float s, float v);
};

// No power: what a real trainer that has dropped out reads as.
struct NoTrainer : Trainer {
  std::string name() const override { return "No trainer"; }
  float watts(const Course&, const Ride&) override { return 0; }
  float cadence() const override { return 0; }
};

class Game {
 public:
  explicit Game(const Args& a);
  // Opens the window and everything else. -1: go on to the frames;
  // otherwise stop with that exit code.
  int open(Clock::time_point t0);
  bool running() const { return !WindowShouldClose() && !menu.quit && !restart; }
  // One frame; false when a --shot or --bench run is done.
  bool frame();
  void benchReport() const;
  // Frees everything; the exit code (42: start again, for an update).
  int close();
  // Shut down or Restart, if the rider chose one on the menus (main asks
  // logind once close() is done).
  PowerAction power() const { return menu.power; }

 private:
  enum class State { Menu, Loading, Riding, Results };

  // game.cpp
  void lookForUpdate();
  // buildFirst false: the caller builds the first stage (the benchmark).
  void startRide(const MenuResult& m, bool buildFirst = true);
  void startFromArgs();
  Adjust feelAdjust() const;
  int feelNow() const;
  void endRide();
  void adoptNext();
  void firstStageReady();
  void timeClimb();
  bool topClimb(NewBest* nb);
  void finishRoute();
  // game_frame.cpp
  void talkToTrainer();
  Trainer& trainer();
  void rideKeys();
  void rideOn();
  void playSound(State frameState);
  void timeFrame(double cpuEnd);
  // game_title.cpp: the ride behind the menus. Build a pick's stage;
  // take in stages as they're built, and ride on a frame; whether it's showing.
  std::future<std::unique_ptr<Stage>> buildTitleStage(const TitlePick& p);
  void titleRide();
  bool titleShowing() const;
  // game_camera.cpp
  void placeCamera();
  void drawWorld();
  // game_screens.cpp
  void drawScreens();
  void drawMenu();
  void drawLoading();
  void drawResults();
  void drawRidingHud();
  // game_bench.cpp
  void startTour();
  void tourSwap();
  void tourLoading();
  bool tourFrame();
  void endLeg();
  void endTour(bool finished);
  void drawTourBanner();

  Args args;
  bool shotMode = false, bench = false;
  Hud hud;
  Renderer renderer;
  Profiles profiles;
  sfx::Mix mix;
  // Render quality: the machine's (the Graphics screen), or --quality for this run.
  // And the land's shading (flat unless set), or --shading for this run.
  GraphicsSettings graphics;
  Quality& quality = graphics.quality;
  Quality appliedQuality = Quality::Medium;
  GraphicsPreset gfx;
  // Look for a newer release while the menus are up (see updater.h).
  update::Updater updater;
  bool lookForUpdates = false;
  double lookedAt = 0;  // GetTime() when the last look began
  bool restart = false;
  // The real trainer, found and connected in the background.
  std::unique_ptr<FtmsTrainer> hub;
  // A heart rate strap of its own, if there is one (a strap paired to the
  // Hub comes through the hub instead).
  std::unique_ptr<HeartRateMonitor> strap;
  bool hubLive = false, strapLive = false;
  bool hubSeen = false;   // a real trainer has been ridden this run: no more fake power (see powerSource)
  float fakeSeconds = 0;  // of this ride, ridden on the fake trainer: such a ride stays off Strava
  NoTrainer silent;
  PowerSource source = PowerSource::None;
  TrainerAsk sent;        // what the trainer was last asked
  bool haveSent = false;  // false: ask again, whatever it was

  Light light;
  Lens lens;
  Menu menu{profiles, hud};
  StageCues cues;
  State state = State::Menu;
  RideLog log;
  ResultsScreen results{hud};
  bool confirmEnd = false;  // Esc mid-ride asks first
  StravaQueue strava;

  // The ride behind the menus (title_ride.h): the stage it's on, the next
  // one (built from half way along, sent to the GPU near the end), the
  // rider, and the chase camera on it.
  std::unique_ptr<Stage> backdrop, backdropNext;
  std::future<std::unique_ptr<Stage>> backdropF;
  TitlePick titlePick, titleNextPick;
  TitleRider titleRider;
  Rider titleModel;
  bool titleModelLoaded = false;
  Bike titleModelBike = Bike::Road;
  RoadRig titleRig;
  float titleFade = -1;  // 0..1 through the white-out to the next stage; -1 none
  unsigned titleSeed = 0;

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
  float zoom = 1, clock = 0, intro = 0, trans = -1, loadT = 0;
  bool paused = false, overview = false, showFps = false;
  int lastSeg = -1;
  bool summitShown = false;
  std::vector<float> frameMs, gpuMs;
  // F1's frame-time panel (and --bench): CPU and GPU time a frame.
  FrameStats frameStats;
  GpuTimer gpuTimer;
  Temps temps;          // GPU/CPU temperatures for the F1 panel, read once a second
  double tempsAt = -10;  // when they were last read
  double frameStart = 0;
  long drawnBefore[2] = {0, 0};
  Clock::time_point tLoad;

  int rideCard = -1;  // which ride-screen card the ride came from, for saving a difficulty change
  // How this ride uses the trainer (control.h), and what +/- change in each way.
  TrainerMode tmode = TrainerMode::Hills;
  int resistancePct = 30;
  int ergPct = 100;         // ERG: every target as a share of the plan
  bool structured = false;  // a session with target powers: the feel answer steps its intensity
  int intensity = 100;      // that session's intensity (WorkoutSpec::intensity)
  bool young = false;
  int gear = 0;  // the virtual gear, 1..kGears; 0 when gears are off (see control.h)
  // Mid-workout guidance (guidance.h).
  PowerAverage power3s;
  CadenceHint cadenceHint;
  HrZoneTracker hrZones;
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
  int ghostSide = 0;     // +1 ahead of it, -1 behind, 0 not yet said
  float stageStart = 0;  // the ride's distance at the start of this stage
  float firstStageLength = 0;
  // A named route (route.h): how far along the ride its finish line is (0:
  // none), whether it's been crossed, and the next of this stage's places to name.
  float routeFinish = 0;
  bool finished = false;
  size_t placeNext = 0;
  std::vector<ClimbTime> climbs;          // the climbs topped this ride
  float climbStart = -1, climbFrom = -1;  // this stage's climb: where its timing starts, and when it did

  // This frame's.
  float dt = 0;
  bool timing = false;  // CPU and GPU time measured this frame
  Stage* view = nullptr;  // what's drawn: the stage being ridden, or the backdrop
  Matrix bike = MatrixIdentity();
  Vector3 riderPos{};
  float blend = 0;  // 0 looking at the whole block, 1 at the rider
  int frames = 0, shotFrames = 0;

  // The benchmark (benchmark.h), from the Graphics screen or --bench tour.
  bool touring = false;
  size_t tourLeg = 0;
  float tourT = 0;  // seconds into this leg, by the frames' own times
  Bike tourBike = Bike::Road;  // the rider's bike as loaded
  bool tourShowFps = false;    // F1's panel as it was before
  std::vector<float> tourMs, tourGpu, tourAllMs, tourAllGpu;
  BenchReport tourReport;
};
