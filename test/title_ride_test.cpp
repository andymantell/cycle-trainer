// The ride behind the menus: a random biome and bike each time, fixed
// when asked, never the same biome twice running, and a rider who keeps
// moving at a believable pace on either bike. No window or GPU needed.
#include <cmath>
#include <cstdio>
#include <set>

#include "biome.h"
#include "course.h"
#include "title_ride.h"
#include "workout.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

// A stage's course, as Journey::nextCourse makes it (less the trail's bends).
static Course courseFor(const TitlePick& p) {
  WorkoutStream stream(titleSpec(p));
  std::vector<Segment> segs;
  for (int i = 0; i <= titleSkip(p); i++) segs = stream.nextStage(3000);
  Course c = makeCourse("", segs, 1450, p.seed);
  c.biome = p.biome;
  c.bike = p.bike;
  return c;
}

int main() {
  // Random: every biome and both bikes come up, on rolling roads.
  {
    std::set<int> biomes, bikes, modes;
    for (unsigned seed = 1; seed < 400; seed++) {
      TitlePick p = pickTitleRide(seed);
      biomes.insert(int(p.biome));
      bikes.insert(int(p.bike));
      modes.insert(int(p.mode));
      CHECK(int(p.biome) >= 0 && int(p.biome) < kBiomeCount);
    }
    CHECK(int(biomes.size()) == kBiomeCount);
    CHECK(bikes.size() == 2);
    CHECK(modes.size() == 1 && *modes.begin() == int(Mode::Rolling));
  }
  // The same seed, the same pick; another seed, usually another.
  {
    TitlePick a = pickTitleRide(1234), b = pickTitleRide(1234);
    CHECK(a.biome == b.biome && a.bike == b.bike && a.mode == b.mode && a.seed == b.seed);
    int differ = 0;
    for (unsigned s = 1; s < 50; s++) differ += pickTitleRide(s).biome != pickTitleRide(s + 1).biome;
    CHECK(differ > 35);
  }
  // Never the biome just ridden, unless it's fixed.
  for (unsigned seed = 1; seed < 400; seed++)
    for (int last = 0; last < kBiomeCount; last += 4) CHECK(int(pickTitleRide(seed, -1, 0, last).biome) != last);
  // Fixed (for screenshots): --biome and --bike.
  for (unsigned seed = 1; seed < 50; seed++) {
    TitlePick p = pickTitleRide(seed, 1, int(BiomeId::Coast) + 1, int(BiomeId::Coast));
    CHECK(p.biome == BiomeId::Coast && p.bike == Bike::Mtb);
    CHECK(pickTitleRide(seed, 0).bike == Bike::Road);
  }
  // The spec builds that biome on that bike.
  {
    TitlePick p = pickTitleRide(77, 1, int(BiomeId::Canyon) + 1);
    WorkoutSpec s = titleSpec(p);
    CHECK(s.bike == 1 && s.scenery == int(BiomeId::Canyon) + 1 && s.seed == p.seed);
    CHECK(stageBiome(s.scenery, s.seed, titleSkip(p)) == BiomeId::Canyon);
  }
  // The rider: rides most of a stage in a few minutes on either bike (and
  // up a climb, if one were picked), never stalls, and the legs turn.
  for (int bk = 0; bk < 2; bk++) {
    for (int mode = 0; mode < 2; mode++) {
      TitlePick p = pickTitleRide(5, bk);
      p.mode = mode ? Mode::Climb : Mode::Rolling;
      Course c = courseFor(p);
      TitleRider r;
      r.start(p.bike, kTitleStartS);
      CHECK(r.ride.s == kTitleStartS);
      float slowest = 1e9f, t = 0;
      float end = c.length - kTitleEndMargin;
      while (r.ride.s < end && t < 1800) {
        r.step(c, 1.0f / 60);
        t += 1.0f / 60;
        if (t > 5) slowest = std::fmin(slowest, r.ride.v);
      }
      float avg = (r.ride.s - kTitleStartS) / t;
      std::printf("%s %s: %.0f m in %.0f s, %.1f m/s on average, slowest %.1f\n", bk ? "mtb" : "road",
                  mode ? "climb" : "rolling", c.length, t, avg, slowest);
      CHECK(r.ride.s >= end);  // got there
      CHECK(slowest > 1.5f);   // never stopped
      CHECK(avg > (mode ? 3.0f : bk ? 6.0f : 7.0f) && avg < 16);
      if (!mode) CHECK(t < 480);  // a new biome every few minutes
      CHECK(r.ride.crank > 10 && r.ride.wheel > 10);
    }
  }
  // The next stage is built well before the end, and sent up after that.
  CHECK(kTitleBuildAt < 0.8f && kTitleUploadBefore > kTitleEndMargin && kTitleStartS < kTitleEndMargin);

  if (failures) std::printf("%d failures\n", failures);
  else std::printf("title ride: ok\n");
  return failures ? 1 : 0;
}
