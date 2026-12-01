// A frame: the trainer, the riding keys, riding, sound and frame timing
// (see game.h).
#include "game.h"

#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "rlgl.h"
#include "sound_settings.h"

namespace {

// How thick the summit crowd is at s: building over the last 450 m, where
// the fans stand, and thinning on the way down.
float crowdAt(const Course& c, float s) {
  if (!c.isClimb()) return 0;
  float top = c.summitAt();
  return s < top ? smoothstep(top - 480, top - 30, s) : 1 - smoothstep(top, top + 150, s);
}

// The mouse pointer, drawn by the game: on the kiosk (a bare X server, no
// desktop) the system pointer didn't show. It appears when the mouse moves
// and fades out of the way three seconds after it stops.
void drawPointer() {
  static bool hidSystemPointer = false;
  static double lastMoved = -100;
  if (!hidSystemPointer) HideCursor(), hidSystemPointer = true;  // not two of them
  Vector2 d = GetMouseDelta();
  if (d.x != 0 || d.y != 0 || IsMouseButtonDown(MOUSE_BUTTON_LEFT)) lastMoved = GetTime();
  float a = 1 - smoothstep(3.0f, 3.5f, float(GetTime() - lastMoved));
  if (a <= 0) return;
  float k = std::max(1.0f, GetScreenHeight() / 1080.0f);
  Vector2 p = GetMousePosition();
  auto at = [&](float x, float y) { return Vector2{p.x + x * k, p.y + y * k}; };
  Vector2 tip = at(0, 0), bottom = at(0, 22), side = at(15, 16);
  DrawTriangle(tip, bottom, side, Fade(WHITE, a));
  DrawTriangleLines(tip, bottom, side, Fade(BLACK, a));
}

}  // namespace

bool Game::frame() {
  timing = (showFps || bench || touring) && state == State::Riding;
  dt = shotMode ? 1.0f / 60 : std::min(GetFrameTime(), 0.05f);
  State frameState = state;  // for the menu sounds: not the key that ended a ride
  clock += dt;
  talkToTrainer();
  if (IsWindowResized()) renderer.resize(GetScreenWidth(), GetScreenHeight());
  if (quality != appliedQuality) {
    // Changed on the Graphics screen: the picture changes now, behind the
    // menu; the tree density with the next stage built.
    appliedQuality = quality;
    gfx = presetFor(quality);
    if (args.msaa >= 0) gfx.msaa = args.msaa;
    if (!renderer.setQuality(gfx.shadowMap, gfx.renderScale, gfx.msaa))
      hud.toast("Graphics", "This graphics card couldn't make the larger shadow map", 8);
  }
  titleRide();

  if (state == State::Loading && touring) tourLoading();
  else if (state == State::Loading && nextF.valid() &&
      (shotMode || bench || nextF.wait_for(std::chrono::seconds(0)) == std::future_status::ready))
    firstStageReady();

  // G's Graphics screen over the ride takes the keys while it's up (see drawScreens).
  if (state == State::Riding && !touring && !menu.rideGraphicsOpen()) rideKeys();
  if (state == State::Riding) rideOn();

  placeCamera();
  playSound(frameState);
  if (!shotMode && !bench) strava.poll(profiles);
  BeginDrawing();
  if (timing) gpuTimer.begin();
  drawWorld();
  drawScreens();
  if (timing) {
    rlDrawRenderBatchActive();  // the HUD's 2D batch, so the GPU time covers it
    gpuTimer.end();
  }
  if (!shotMode && !bench) drawPointer();
  double cpuEnd = GetTime();
  EndDrawing();
  frames++;
  timeFrame(cpuEnd);
  if (touring && state == State::Riding && !tourFrame()) return false;
  if (bench && !touring && state == State::Riding) {
    if (frameMs.empty()) gDrawn[0] = gDrawn[1] = drawnBefore[0] = drawnBefore[1] = 0;
    frameMs.push_back(GetFrameTime() * 1000);
    if (gpuTimer.lastMs() >= 0) gpuMs.push_back(gpuTimer.lastMs());
    if (ride.time > args.bench) return false;
  }
  if (shotMode && state != State::Loading && ++shotFrames == 3) {
    TakeScreenshot(args.shot.c_str());
    return false;
  }
  return true;
}

