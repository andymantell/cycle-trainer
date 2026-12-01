// Starting up, starting and ending a ride, stage swaps, climb timing and
// shutting down (see game.h).
#include "game.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <string>

#include "biome.h"
#include "fit.h"
#include "landform.h"
#include "paths.h"
#include "ride_keep.h"
#include "rlgl.h"
#include "sheet.h"
#include "sound_settings.h"
#include "training.h"
#include "rewards.h"

Game::Game(const Args& a) : args(a) {
  shotMode = !args.shot.empty(), bench = args.bench > 0;
  zoom = args.zoom;
  overview = args.view == "overview";
  showFps = args.fps;
}

int Game::open(Clock::time_point t0) {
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
  hud.load();
  // A graphics driver that can't run the game: stop with an error, so the
  // launcher goes back to the version before if this one is new (run.sh).
  if (!IsWindowReady()) return std::fprintf(stderr, "trainer: couldn't open a window\n"), 3;
  if (!renderer.init(GetScreenWidth(), GetScreenHeight())) {
    std::fprintf(stderr, "trainer: this graphics driver can't draw the game (%s didn't load)\n", renderer.problem().c_str());
    CloseWindow();
    return 3;
  }
  profiles.load();
  if (!profiles.problem.empty()) hud.toast("Profiles", profiles.problem, 12);
  mix = loadSoundSettings(profiles.dir());
  // Render quality: the machine's (the Graphics screen), or --quality for
  // this run; screenshots are Medium unless told, so they don't depend on
  // the machine they're taken on.
  graphics = shotMode ? GraphicsSettings{} : loadGraphicsSettings(profiles.dir());
  // Each stage keeps the shading it was built with.
  if (!args.shading.empty()) graphics.smooth = args.shading == "smooth";
  if (!args.quality.empty() && !parseQuality(args.quality, quality))
    std::fprintf(stderr, "trainer: --quality %s: not low, medium or high; using %s\n", args.quality.c_str(), qualityName(quality));
  appliedQuality = quality;
  gfx = presetFor(quality);
  if (args.msaa >= 0) gfx.msaa = args.msaa;
  if (!renderer.setQuality(gfx.shadowMap, gfx.renderScale, gfx.msaa))
    hud.toast("Graphics", "This graphics card couldn't make the larger shadow map", 8);
  // A ride the last run never ended (it crashed, the power went, or the
  // window was closed mid-ride): file it now, from its journal.
  if (!shotMode && !bench) {
    int n = recoverRides(profiles);
    if (n > 0) hud.toast(n == 1 ? "Ride recovered" : "Rides recovered", "The game stopped mid-ride last time: what was ridden is saved", 10);
  }
  if (!shotMode && !args.noSound) sound::start(mix);
  // Look for a newer release while the menus are up (see updater.h).
  lookForUpdates = !shotMode && !bench && !args.noUpdate;
  if (lookForUpdates) lookForUpdate();
  // The real trainer, found and connected in the background.
  if (!shotMode && !bench && !args.fake) {
    FtmsTrainer::Options o;
    o.prefer = profiles.trainer;  // with two trainers in range, the one ridden last time
    hub = std::make_unique<FtmsTrainer>(makeBlueZ(), o);
    hub->start();
  }
  // A heart rate strap of its own, if there is one (a strap paired to the
  // Hub comes through the hub instead).
  if (!shotMode && !bench && !args.fake) {
    strap = std::make_unique<HeartRateMonitor>(makeBlueZ(), HeartRateMonitor::Options{});
    strap->start();
  }
  std::printf("version %s, data from %s\n", trainerVersion(), dataRoot().c_str());
  std::printf("startup: window %.0f ms, models and shaders %.0f ms\n", tWindow, msSince(tp));

  if (shotMode && args.view == "models") {
    modelSheet(renderer, args.model, args.yaw, args.pitch, args.zoom, args.shot);
    renderer.unload();
    hud.unload();
    CloseWindow();
    return 0;
  }

  menu.setSound(&mix, profiles.dir());
  menu.setGraphics(&graphics, profiles.dir());
  menu.setTrainer(hub.get());
  menu.setPower(!shotMode && !bench ? powerOffered() : std::getenv("TRAINER_POWER") != nullptr);
  menu.show(args.screen);
  // Every release's notes, carried with the build (whats_new.h). The first
  // time a new version starts, its notes open by themselves.
  std::vector<news::Version> notes = news::loadChangelog(dataRoot() + "/changelog.json", trainerVersion());
  bool fresh = !shotMode && !bench && args.screen == 0 &&
               news::showAtStart(trainerVersion(), news::loadSeen(profiles.dir()), notes);
  menu.setNews(std::move(notes));
  if (fresh) {
    menu.show(9);
    news::saveSeen(profiles.dir(), trainerVersion());
  }
  if (!bench && (!shotMode || args.view == "menu" || args.view == "results")) {
    // The ride behind the menus: a random biome and bike (for a --shot,
    // --biome and --bike say which).
    titleSeed = args.seed ? args.seed : unsigned(std::time(nullptr));
    BiomeId b;
    int scenery = shotMode && biomeFromKey(args.biome, &b) ? int(b) + 1 : 0;
    titlePick = pickTitleRide(titleSeed, shotMode ? (args.bike == "mtb" ? 1 : 0) : -1, scenery);
    backdropF = buildTitleStage(titlePick);
  }
  fake.heart = shotMode;  // pictures show a heart rate; real rides only a real one
  cam.up = {0, 1, 0};
  cam.fovy = 18;
  cam.projection = CAMERA_PERSPECTIVE;
  if (!gpuTimer.init()) std::printf("No GPU timer queries: the frame panel shows CPU time only\n");
  frameStart = GetTime();
  tLoad = Clock::now();
  if (bench && args.benchTour) startTour();
  else if ((shotMode && args.view != "menu") || bench) startFromArgs();
  return -1;
}

