// The benchmark (benchmark.h): riding the tour leg by leg, timing the
// frames, and the report at the end (see game.h).
#include "game.h"

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "benchmark.h"
#include "paths.h"

// From the Graphics screen, or --bench tour.
void Game::startTour() {
  const auto& tour = benchTour();
  const BenchLeg& first = tour[0];
  touring = true;
  tourLeg = 0;
  tourT = 0;
  tourReport = BenchReport{};
  tourMs.clear(), tourGpu.clear(), tourAllMs.clear(), tourAllGpu.clear();
  char setup[160];
  std::snprintf(setup, sizeof setup, "%s quality, %s hills, %s, %dx%d", qualityName(quality), graphics.smooth ? "smooth" : "flat",
                renderer.msaaSamples() > 1 ? (std::to_string(renderer.msaaSamples()) + "x MSAA + FXAA").c_str() : "FXAA only",
                GetScreenWidth(), GetScreenHeight());
  tourReport.setup = setup;
  MenuResult m;
  m.start = true;
  m.card = -1;  // nothing to keep for a ride card
  m.spec = benchSpec(first);
  startRide(m, false);
  // Nothing of the rider's own: no ghost, no journal (startRide), no ride kept.
  ghost = GhostTrace{};
  if (ghostLoaded) ghostRider.unload(), ghostLoaded = false;
  tourBike = first.bike;
  nextF = buildStageAsync(benchCourse(first), first.stage, gfx.treeDensity, graphics.smooth);
  // The frame panel up, and every frame as fast as it'll go: not held to
  // the screen's refresh, so faster settings show as more frames.
  tourShowFps = showFps;
  showFps = true;
  if (!bench) ClearWindowState(FLAG_VSYNC_HINT), SetTargetFPS(0);
  std::printf("benchmark: %zu places, %.0f s of riding; %s\n", tour.size(), benchTourSeconds(), setup);
}

// On to the leg's stage (built while the last leg was ridden), just
// before what it's there to show.
void Game::tourSwap() {
  const auto& tour = benchTour();
  const BenchLeg& leg = tour[tourLeg];
  if (stage) stage->unload();
  if (!next) next = nextF.get();
  next->upload();
  stage = std::move(next);
  if (leg.bike != tourBike) {
    rider.unload();
    rider.load(kJerseys[profiles.list[size_t(profiles.last)].jersey], leg.bike);
    tourBike = leg.bike;
  }
  params.crr = bikeCrr(leg.bike), params.cda = bikeCda(leg.bike);
  bool found = false;
  ride = Ride{};
  ride.v = 6;
  ride.s = benchPlace(leg, stage->course, stage->terrain->form, &found);
  stageStart = 0;
  stage->streamNear(stage->road.at(ride.s).pos, 0, gfx.streamScale);
  camMode = leg.camera;
  overview = leg.overview;
  zoom = 1;
  rig.snapped = roadRig.snapped = false;
  intro = 1, trans = -1;
  lastSeg = -1;
  summitShown = false;
  routeFinish = 0, placeNext = 0;
  climbStart = climbFrom = -1;
  cues.stage(stage->course);
  power3s.reset();
  tourT = 0;
  tourMs.clear(), tourGpu.clear();
  std::printf("benchmark %zu/%zu: %s (%s, %.0f m%s)\n", tourLeg + 1, tour.size(), leg.name, stage->course.name.c_str(), ride.s,
              found || leg.seek == Seek::Anywhere ? "" : ", not found: a third of the way");
  if (tourLeg + 1 < tour.size()) {
    const BenchLeg& n = tour[tourLeg + 1];
    nextF = buildStageAsync(benchCourse(n), n.stage, gfx.treeDensity, graphics.smooth);
  }
  state = State::Riding;
}

void Game::tourLoading() {
  if (next || (nextF.valid() && (bench || nextF.wait_for(std::chrono::seconds(0)) == std::future_status::ready))) tourSwap();
}

