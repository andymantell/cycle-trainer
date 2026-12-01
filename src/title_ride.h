// The ride behind the menus: a made-up rider riding a stage of a random
// biome on a random bike, seen from the chase camera, one stage after
// another. Plain logic, no GL: the game builds and draws the stages.
#pragma once
#include "course.h"
#include "ride.h"
#include "workout.h"

// What the title ride rides next: its biome, bike and kind of road.
struct TitlePick {
  unsigned seed = 1;
  BiomeId biome = BiomeId::Alpine;
  Bike bike = Bike::Road;
  Mode mode = Mode::Rolling;
};

// A random biome, bike and road from `seed`. bike -1 and scenery 0 pick
// at random; otherwise they fix it (scenery is WorkoutSpec::scenery, 1..
// kBiomeCount). `not_` is a biome to avoid (the one just ridden), unless
// the scenery is fixed.
TitlePick pickTitleRide(unsigned seed, int bike = -1, int scenery = 0, int not_ = -1);

// The spec to build its stage from (through a Journey), and how many of
// that journey's courses to skip first: a climb's approach is dull.
WorkoutSpec titleSpec(const TitlePick& p);
int titleSkip(const TitlePick& p);

// The pretend rider: a steady effort, harder up the hills and easing
// down them, on the pick's bike.
struct TitleRider {
  Ride ride;
  RideParams params;
  FakeTrainer legs;
  // From `startS` metres into the stage.
  void start(Bike bike, float startS);
  void step(const Course& c, float dt);
};

// Metres short of a stage's end where the title ride fades to the next.
constexpr float kTitleEndMargin = 120;
// Metres into a stage where it starts (the camera has the road behind it).
constexpr float kTitleStartS = 60;
// The share of a stage ridden before the next is built (and later sent
// to the GPU), so only one stage is held while most of it is ridden.
constexpr float kTitleBuildAt = 0.5f;
constexpr float kTitleUploadBefore = 700;  // metres before the end
// Seconds of the fade to black and back between stages.
constexpr float kTitleFade = 1.2f;
