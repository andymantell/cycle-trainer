// Biomes and the mountain bike: which biome each stage is in, trail-centre
// grades, the trail's shape, the land each biome builds, the props each
// one needs being there, and the bike and scenery settings surviving a
// save and load. No window or GPU needed.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "biome.h"
#include "course.h"
#include "profile.h"
#include "road.h"
#include "terrain.h"
#include "upload_queue.h"
#include "workout.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

static float climbOf(const std::vector<Segment>& s) {
  float m = 0;
  for (auto& x : s) m += x.length * x.grade / 100;
  return m;
}
static float lengthOf(const std::vector<Segment>& s) {
  float m = 0;
  for (auto& x : s) m += x.length;
  return m;
}
// Total turning of the road per km, in radians.
static float turning(const Road& r) {
  float t = 0;
  for (size_t i = 1; i < r.pts.size(); i++) {
    Vector3 a = r.pts[i - 1].forward, b = r.pts[i].forward;
    t += std::fabs(std::atan2(a.x * b.z - a.z * b.x, a.x * b.x + a.z * b.z));
  }
  return t / (float(r.pts.size()) / 1000);
}

int main() {
  // A fixed scenery choice holds every stage.
  for (int k = 1; k <= kBiomeCount; k++)
    for (int i = 0; i < 20; i++) CHECK(stageBiome(k, 5, i) == BiomeId(k - 1));

  // Mixed: every biome in the first lap, never the same twice running.
  for (unsigned seed : {1u, 2u, 99u, 123456u}) {
    std::set<int> firstLap;
    for (int i = 0; i < kBiomeCount; i++) firstLap.insert(int(stageBiome(0, seed, i)));
    CHECK(int(firstLap.size()) == kBiomeCount);
    for (int i = 1; i < 60; i++) CHECK(stageBiome(0, seed, i) != stageBiome(0, seed, i - 1));
  }
  // The same ride's stages come out the same each time (same route rides).
  CHECK(stageBiome(0, 42, 3) == stageBiome(0, 42, 3));

  // Biome keys round trip, and every biome's props exist as models.
  for (int k = 0; k < kBiomeCount; k++) {
    const Biome& b = biome(BiomeId(k));
    BiomeId back;
    CHECK(biomeFromKey(b.key, &back) && back == BiomeId(k));
    for (const PropSet* p : {&b.trees, &b.highTrees, &b.rocks, &b.cover, &b.house, &b.animal}) {
      if (p->empty()) continue;
      for (int v = 0; v < std::max(1, p->variants); v++) {
        std::string name = p->variants ? p->name + "_" + std::to_string(v) : p->name;
        bool there = std::filesystem::exists(std::string(TRAINER_ROOT) + "/assets/models/" + name + ".glb");
        if (!there) std::printf("missing model %s\n", name.c_str());
        CHECK(there);
      }
    }
    if (k > 0) CHECK(!climbName(BiomeId(k), 7).empty());
  }
  for (const char* m : {"mtb_frame", "mtb_wheel", "mtb_body", "mtb_thigh", "mtb_shin", "mtb_pedal", "trailpost_0",
                        "trailpost_3", "trailhead", "boardwalk", "bermboard", "hoodoo_1", "windpump", "snowman", "log",
                        "lighthouse", "boat_1", "parasol_1", "cypress_1", "vines", "wall", "standing_stone_1"})
    CHECK(std::filesystem::exists(std::string(TRAINER_ROOT) + "/assets/models/" + m + ".glb"));
  CHECK(biome(BiomeId::Coast).trees.pick(0.99f) == "palm_1");
  CHECK(biome(BiomeId::Coast).trees.pick(0.0f) == "palm_0");
  CHECK(biome(BiomeId::Alpine).house.pick(0.5f) == "chalet");

  // Trail grades: short pitches round the same average, so the climbing
  // and the distance are unchanged; labels and efforts kept.
  {
    std::vector<Segment> segs = {{900, 1.0f, "Warm-up", false}, {1200, 7.0f, "Effort 1 of 3", true},
                                 {600, -4.0f, "Recover", false}, {35, 3.0f, "Bit", false}, {700, 13.5f, "Wall", true}};
    std::vector<Segment> t = trailify(segs, 11);
    CHECK(t.size() > segs.size() * 3);
    CHECK(std::fabs(lengthOf(t) - lengthOf(segs)) < 0.01f);
    CHECK(std::fabs(climbOf(t) - climbOf(segs)) < 0.05f);
    bool varied = false;
    for (auto& x : t) {
      CHECK(x.grade <= 15.01f && x.grade >= -16.01f);
      CHECK(x.length >= 17);  // no slivers
      if (x.label == "Effort 1 of 3") {
        CHECK(x.effort);
        varied |= std::fabs(x.grade - 7) > 0.9f;
      }
      if (x.label == "Recover") CHECK(!x.effort);
    }
    CHECK(varied);
  }

  // Trail-centre colours from the steepest bit ahead.
  {
    Course flat = makeCourse("f", {{1000, 1.0f, "", false}}, 0, 1);
    Course steep = makeCourse("s", {{300, 2.0f, "", false}, {300, 13.0f, "", false}, {400, 1.0f, "", false}}, 0, 1);
    CHECK(trailGrade(flat, 0, 400) == 0);
    CHECK(trailGrade(steep, 250, 400) == 3);
    CHECK(trailGrade(steep, 650, 300) == 0);
  }

  // A mountain bike is slower for the same power, so planned efforts are shorter.
  CHECK(steadySpeed(200, 0, 80, bikeCrr(Bike::Mtb), bikeCda(Bike::Mtb)) < steadySpeed(200, 0, 80) * 0.92f);
  CHECK(steadySpeed(200, 6, 80, bikeCrr(Bike::Mtb), bikeCda(Bike::Mtb)) < steadySpeed(200, 6, 80));
  {
    WorkoutSpec road = defaultSpec(Mode::Intervals), mtb = road;
    mtb.bike = 1;
    auto planned = [](const WorkoutSpec& s) {
      WorkoutStream ws(s);
      float m = 0;
      for (int i = 0; i < 100 && !ws.planDone(); i++) m += lengthOf(ws.nextStage());
      return m;
    };
    float lr = planned(road), lm = planned(mtb);
    CHECK(lm < lr * 0.95f);
  }

  // The trail: narrow, twistier than the road, and folding into tight
  // switchbacks on a climb a road would take straight.
  {
    std::vector<Segment> segs = {{400, 1, "", false}, {1100, 6.5f, "", true}, {400, 0, "", false}};
    Course road = makeCourse("r", segs, 0, 9), trail = road;
    trail.bike = Bike::Mtb;
    trail.roadWidth = bikeWidth(Bike::Mtb);
    Road rr = buildRoad(road), rt = buildRoad(trail);
    CHECK(rt.width < 3 && rr.width > 5);
    CHECK(turning(rt) > turning(rr) * 1.3f);
    int pinsRoad = 0, pinsTrail = 0;
    for (auto& p : rr.pts) pinsRoad += p.hairpin > 0.9f;
    for (auto& p : rt.pts) pinsTrail += p.hairpin > 0.9f;
    CHECK(pinsTrail > 0);
    CHECK(pinsTrail > pinsRoad);
  }

  // The trail never runs over itself: no two bits of it, well apart along
  // the trail and at different heights, come close (the land can't be at
  // both heights). Climbs of every steepness, many layouts.
  {
    int crossings = 0;
    for (unsigned seed = 1; seed <= 80; seed++)
      for (float g : {3.0f, 5.0f, 7.0f, 9.0f, 12.0f}) {
        std::vector<Segment> segs = {{500, 1, "", false}, {1500, g, "", true}, {600, -g, "", false}};
        Course c = makeCourse("x", trailify(segs, seed), 0, seed);
        c.bike = Bike::Mtb;
        c.roadWidth = bikeWidth(Bike::Mtb);
        Road r = buildRoad(c, 160, 160);
        bool bad = false;
        for (size_t i = 0; i < r.pts.size() && !bad; i += 3)
          for (size_t j = i + 40; j < r.pts.size() && !bad; j += 3) {
            float dx = r.pts[i].pos.x - r.pts[j].pos.x, dz = r.pts[i].pos.z - r.pts[j].pos.z;
            bad = dx * dx + dz * dz < 9 * 9 && std::fabs(r.pts[i].pos.y - r.pts[j].pos.y) > 2;
          }
        if (bad) std::printf("trail crosses itself: seed %u grade %.0f\n", seed, g);
        crossings += bad;
      }
    CHECK(crossings == 0);
  }

  // The land each biome makes: the road sits on it, and the special shapes hold.
  {
    std::vector<Segment> segs = {{800, 1, "", false}, {900, 4, "", false}, {700, -3, "", false}, {800, 0.5f, "", false}};
    for (int k = 0; k < kBiomeCount; k++)
      for (Bike bike : {Bike::Road, Bike::Mtb}) {
        Course c = makeCourse("t", segs, 0, 31);
        c.biome = BiomeId(k);
        c.bike = bike;
        c.roadWidth = bikeWidth(bike);
        Road r = buildRoad(c, 160, 160);
        Terrain t(c, r);
        bool finite = true;
        float worst = 0;
        for (float s = 0; s < c.length; s += 25) {
          Vector3 p = r.at(s).pos;
          float h = t.heightAt(p.x, p.z);
          finite &= std::isfinite(h);
          if (std::fabs(h - p.y) > worst) {
            worst = std::fabs(h - p.y);
            if (getenv("DEBUG_WORLD")) std::printf("  s %.0f off %.2f hairpin %.2f\n", s, worst, r.at(s).hairpin);
          }
        }
        CHECK(finite);
        if (worst > 0.6f) std::printf("biome %d bike %d: road %.2f m off the ground\n", k, int(bike), worst);
        CHECK(worst < 0.6f);
        CHECK(t.frozen == (BiomeId(k) == BiomeId::Winter));
        // The land goes to the GPU a tile at a time, each tile well inside
        // one frame's budget, so a stage swap never sends it all at once.
        UploadQueue q;
        t.queueUpload(q);
        CHECK(q.queuedCost() == long(t.vertexCount()));
        CHECK(q.pending() == t.tiles.size() + 1);  // the tiles and the water
        CHECK(q.pending() > 10);
        CHECK(q.largestJob() <= kUploadBudget);
        if (BiomeId(k) == BiomeId::Coast) {
          // The block's corners are sea.
          CHECK(t.heightAt(t.minX + 5, t.minZ + 5) < t.waterY);
          CHECK(t.heightAt(t.maxX - 5, t.maxZ - 5) < t.waterY);
        }
        if (BiomeId(k) == BiomeId::Canyon) {
          // No lakes in the desert: nothing well inside the block is under water.
          int wet = 0, n = 0;
          for (float x = t.minX + 60; x < t.maxX - 60; x += 15)
            for (float z = t.minZ + 60; z < t.maxZ - 60; z += 15) wet += t.heightAt(x, z) < t.waterY, n++;
          CHECK(wet < n / 100 + 1);
        }
      }
  }

  // Bike and scenery are kept per profile.
  {
    std::string dir = std::string(TEST_TMP) + "/world_test_config";
    std::filesystem::remove_all(dir);
    setenv("XDG_CONFIG_HOME", dir.c_str(), 1);
    Profiles ps;
    ps.load();
    ps.list[0].rides[1].bike = 1;
    ps.list[0].rides[1].scenery = 4;
    ps.save();
    Profiles back;
    back.load();
    CHECK(back.list[0].rides[1].bike == 1);
    CHECK(back.list[0].rides[1].scenery == 4);
    CHECK(back.list[0].rides[0].bike == 0);
    CHECK(back.list[0].rides[0].scenery == 0);
    std::filesystem::remove_all(dir);
  }

  if (failures) std::printf("%d check(s) failed\n", failures);
  else std::printf("world_test: all passed\n");
  return failures ? 1 : 0;
}