// Ride the real trainer while it's there, the fake one otherwise, and tell
// it what the road (or the workout) asks for.
void Game::talkToTrainer() {
  if (hub && hub->live() != hubLive) {
    hubLive = !hubLive;
    haveSent = false;
    if (hubLive) hubSeen = true;
    if (hubLive && hub->address() != profiles.trainer) profiles.trainer = hub->address(), profiles.save();
    if (hubLive) hud.toast(hub->name() + " connected", "Pedal to ride", 3);
    else hud.toast("Trainer disconnected", "No power until it's back", 4);
    std::printf("%s\n", hub->status().c_str());
  }
  source = powerSource(hubLive, hubSeen);
  if (strap && strap->live() != strapLive) {
    strapLive = !strapLive;
    if (strapLive) hud.toast(strap->name() + " connected", "Heart rate on", 3);
    std::printf("%s\n", strap->status().c_str());
  }
  ride.heartRate = float(pickHeartRate(strap ? strap->bpm() : 0, trainer().heartRate()));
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
}

Trainer& Game::trainer() {
  return source == PowerSource::Trainer ? static_cast<Trainer&>(*hub)
         : source == PowerSource::Fake  ? static_cast<Trainer&>(fake)
                                        : silent;
}

// The keys while riding: gears, camera, difficulty, pause, sound, Esc.
void Game::rideKeys() {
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
  // G: the Graphics screen over the ride. The ride carries on behind it and
  // the trainer is asked just the same (ERG included); only the riding keys
  // wait until it's closed. Not while asking whether to end.
  if (IsKeyPressed(KEY_G) && !confirmEnd && !shotMode) {
    menu.openRideGraphics();
    sound::cue(sfx::Cue::UiSelect);
  }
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

// Riding on: the ride, the ghost, streaming the land in, stage swaps, and
// what's said on the way.
void Game::rideOn() {
  zoom = Clamp(zoom * std::pow(0.9f, GetMouseWheelMove()), 0.35f, 4.0f);
  if (!paused && !confirmEnd && !shotMode) {
    ride.step(stage->course, trainer().watts(stage->course, ride), dt, params, trainer().cadence());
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
  // A named route: each place as the rider reaches it, and the finish line.
  {
    const auto& places = stage->course.plan.places;
    while (placeNext < places.size() && ride.s >= places[placeNext].at) {
      const Place& pl = places[placeNext++];
      if (ride.s < pl.at + 80 && !shotMode && trans < 0) hud.toast(pl.name, pl.note, 5);
    }
    if (routeFinish > 0 && !finished && ride.distance >= routeFinish) finished = true, finishRoute();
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

// Sound: what's around, the bike if riding, and the keys in the menus.
void Game::playSound(State frameState) {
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
  bool overRide = state == State::Riding && menu.rideGraphicsOpen();
  if (frameState == state && (state == State::Menu || state == State::Results || overRide)) {
    if (pressedAny({KEY_UP, KEY_DOWN, KEY_TAB})) sound::cue(sfx::Cue::UiMove);
    if (pressedAny({KEY_LEFT, KEY_RIGHT})) sound::cue(sfx::Cue::UiToggle);
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
      sound::cue(sfx::Cue::UiSelect);
    if (IsKeyPressed(KEY_ESCAPE)) sound::cue(sfx::Cue::UiBack);
  }
}

// The frame-time panel's numbers (F1, --bench).
void Game::timeFrame(double cpuEnd) {
  double now = GetTime();
  if (timing) {
    FrameSample f;
    f.frameMs = float((now - frameStart) * 1000);
    f.cpuMs = float((cpuEnd - frameStart) * 1000);
    f.gpuMs = gpuTimer.lastMs();
    f.shadowTris = gDrawn[0] - drawnBefore[0], f.sceneTris = gDrawn[1] - drawnBefore[1];
    frameStats.add(f);
    if (showFps && now - tempsAt >= 1.0) {
      // TRAINER_HWMON: a made-up hwmon tree, to see the panel's temperature line.
      const char* hw = std::getenv("TRAINER_HWMON");
      temps = readTemps(hw && *hw ? hw : "/sys/class/hwmon"), tempsAt = now;
    }
  } else {
    frameStats.clear();
  }
  frameStart = now;
  drawnBefore[0] = gDrawn[0], drawnBefore[1] = gDrawn[1];
}
