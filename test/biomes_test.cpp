// What makes each of the later biomes itself, on real stages built as the
// game builds them (no window): the shape its land takes, and the things
// that stand on it, on a road bike and on a mountain bike.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "biome.h"
#include "profile.h"
#include "raymath.h"
#include "shapes.h"
#include "stage.h"

static int failures = 0;
#define CHECK(cond, ...)                                 \
  do {                                                   \
    if (!(cond)) {                                       \
      failures++;                                        \
      std::printf("FAIL %s:%d: ", __FILE__, __LINE__);   \
      std::printf(__VA_ARGS__);                          \
      std::printf("\n");                                 \
    }                                                    \
  } while (0)

namespace {

// How many models whose name starts with `prefix` stand on the stage.
int count(const Scenery& s, const std::string& prefix) {
  int n = 0;
  for (auto& [name, k] : s.placed)
    if (name.rfind(prefix, 0) == 0) n += k;
  return n;
}

std::unique_ptr<Stage> stageIn(BiomeId b, Bike bike, unsigned seed, Mode mode = Mode::Rolling) {
  WorkoutSpec spec = defaultSpec(mode);
  spec.seed = seed;
  spec.scenery = int(b) + 1;
  spec.bike = bike == Bike::Mtb ? 1 : 0;
  Journey j(spec, false);
  return buildStage(j.nextCourse(), 0);
}

void testEveryBiome() {
  for (int k = 0; k < kBiomeCount; k++) {
    const Biome& b = biome(BiomeId(k));
    CHECK(b.trailDirt.a == 255 && b.trailWorn.a == 255, "%s: a trail has its colours", b.key);
    CHECK(b.light.haze > 0.3f && b.light.haze < 4, "%s: haze %.2f", b.key, b.light.haze);
  }
}

void testDunes() {
  // A dune: never below the sand it stands on, a long back up the windward
  // side and a slip face several times steeper down the lee.
  float lo = 1e9f, hi = -1e9f, up = 0, down = 0;
  for (float a = 0; a < 3000; a += 1) {
    float x = 0.92f * a, z = 0.39f * a;  // along the wind
    float h = duneHeight(x, z, 5), next = duneHeight(x + 0.92f, z + 0.39f, 5);
    lo = std::min(lo, h), hi = std::max(hi, h);
    up = std::max(up, next - h), down = std::max(down, h - next);
  }
  CHECK(lo >= 0 && hi > 8 && hi < 17, "dunes from %.1f to %.1f m", lo, hi);
  CHECK(down > 1.6f * up, "the slip face (%.2f m/m) is steeper than the windward side (%.2f)", down, up);
  CHECK(down < 0.75f, "but no cliff: %.2f m/m", down);

  const Biome& B = biome(BiomeId::Dunes);
  CHECK(B.dunes && B.oasis > 0, "the desert has dunes and oases");
  int wells = 0, camels = 0, tents = 0;
  for (Bike bike : {Bike::Road, Bike::Mtb})
    for (unsigned seed : {3u, 7u}) {
      auto st = stageIn(BiomeId::Dunes, bike, seed);
      const Terrain& t = *st->terrain;
      const Scenery& s = st->scenery;
      // The sand is dunes: away from the road the land goes up and down far
      // more than the road does.
      float rough = 0;
      int n = 0;
      for (float x = t.minX + 150; x < t.maxX - 150; x += 40)
        for (float z = t.minZ + 150; z < t.maxZ - 150; z += 40) {
          if (t.roadDistAt(x, z) < 80) continue;
          rough += std::fabs(t.heightAt(x + 44, z + 19) - t.heightAt(x, z)), n++;  // half a dune on, along the wind
        }
      CHECK(n > 50 && rough / float(n) > 2.5f, "dunes away from the road: %.1f m between crest and trough", rough / float(n));
      wells += count(s, "well"), camels += count(s, "camel"), tents += count(s, "tent");
      // Every well has its palms; nothing leafy grows on the open sand.
      CHECK(count(s, "datepalm_") >= 5 * count(s, "well"), "%d palms round %d wells", count(s, "datepalm_"), count(s, "well"));
      CHECK(count(s, "bush_") == 0 && count(s, "pine_") == 0 && count(s, "tree_") == 0, "no woodland in the desert");
      CHECK(count(s, "sandrock_") > 20, "sandstone on the dunes: %d", count(s, "sandrock_"));
      if (bike == Bike::Mtb) CHECK(count(s, "trailpost_") > 3 && count(s, "trailhead") == 1, "a waymarked trail through the sand");
      else CHECK(count(s, "trailpost_") == 0, "no waymarks on the road");
    }
  CHECK(wells >= 4, "wells by the road: %d on four stages", wells);
  CHECK(camels >= 8, "camels: %d on four stages", camels);
  CHECK(tents >= 2, "tents: %d on four stages", tents);
}

}  // namespace

int main() {
  preloadParts();
  testEveryBiome();
  testDunes();
  if (failures) std::printf("%d failure(s)\n", failures);
  else std::printf("biomes: all passed\n");
  return failures ? 1 : 0;
}
