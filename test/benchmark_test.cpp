// The benchmark tour (benchmark.h): the sums, where each leg puts the
// rider, and that every leg's stage really has what the leg is there to
// show. No window or GPU.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>

#include "benchmark.h"
#include "obstacle.h"
#include "road.h"
#include "terrain.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

static bool near(float a, float b, float tol = 0.01f) { return std::fabs(a - b) <= tol; }

// The leg's stage as the game builds it, as far as the land and the
// obstacles (no scenery: that needs the models).
struct Built {
  Course c;
  Road r;
  Landform form;
};
static Built build(const BenchLeg& leg) {
  Built b;
  b.c = benchCourse(leg);
  b.r = buildRoad(b.c, 160, 160);
  Terrain t(b.c, b.r);
  addObstacles(b.c, planObstacles(b.c, b.r, t.form));
  b.form = t.form;
  return b;
}

int main() {
  // The sums.
  {
    BenchStats s = benchStats({}, {});
    CHECK(s.frames == 0 && s.fps == 0 && s.gpuMs < 0);
    CHECK(benchLine(s) == "no frames timed");
    std::vector<float> ms;
    for (int i = 0; i < 99; i++) ms.push_back(10);
    ms.push_back(110);  // one hitch
    s = benchStats(ms, {});
    CHECK(s.frames == 100);
    CHECK(near(s.avgMs, 11));
    CHECK(near(s.fps, 1000.0f / 11, 0.1f));
    CHECK(near(s.medianMs, 10));
    CHECK(near(s.p95Ms, 10));
    CHECK(near(s.worstMs, 110));
    CHECK(s.gpuMs < 0);
    CHECK(benchLine(s).find("GPU") == std::string::npos);
    s = benchStats({20, 10, 30}, {5, 7, 9});
    CHECK(near(s.medianMs, 20) && near(s.worstMs, 30));
    CHECK(near(s.gpuMs, 7) && near(s.gpuP95Ms, 9));
    CHECK(benchLine(s) == "50 fps   20.0 ms average   95th 30.0 ms   worst 30.0 ms   GPU 7.0 ms");
  }

  // The report.
  {
    BenchReport r;
    CHECK(r.slowest() == -1);
    r.legs = {{"a", benchStats({10, 10}, {})}, {"b", benchStats({25, 25}, {})}, {"c", benchStats({}, {})}, {"d", benchStats({20}, {})}};
    CHECK(r.slowest() == 1);  // b; c timed nothing
    r.setup = "Medium quality";
    r.all = benchStats({10, 10, 25, 25, 20}, {});
    auto t = benchText(r);
    CHECK(t.size() == 6);
    CHECK(t[0] == "benchmark (stopped part way): Medium quality");
    CHECK(t[2].find("  b: 40 fps") == 0);
    CHECK(t.back().find("  all: ") == 0);
  }

  // Where a leg puts the rider: before its feature, with room to ride;
  // a third of the way along without one.
  {
    Course c = makeCourse("t", {{1500, 1, "", false}, {1500, 2, "", false}}, 0, 1);
    Landform f;
    f.stretches = {{Setting::Gorge, 900, 1300, 1, 1}, {Setting::Village, 2800, 3000, 1, 1}};
    f.bridges.resize(1);
    f.bridges[0].from = 400, f.bridges[0].to = 420;
    BenchLeg leg{"t"};
    bool found = true;
    leg.seek = Seek::Gorge;
    CHECK(near(benchPlace(leg, c, f, &found), 930) && found);
    leg.seek = Seek::Village;  // too near the end to ride 15 s of it
    CHECK(near(benchPlace(leg, c, f, &found), 1000) && !found);
    leg.seek = Seek::Bridge;
    CHECK(near(benchPlace(leg, c, f, &found), 340) && found);
    leg.seek = Seek::Woods;
    CHECK(near(benchPlace(leg, c, f, &found), 1000) && !found);
    leg.seek = Seek::Obstacle;
    c.obstacles = {{ObstacleKind::Logs, 30, 4, 5}, {ObstacleKind::Logs, 700, 4, 5}};  // the first too near the start
    CHECK(near(benchPlace(leg, c, f, &found), 650) && found);
    leg.seek = Seek::Anywhere;
    CHECK(near(benchPlace(leg, c, f, &found), 1000) && !found);
    leg.seek = Seek::Summit;  // a flat road has none
    CHECK(near(benchPlace(leg, c, f, &found), 1000) && !found);
  }

  // The tour itself: a few minutes; many biomes, both bikes, every
  // camera and the overview; and every leg finds what it's there for on
  // its own stage, with room to ride it.
  {
    const auto& tour = benchTour();
    CHECK(tour.size() >= 8);
    CHECK(benchTourSeconds() >= 120 && benchTourSeconds() <= 240);
    std::set<int> biomes, cams;
    bool mtb = false, overview = false;
    for (const BenchLeg& leg : tour) {
      biomes.insert(int(leg.biome)), cams.insert(int(leg.camera));
      mtb |= leg.bike == Bike::Mtb, overview |= leg.overview;
    }
    CHECK(biomes.size() >= 7);
    CHECK(cams.size() == size_t(kCamModes));
    CHECK(mtb && overview);
    CHECK(biomes.count(int(BiomeId::Neon)) && biomes.count(int(BiomeId::Rainforest)));

    for (const BenchLeg& leg : tour) {
      Built b = build(leg);
      CHECK(b.c.biome == leg.biome);
      CHECK(b.c.bike == leg.bike);
      bool found = false;
      float s = benchPlace(leg, b.c, b.form, &found);
      if (leg.seek != Seek::Anywhere && !found) std::printf("FAIL: %s: nothing to show on seed %u\n", leg.name, leg.seed), failures++;
      CHECK(s >= 0 && s + 300 < b.c.length);
      if (leg.seek == Seek::Summit) CHECK(b.c.isClimb() && s < b.c.summitAt() && s > b.c.summitAt() - 450);
      if (leg.seek == Seek::Obstacle) {  // singletrack: in the woods
        const Stretch* st = b.form.at(s + 50);
        CHECK(st && st->kind == Setting::Woods);
      }
    }
  }

  // Finding seeds for the tour: BENCH_PROBE=1 lists which seeds have each leg's feature.
  if (std::getenv("BENCH_PROBE")) {
    for (const BenchLeg& l : benchTour()) {
      if (l.seek != Seek::Obstacle && std::string(std::getenv("BENCH_PROBE")) == "obstacle") continue;
      std::printf("%s:", l.name);
      for (unsigned seed = 1; seed <= 12; seed++) {
        BenchLeg leg = l;
        leg.seed = seed;
        Built b = build(leg);
        bool found = false;
        benchPlace(leg, b.c, b.form, &found);
        const Stretch* st = nullptr;
        if (found && leg.seek == Seek::Obstacle) st = b.form.at(benchPlace(leg, b.c, b.form) + 50);
        if (found) std::printf(" %u%s", seed, st && st->kind == Setting::Woods ? "w" : "");
      }
      std::printf("\n");
    }
  }

  if (failures) std::printf("%d failures\n", failures);
  else std::printf("benchmark: all passed\n");
  return failures ? 1 : 0;
}
