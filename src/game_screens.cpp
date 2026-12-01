// What goes over the world: the menus, loading, the results and the riding
// HUD (see game.h).
#include "game.h"

#include <cmath>

#include "paths.h"

void Game::drawScreens() {
  if (state != State::Riding) menu.closeRideGraphics();  // only ever over a ride
  if (state == State::Menu) drawMenu();
  else if (state == State::Loading) drawLoading();
  else if (state == State::Results) drawResults();
  else if (menu.rideGraphicsOpen()) menu.rideGraphicsFrame();  // G mid-ride: in place of the HUD
  else if (blend > 0.5f) drawRidingHud();
  if (touring) drawTourBanner();
}

void Game::drawMenu() {
  MenuResult m = menu.frame();
  if (m.benchmark) startTour();
  else if (m.start) startRide(m);
  float k = GetScreenHeight() / 1080.0f;
  // Look again now and then: only here, never during a ride.
  if (lookForUpdates && update::checkAgain(updater.state(), GetTime() - lookedAt)) lookForUpdate();
  // Top left, clear of the menus' key hints, on a panel so it reads against
  // the sky: shows at a glance which release the kiosk is running.
  std::string line = update::versionLine(trainerVersion(), updater.message());
  hud.panel({16 * k, 14 * k, hud.measure(line, 26 * k) + 32 * k, 42 * k});
  hud.text(line, 32 * k, 22 * k, 26 * k, kInk);
  // The launcher (run.sh) starts the game again on exit code 42.
  if (updater.state() == update::Updater::State::Installed && IsKeyPressed(KEY_F5)) restart = true;
}

void Game::drawLoading() {
  float k = GetScreenHeight() / 1080.0f;
  loadT += dt;
  std::string msg = "Building your mountain";
  for (int i = 0; i < int(loadT * 3) % 4; i++) msg += ".";
  hud.panel({GetScreenWidth() / 2 - 300 * k, GetScreenHeight() / 2 - 50 * k, 600 * k, 100 * k});
  hud.text(msg, GetScreenWidth() / 2.0f - hud.measure("Building your mountain", 40 * k) / 2,
           GetScreenHeight() / 2 - 24 * k, 40 * k, kInk);
}

void Game::drawResults() {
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
}

void Game::drawRidingHud() {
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
  guide.hrZone = hrZones.update(ride.heartRate, maxHrOf(profiles.list[size_t(profiles.last)]).bpm);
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
  if (showFps) {
    std::vector<std::string> lines = frameLines(frameStats.summary(GetMonitorRefreshRate(GetCurrentMonitor())));
    if (std::string t = tempLine(temps); !t.empty()) lines.push_back(t);
    hud.framePanel(lines);
  }
  if (!ghost.empty()) drawGhostChip(hud, ghost, ride, stage->course, stageStart, hud.belowHeart());
  if (confirmEnd) {
    float k = hudK(), W = float(GetScreenWidth()), H = float(GetScreenHeight());
    hud.panel({W / 2 - 380 * k, H / 2 - 90 * k, 760 * k, 180 * k});
    hud.text(rampTest ? "End the test?" : "End the ride?", W / 2, H / 2 - 70 * k, 56 * k, kInk, 1);
    hud.text(rampTest ? "Enter: end and see your FTP     Esc: keep going" : "Enter: end and see how it went     Esc: keep riding",
             W / 2, H / 2 + 20 * k, 28 * k, kSoft, 1);
  }
}