void Game::lookForUpdate() {
  const char* api = std::getenv("CYCLE_TRAINER_API");  // a stand-in GitHub, for testing
  updater.start(trainerVersion(), exePath(), api ? api : "");
  lookedAt = GetTime();
}

void Game::startRide(const MenuResult& asked, bool buildFirst) {
  const Profile& p = profiles.list[size_t(profiles.last)];
  // A named route brings its own bike, and the free road after its finish
  // carries on through the country it ended in.
  MenuResult m = asked;
  const Route* named = nullptr;
  if (m.classic) {
    named = findRoute(m.spec.route.empty() ? kFirstRoute : m.spec.route);
    if (!named && !routes().empty()) named = &routes().front();
    if (named) m.spec.route = named->id, m.spec.bike = int(named->bike), m.spec.scenery = int(named->stages.back().biome) + 1;
  }
  params.mass = p.mass();
  young = p.young();
  WorkoutSpec road = m.spec;
  if (young) road.obstacles = std::min(road.obstacles, int(kObstaclesGentle));  // half the push for riders under 14
  journey = std::make_unique<Journey>(road, m.classic);
  // (--stage N: a picture of a route's Nth stage.)
  for (int k = 1; k < args.stage && shotMode && journey->route && k < int(journey->route->stages.size()); k++) journey->nextCourse();
  routeFinish = args.stage > 1 && shotMode ? 0 : journey->finishAt();
  finished = false;
  placeNext = 0;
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
  log.start(long(std::time(nullptr)), named ? named->name : modeName(m.spec.mode), p.ftp);
  // Written to disk as it's ridden, in case the game never gets to end it
  // (see recoverRides).
  if (!shotMode && !bench && !touring) {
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
    ghostRider.trailOffset = -0.45f;  // beside the worn line, inside the trees (kTrailClear)
    ghostLoaded = true;
  }
  climbs.clear();
  climbStart = climbFrom = -1;
  stageStart = firstStageLength = 0;
  ghostSide = 0, ghostToastAt = -100;
  if (stage) stage->unload(), stage.reset();
  if (next) next->unload(), next.reset();
  // The menus' next stage can go (another is built after the ride); their
  // own stage stays, for the results and the menus after, less its full
  // detail round the title rider.
  if (backdropNext) backdropNext->unload(), backdropNext.reset();
  if (backdrop) backdrop->streamNear({1e9f, 0, 1e9f}, 0, gfx.streamScale);
  titleFade = -1;
  ride = Ride{};
  ride.v = 4;
  fakeSeconds = 0;
  if (nextF.valid()) nextF.wait();
  if (buildFirst) nextF = buildStageAsync(journey->nextCourse(), 0, gfx.treeDensity, graphics.smooth);
  tLoad = Clock::now();
  state = State::Loading;
  intro = 0;
  rig.snapped = roadRig.snapped = false;
  lastSeg = -1;
  summitShown = false;
  power3s.reset();
  cadenceHint = CadenceHint{};
  hrZones = HrZoneTracker{};
  drink = DrinkPrompt{};
  stepTimer = StepTimer{};
}

