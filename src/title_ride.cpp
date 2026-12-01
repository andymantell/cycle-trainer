#include "title_ride.h"

#include <random>

#include "biome.h"

TitlePick pickTitleRide(unsigned seed, int bike, int scenery, int not_) {
  TitlePick p;
  p.seed = seed % 100000 + 1;
  std::mt19937 rng(seed * 2654435761u + 977u);
  if (scenery >= 1 && scenery <= kBiomeCount) {
    p.biome = BiomeId(scenery - 1);
  } else {
    int b = int(rng() % unsigned(kBiomeCount));
    if (b == not_) b = (b + 1 + int(rng() % unsigned(kBiomeCount - 1))) % kBiomeCount;
    p.biome = BiomeId(b);
  }
  p.bike = bike == 0 ? Bike::Road : bike == 1 ? Bike::Mtb : (rng() % 2 ? Bike::Mtb : Bike::Road);
  // Rolling roads keep the rider moving: a climb stage is ~6 km at 4 m/s,
  // a long while to watch one hill.
  p.mode = Mode::Rolling;
  return p;
}

WorkoutSpec titleSpec(const TitlePick& p) {
  WorkoutSpec s = defaultSpec(p.mode);
  s.seed = p.seed;
  s.bike = int(p.bike);
  s.scenery = int(p.biome) + 1;
  s.obstacles = 2;
  return s;
}

int titleSkip(const TitlePick& p) { return p.mode == Mode::Climb ? 1 : 0; }

void TitleRider::start(Bike bike, float startS) {
  ride = Ride{};
  ride.s = startS;
  ride.v = bike == Bike::Mtb ? 5 : 8;
  params = RideParams{};
  params.crr = bikeCrr(bike);
  params.cda = bikeCda(bike);
  legs = FakeTrainer{};
  legs.target = 230;
}

void TitleRider::step(const Course& c, float dt) {
  float watts = legs.watts(c, ride);
  ride.step(c, watts, dt, params);
}