// A riding frame of the tour: time it, and move on at the end of the leg.
// False: a --bench tour is done.
bool Game::tourFrame() {
  if (IsKeyPressed(KEY_ESCAPE)) {
    endTour(false);
    return !bench;
  }
  const auto& tour = benchTour();
  float ms = GetFrameTime() * 1000;
  tourT += ms / 1000;
  // The first second settles in (the camera, the stage just sent up).
  if (tourT > 1) {
    tourMs.push_back(ms);
    if (gpuTimer.lastMs() >= 0) tourGpu.push_back(gpuTimer.lastMs());
  }
  if (tourT < 1 + tour[tourLeg].secs) return true;
  endLeg();
  if (++tourLeg >= tour.size()) {
    endTour(true);
    return !bench;
  }
  loadT = 0;
  state = State::Loading;
  tourLoading();
  return true;
}

void Game::endLeg() {
  if (tourMs.empty()) return;
  tourReport.legs.push_back({benchTour()[tourLeg].name, benchStats(tourMs, tourGpu)});
  tourAllMs.insert(tourAllMs.end(), tourMs.begin(), tourMs.end());
  tourAllGpu.insert(tourAllGpu.end(), tourGpu.begin(), tourGpu.end());
  tourMs.clear(), tourGpu.clear();
}

// Done (or Esc): the report, here, in the terminal and (from the menus) in
// benchmark.txt beside the profiles; then back to the menus to show it.
void Game::endTour(bool finished) {
  if (!finished && state == State::Riding) endLeg();  // what was timed of the leg it stopped on
  tourReport.finished = finished;
  tourReport.all = benchStats(tourAllMs, tourAllGpu);
  std::vector<std::string> lines = benchText(tourReport);
  for (const std::string& l : lines) std::printf("%s\n", l.c_str());
  if (!bench) {
    std::string path = profiles.dir() + "/benchmark.txt";
    if (FILE* f = std::fopen(path.c_str(), "a")) {
      std::time_t now = std::time(nullptr);
      char when[32];
      std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", std::localtime(&now));
      std::fprintf(f, "%s, version %s\n", when, trainerVersion());
      for (const std::string& l : lines) std::fprintf(f, "%s\n", l.c_str());
      std::fprintf(f, "\n");
      std::fclose(f);
    }
  }
  if (nextF.valid()) {
    nextF.wait();
    nextF.get()->unload();
  }
  if (next) next->unload(), next.reset();
  if (stage) stage->unload(), stage.reset();
  log.finish();
  touring = false;
  overview = false;
  zoom = args.zoom;
  showFps = tourShowFps;
  if (!bench) SetWindowState(FLAG_VSYNC_HINT), SetTargetFPS(60);
  state = State::Menu;
  menu.showBenchmark(tourReport);
}

// Over the tour: which place, how long to go, and how to stop.
void Game::drawTourBanner() {
  const auto& tour = benchTour();
  if (tourLeg >= tour.size()) return;
  float k = GetScreenHeight() / 1080.0f, W = float(GetScreenWidth());
  char line[200];
  float left = std::max(0.0f, 1 + tour[tourLeg].secs - tourT);
  if (state == State::Riding)
    std::snprintf(line, sizeof line, "Benchmark %zu of %zu: %s   \xC2\xB7   %.0f s", tourLeg + 1, tour.size(), tour[tourLeg].name, left);
  else
    std::snprintf(line, sizeof line, "Benchmark %zu of %zu: %s", tourLeg + 1, tour.size(), tour[tourLeg].name);
  std::string hint = "Esc: stop";
  float w = std::max(hud.measure(line, 30 * k), hud.measure(hint, 22 * k)) + 60 * k;
  hud.panel({W / 2 - w / 2, 24 * k, w, 86 * k});
  hud.text(line, W / 2, 34 * k, 30 * k, kInk, 1);
  hud.text(hint, W / 2, 74 * k, 22 * k, kSoft, 1);
  // The zoomed-out leg has no riding HUD; the frame panel still shows.
  if (state == State::Riding && blend <= 0.5f && showFps)
    hud.framePanel(frameLines(frameStats.summary(GetMonitorRefreshRate(GetCurrentMonitor()))));
}