// --shot and --bench: straight into the ride the command line asks for.
void Game::startFromArgs() {
  MenuResult m;
  m.start = true;
  const char* modes[] = {"climb", "rolling", "intervals", "random", "classic", "sweetspot", "pyramid", "overunders", "3030", "tempo", "sprints", "endurance", "recovery", "ramp"};
  for (int i = 0; i < kRideCards; i++)
    if (args.mode == modes[i]) m.spec = defaultSpec(cardMode(i)), m.card = i;
  m.classic = args.mode == "classic";
  m.spec.route = args.route;
  m.spec.seed = args.seed ? args.seed : 7;
  m.spec.difficulty = std::clamp(args.difficulty, 0, 150);
  m.spec.control = args.trainerMode == "erg" ? 1 : args.trainerMode == "resistance" ? 2 : 0;
  m.spec.bike = args.bike == "mtb" ? 1 : 0;
  m.spec.obstacles = args.obstacles == "off" ? 0 : args.obstacles == "gentle" ? 1 : 2;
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
Adjust Game::feelAdjust() const {
  if (rideSpec.mode == Mode::RampTest) return Adjust::Nothing;  // it goes to the rider's limit either way
  return structured ? Adjust::Intensity : tmode == TrainerMode::Hills ? Adjust::Difficulty : Adjust::Nothing;
}
int Game::feelNow() const {
  return structured ? int(std::lround(intensity * ergPct / 100.0)) : int(std::lround(params.difficulty * 100));
}

// The ride's over: keep it, then show what it came to.
void Game::endRide() {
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
  // A heart rate held higher than the maximum the zones use raises it
  // (unless the rider typed their own). A --shot's heart rate is made up.
  int newMaxHr = 0;
  if (keep && !shotMode) newMaxHr = maxHrAfterRide(p, heldPeakHr(log.samples()));
  if (newMaxHr > 0) {
    std::printf("max heart rate -> %d bpm\n", newMaxHr);
    if (store) profiles.save();
  }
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
    GhostTrace now = traceFrom(log.samples(), route, sum.start, diff, routeFinish);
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
  results.maxHr = maxHrOf(p).bpm;
  results.hrYoung = p.young();
  if (newMaxHr > 0) results.hrNote = "New max heart rate " + std::to_string(newMaxHr) + ": zones updated";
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
}

// Swap to the stage that's been building, keeping the rider's overrun.
void Game::adoptNext() {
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
    // Hairpins (a trail's switchbacks): where each is tightest.
    const Road& rd = stage->road;
    for (size_t i = 1; i + 1 < rd.pts.size(); i++)
      if (rd.pts[i].hairpin > 0.9f && rd.pts[i].hairpin >= rd.pts[i - 1].hairpin && rd.pts[i].hairpin > rd.pts[i + 1].hairpin)
        std::printf("  hairpin %.0f\n", float(i) - rd.lead);
    for (auto& o : stage->course.obstacles) std::printf("  obstacle %s %.0f-%.0f +%.1f%%\n", obstacleName(o.kind), o.at, o.at + o.length, o.bump);
  }
  ride.s = std::max(0.0f, over);
  stageStart = ride.distance - ride.s;
  if (stage->index == 0) firstStageLength = stage->course.length;
  climbStart = stage->course.isClimb() ? climbStartAt(stage->course) : -1;
  climbFrom = -1;
  stage->streamNear(stage->road.at(ride.s).pos, 0, gfx.streamScale);  // normally already done too
  lastSeg = -1;
  summitShown = false;
  placeNext = 0;
  if (stage->index > 0) sound::cue(sfx::Cue::StageDone);
  cues.stage(stage->course);
  nextF = buildStageAsync(journey->nextCourse(), stage->index + 1, gfx.treeDensity, graphics.smooth);
}

