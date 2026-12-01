// The ride behind the menus (see title_ride.h): a stage of a random biome
// on a random bike, ridden by a made-up rider and seen from the chase
// camera; near each stage's end a white-out to the next.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

#include "biome.h"
#include "game.h"

std::future<std::unique_ptr<Stage>> Game::buildTitleStage(const TitlePick& p) {
  Journey j(titleSpec(p), false);
  for (int i = 0; i < titleSkip(p); i++) j.nextCourse();
  return buildStageAsync(j.nextCourse(), 0, gfx.treeDensity, graphics.smooth);
}

bool Game::titleShowing() const {
  return state != State::Riding && backdrop && backdrop->uploaded && titleModelLoaded;
}

void Game::titleRide() {
  // Take in a stage once it's built: the first to ride, or the next.
  if (backdropF.valid() &&
      (shotMode || backdropF.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
    std::unique_ptr<Stage> built = backdropF.get();
    if (!backdrop) {
      backdrop = std::move(built);
      if (shotMode) backdrop->upload();
      titleRider.start(titlePick.bike, args.at >= 0 ? args.at : kTitleStartS);
      std::printf("title ride: %s, %s\n", biome(titlePick.biome).name, titlePick.bike == Bike::Mtb ? "mountain bike" : "road");
      titleRig.snapped = false;
    } else if (state == State::Riding) {
      built.reset();  // a ride began while it was building: build another after
    } else {
      backdropNext = std::move(built);
    }
  }
  // Not during the benchmark either: its loading screens are brief, and
  // the title ride's building and uploading would only get in its way.
  if (!backdrop || state == State::Riding || touring) return;
  backdrop->uploadSome(kUploadBudget);
  if (!titleModelLoaded || titleModelBike != titlePick.bike) {
    if (titleModelLoaded) titleModel.unload();
    int who = std::clamp(profiles.last, 0, std::max(0, int(profiles.list.size()) - 1));
    int jersey = profiles.list.empty() ? 0 : profiles.list[size_t(who)].jersey;
    titleModel.load(kJerseys[jersey], titlePick.bike);
    titleModelLoaded = true;
    titleModelBike = titlePick.bike;
  }
  if (!backdrop->uploaded) return;

  const Course& c = backdrop->course;
  float last = backdrop->road.last();
  Ride& r = titleRider.ride;
  if (r.s < last - 5) titleRider.step(c, dt);
  backdrop->streamNear(backdrop->road.at(r.s).pos, shotMode ? 0 : kUploadBudget, gfx.streamScale);

  // Half way along, build the next: another biome, maybe the other bike.
  if (!backdropNext && !backdropF.valid() && r.s > last * kTitleBuildAt && !shotMode) {
    titleSeed = titleSeed * 1664525u + 1013904223u;
    titleNextPick = pickTitleRide(titleSeed, -1, 0, int(titlePick.biome));
    backdropF = buildTitleStage(titleNextPick);
  }
  if (backdropNext && r.s > last - kTitleUploadBefore) backdropNext->uploadSome(kUploadBudget);

  // Near the end, white out; at the whitest, on to the next stage (or
  // round this one again if the next isn't ready yet).
  if (titleFade < 0 && r.s > last - kTitleEndMargin) titleFade = 0;
  if (titleFade >= 0) {
    float was = titleFade;
    titleFade += dt / kTitleFade;
    if (was < 0.5f && titleFade >= 0.5f) {
      if (backdropNext && backdropNext->uploaded) {
        backdrop->unload();
        backdrop = std::move(backdropNext);
        titlePick = titleNextPick;
        std::printf("title ride: %s, %s\n", biome(titlePick.biome).name, titlePick.bike == Bike::Mtb ? "mountain bike" : "road");
      }
      titleRider.start(titlePick.bike, kTitleStartS);
      titleRig.snapped = false;
    }
    if (titleFade >= 1) titleFade = -1;
  }
}