// The first stage is built: ride it (and, for a --shot, ride into it).
void Game::firstStageReady() {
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

// Climb timing: from the low point before the summit to the top.
void Game::timeClimb() {
  if (climbStart >= 0 && climbFrom < 0 && ride.s >= climbStart) climbFrom = ride.time;
}
// At the summit: the time up, and whether it's a personal best.
bool Game::topClimb(NewBest* nb) {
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
}

// Over a named route's finish line: its time, kept with the climbs' as a
// personal best to beat.
void Game::finishRoute() {
  const Route& r = *journey->route;
  ClimbTime t;
  t.key = "route " + r.id;
  t.name = r.name;
  t.seconds = ride.time;
  t.metres = r.gain();
  t.difficulty = int(std::lround(params.difficulty * 100));
  t.when = log.startTime();
  climbs.push_back(t);
  NewBest nb;
  char sub[128];
  if ((realRide(fakeSeconds) || shotMode) && beatsClimb(bests, t, &nb)) {
    std::snprintf(sub, sizeof sub, "%s  \xC2\xB7  %s, was %s", r.name.c_str(), nb.now.c_str(), nb.was.c_str());
    hud.toast("Finish! New best", sub, 9);
  } else {
    std::snprintf(sub, sizeof sub, "%s  \xC2\xB7  %.1f km in %s", r.name.c_str(), routeFinish / 1000, clockText(ride.time).c_str());
    hud.toast("Finish!", sub, 9);
  }
  sound::cue(sfx::Cue::Summit);
}

void Game::benchReport() const {
  if (bench && frameMs.size() > 40) {
    std::vector<float> v(frameMs.begin() + 30, frameMs.end());
    std::sort(v.begin(), v.end());
    float avg = 0;
    for (float x : v) avg += x;
    avg /= float(v.size());
    std::printf("bench: %s quality, antialiasing %s\n", qualityName(quality),
                renderer.msaaSamples() > 1 ? (std::to_string(renderer.msaaSamples()) + "x MSAA + FXAA").c_str() : "FXAA only");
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
}

int Game::close() {
  if (nextF.valid()) nextF.wait();
  if (backdropF.valid()) backdropF.wait();
  if (stage) stage->unload();
  if (next) next->unload();
  if (backdrop) backdrop->unload();
  if (backdropNext) backdropNext->unload();
  if (titleModelLoaded) titleModel.unload();
  if (riderLoaded) rider.unload();
  if (ghostLoaded) ghostRider.unload();
  gpuTimer.unload();
  hud.unload();
  renderer.unload();
  sound::stop();
  CloseWindow();
  return restart ? 42 : 0;
}

void CameraRig::follow(const Stage& st, Vector3 riderPos, float s, float dt) {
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

void StageCues::stage(const Course& c) {
  efforts.clear(), targets.clear(), ends.clear();
  float at = 0;
  for (auto& seg : c.segments) efforts.push_back(seg.effort), targets.push_back(seg.target), ends.push_back(at += seg.length);
  climb = c.isClimb();
  tracker.newStage();
  course = &c;
  obstacles.newStage();
}

void StageCues::update(float s, float v) {
  std::vector<sfx::Cue> out;
  tracker.update(efforts, targets, ends, s, v, out);
  for (sfx::Cue q : out) {
    // A big climb's end is the summit, which has its own fanfare.
    if (climb && (q == sfx::Cue::EndCountdown || q == sfx::Cue::EffortEnd)) continue;
    sound::cue(q);
  }
  // The wheels meeting something on the trail.
  if (course && obstacles.update(*course, s)) sound::cue(sfx::Cue::Obstacle);
}
