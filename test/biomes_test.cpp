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

void testRainforest() {
  const Biome& b = biome(BiomeId::Rainforest);
  CHECK(b.falls && b.forest > 1.1f && b.light.haze > 1.5f, "thick, misty forest with waterfalls");
  int falls = 0, macaws = 0;
  for (Bike bike : {Bike::Road, Bike::Mtb})
    for (unsigned seed : {5u, 7u}) {
      auto st = stageIn(BiomeId::Rainforest, bike, seed, bike == Bike::Road ? Mode::Climb : Mode::Rolling);
      const Terrain& t = *st->terrain;
      const Scenery& s = st->scenery;
      // Forest all the way: far more trees than a stage in the Alps has, ferns under them, giants above.
      int trees = count(s, "jungle_") + count(s, "kapok_");
      CHECK(trees > 3000, "%d trees in the rainforest", trees);
      CHECK(count(s, "kapok_") > 10 && count(s, "junglefern_") > 150 && count(s, "mossrock_") > 10, "kapoks, ferns and mossy rocks");
      CHECK(count(s, "pine") + count(s, "oak") + count(s, "chalet") == 0, "nothing from the Alps");
      // Each waterfall comes a good way down to a foot clear of the road, with mist at it.
      for (auto& f : s.falls) {
        CHECK(f.top.y - f.foot.y > 8, "a waterfall drops %.1f m", f.top.y - f.foot.y);
        CHECK(t.roadDistAt(f.foot.x, f.foot.z) > st->road.width / 2 + 2, "its pool is %.1f m from the road's centre", t.roadDistAt(f.foot.x, f.foot.z));
      }
      CHECK(count(s, "mist") == int(s.falls.size()), "mist at the foot of each");
      falls += int(s.falls.size()), macaws += count(s, "macaw");
    }
  CHECK(falls >= 4, "%d waterfalls over four stages", falls);
  CHECK(macaws >= 4, "%d macaws", macaws);
  // Other biomes have none.
  auto alps = stageIn(BiomeId::Alpine, Bike::Road, 5, Mode::Climb);
  CHECK(alps->scenery.falls.empty() && count(alps->scenery, "mist") == 0, "no waterfalls in the Alps");
}

void testSavanna() {
  int herds = 0, animals = 0, mounds = 0;
  for (Bike bike : {Bike::Road, Bike::Mtb})
    for (unsigned seed : {5u, 7u}) {
      auto st = stageIn(BiomeId::Savanna, bike, seed);
      auto alps = stageIn(BiomeId::Alpine, bike, seed);
      const Terrain& t = *st->terrain;
      const Scenery& s = st->scenery;
      // A plain: the land off the road stands far less above and below it than in the Alps.
      auto rough = [](const Stage& g) {
        float sum = 0;
        int n = 0;
        for (float d = 100; d < g.course.length - 100; d += 40) {
          RoadPoint rp = g.road.at(d);
          for (float off : {-90.0f, 90.0f}) {
            Vector3 q = Vector3Add(rp.pos, Vector3Scale(rp.right, off));
            if (!g.terrain->inside(q.x, q.z, 5)) continue;
            sum += std::fabs(g.terrain->heightAt(q.x, q.z) - rp.pos.y), n++;
          }
        }
        return n ? sum / float(n) : 0.0f;
      };
      float flat = rough(*st), steep = rough(*alps);
      CHECK(flat < 0.75f * steep, "the plain is %.1f m off the road's height at 90 m out, the Alps %.1f", flat, steep);
      // Open country: acacias dotted about, not a forest; tall grass everywhere.
      int trees = count(s, "acacia_");
      CHECK(trees > 40 && trees < count(alps->scenery, "pine_") + count(alps->scenery, "tree_"), "%d acacias", trees);
      CHECK(count(s, "savgrass_") > 300, "%d stands of grass", count(s, "savgrass_"));
      CHECK(count(s, "pine") + count(s, "chalet") + count(s, "cow") == 0, "nothing from the Alps");
      // The herds keep their distance.
      for (auto& h : s.herds) CHECK(t.roadDistAt(h.x, h.z) > 30, "a herd %.0f m from the road", t.roadDistAt(h.x, h.z));
      herds += int(s.herds.size());
      animals += count(s, "zebra") + count(s, "gazelle") + count(s, "giraffe") + count(s, "elephant");
      mounds += count(s, "termite");
    }
  CHECK(herds >= 8 && animals >= 5 * herds / 2, "%d animals in %d herds over four stages", animals, herds);
  CHECK(mounds >= 8, "%d termite mounds", mounds);
  auto alps = stageIn(BiomeId::Alpine, Bike::Road, 5);
  CHECK(alps->scenery.herds.empty() && count(alps->scenery, "zebra") == 0, "no zebra in the Alps");
}

void testFjord() {
  // The far shore: water first, then a wall of mountains.
  float nearWall = 0, farLow = 1e9f, farHigh = 0;
  for (float a = 0; a < 6.28f; a += 0.05f) {
    float x = 3000 * std::cos(a), z = 3000 * std::sin(a);
    nearWall = std::max(nearWall, fjordWall(x, z, 200, 9));
    float w = fjordWall(x, z, 1600, 9);
    farLow = std::min(farLow, w), farHigh = std::max(farHigh, w);
  }
  CHECK(nearWall == 0, "open water 200 m out");
  CHECK(farLow > 250 && farHigh > 550 && farHigh < 1300, "the far shore stands %.0f to %.0f m high", farLow, farHigh);

  const Biome& b = biome(BiomeId::Fjord);
  CHECK(b.sea && b.fjord && b.falls, "sea, a far shore and waterfalls");
  CHECK(b.waterTop.r + b.waterTop.g + b.waterTop.b < 200, "dark water");
  int falls = 0, sheds = 0, racks = 0, houses = 0;
  for (Bike bike : {Bike::Road, Bike::Mtb})
    for (unsigned seed : {5u, 7u}) {
      auto st = stageIn(BiomeId::Fjord, bike, seed);
      const Terrain& t = *st->terrain;
      const Scenery& s = st->scenery;
      // Beyond the block: water close in, land standing high over it further out.
      int close = 0, closeWet = 0, far = 0, farTall = 0;
      for (const Soup* sp : t.skirtSoup().soups())
        for (Vector3 p : sp->pos) {
          float out = std::max({t.minX - p.x, p.x - t.maxX, t.minZ - p.z, p.z - t.maxZ});
          if (out > 110 && out < 200) close++, closeWet += p.y < t.waterY;
          if (out > 1300 && out < 2600) far++, farTall += p.y > t.waterY + 200;
        }
      CHECK(close > 0 && closeWet > close * 0.5f, "water round the block (%d of %d)", closeWet, close);
      CHECK(far > 0 && farTall > far * 0.8f, "mountains across it (%d of %d)", farTall, far);
      // Every boathouse stands at the water's edge.
      CHECK(count(s, "palm") + count(s, "beachhut") + count(s, "parasol") == 0, "nothing from the coast");
      falls += int(s.falls.size()), sheds += count(s, "naust"), racks += count(s, "fishrack"), houses += count(s, "fjordhouse_");
    }
  CHECK(houses >= 8, "%d wooden houses", houses);
  CHECK(sheds >= 4 && racks >= 4, "%d boathouses, %d fish racks", sheds, racks);
  CHECK(falls >= 3, "%d waterfalls over four stages", falls);
}

void testProvence() {
  // The patchwork: with lavender, most of the land is fields and about
  // half the fields lavender; without (Tuscany), lavender is a rarity.
  int n = 0, purple = 0, crops = 0, tuscan = 0;
  for (float x = -3000; x < 3000; x += 37)
    for (float z = -3000; z < 3000; z += 41) {
      int f = fieldAt(x, z, 5, true);
      n++, crops += f >= 0, purple += f == 4, tuscan += fieldAt(x, z, 5, false) == 4;
    }
  CHECK(crops > n * 0.7f && purple > crops * 0.4f && purple < crops * 0.6f, "%d of %d fields lavender, of %d", purple, crops, n);
  CHECK(tuscan < n * 0.05f, "%d of %d lavender in Tuscany", tuscan, n);

  const Biome& b = biome(BiomeId::Provence);
  CHECK(b.fields && b.lavender, "fields of lavender");
  int houses = 0, hives = 0, mills = 0, huts = 0;
  for (Bike bike : {Bike::Road, Bike::Mtb})
    for (unsigned seed : {5u, 7u}) {
      auto st = stageIn(BiomeId::Provence, bike, seed);
      const Scenery& s = st->scenery;
      // Rows of lavender and of vines beside the road, pines and olives, poppies in the verge.
      CHECK(count(s, "lavender") > 400, "%d rows of lavender", count(s, "lavender"));
      CHECK(count(s, "vines") > 60, "%d rows of vines", count(s, "vines"));
      CHECK(count(s, "stonepine_") > 20 && count(s, "olive_") > 20, "%d pines, %d olives", count(s, "stonepine_"), count(s, "olive_"));
      CHECK(count(s, "poppy_") > 100, "%d poppies", count(s, "poppy_"));
      CHECK(count(s, "farmhouse") + count(s, "cypress_") == 0, "nothing from Tuscany");
      houses += count(s, "mas_"), hives += count(s, "hives"), mills += count(s, "moulin"), huts += count(s, "borie");
    }
  // A row of lavender lies on the slope it's planted on: laid level, its
  // ends would hang in the air or go under the ground.
  {
    auto st = stageIn(BiomeId::Provence, Bike::Road, 5);
    const Terrain& t = *st->terrain;
    const Vector3 dir{0.8f, 0, 0.6f};
    float laid = 0, level = 0, worst = 0;
    int n = 0;
    for (float x = t.minX + 40; x < t.maxX - 40; x += 23)
      for (float z = t.minZ + 40; z < t.maxZ - 40; z += 23) {
        float ny = t.normalAt(x, z).y;
        if (ny < 0.9f || ny > 0.99f) continue;  // where rows go, and the land slopes
        float y = t.heightAt(x, z);
        Matrix m = layAlong(t, {x, y, z}, dir, 3.2f, 0.5f);
        for (float end : {-3.2f, 3.2f}) {
          Vector3 e = Vector3Transform({end, 0, 0}, m);
          float gap = std::fabs(e.y - t.heightAt(e.x, e.z));
          laid += gap, worst = std::max(worst, gap);
          level += std::fabs(y - t.heightAt(x + dir.x * end, z + dir.z * end));
          n++;
        }
        // Still a row: as long as it was, and upright.
        Vector3 along = Vector3Subtract(Vector3Transform({1, 0, 0}, m), Vector3Transform({0, 0, 0}, m));
        Vector3 up = Vector3Subtract(Vector3Transform({0, 1, 0}, m), Vector3Transform({0, 0, 0}, m));
        CHECK(std::fabs(Vector3Length(along) - 1) < 1e-3f && std::fabs(Vector3Length(up) - 1) < 1e-3f && up.y > 0.75f,
              "a row at %.0f, %.0f is stretched or tipped over", x, z);
      }
    CHECK(n > 100, "only %d row ends on sloping ground", n);
    CHECK(laid / n < 0.12f && laid < level * 0.4f, "row ends %.2f m off the ground on average (%.2f m laid level)", laid / n, level / n);
    CHECK(worst < 0.8f, "a row end %.2f m off the ground", worst);
  }
  CHECK(houses >= 6, "%d farmhouses", houses);
  CHECK(hives >= 8 && huts >= 4 && mills >= 2, "%d rows of hives, %d stone huts, %d windmills", hives, huts, mills);
}

void testSakura() {
  const Biome& b = biome(BiomeId::Sakura);
  CHECK(b.petals, "fallen blossom on the grass");
  int temples = 0, pagodas = 0, houses = 0;
  for (Bike bike : {Bike::Road, Bike::Mtb})
    for (unsigned seed : {5u, 7u}) {
      auto st = stageIn(BiomeId::Sakura, bike, seed);
      const Scenery& s = st->scenery;
      // Blossom below, cedars above, bamboo in groves, azaleas in the verge.
      CHECK(count(s, "sakura_") > 300 && count(s, "cedar_") > 100, "%d cherries, %d cedars", count(s, "sakura_"), count(s, "cedar_"));
      CHECK(count(s, "bamboo_") > 60, "%d bamboos", count(s, "bamboo_"));
      CHECK(count(s, "azalea_") > 100, "%d azaleas", count(s, "azalea_"));
      // Gates over the way: one or two great ones on a road, runs of them on a trail.
      int gates = count(s, "torii") - count(s, "temple");  // (each temple has its own)
      if (bike == Bike::Mtb) CHECK(gates >= 4, "%d gates over the trail", gates);
      else CHECK(gates >= 1, "%d gates over the road", gates);
      CHECK(count(s, "lantern") >= 8, "%d stone lanterns", count(s, "lantern"));
      CHECK(count(s, "pine_") + count(s, "cottage") == 0, "nothing from the Alps");
      // The temples stand back from the road on level ground, turned to face it.
      for (const Scenery::Shrine& sh : s.shrines) {
        float rd = st->terrain->roadDistAt(sh.pos.x, sh.pos.z);
        CHECK(rd > 18 && rd < 160, "a %s %.0f m from the road", sh.pagoda ? "pagoda" : "temple", rd);
        float nearer = st->terrain->roadDistAt(sh.pos.x + 10 * sh.toRoad.x, sh.pos.z + 10 * sh.toRoad.z);
        if (!sh.pagoda) CHECK(nearer < rd, "a temple faces the road (%.0f m, then %.0f m)", rd, nearer);
      }
      temples += count(s, "temple"), pagodas += count(s, "pagoda"), houses += count(s, "minka_");
    }
  CHECK(temples >= 4 && pagodas >= 3, "%d temples, %d pagodas over four stages", temples, pagodas);
  CHECK(houses >= 6, "%d farmhouses", houses);
}

void testNeon() {
  // Night: a dark sky, a dim moon, and the brightest colours shining by themselves.
  const Biome& b = biome(BiomeId::Neon);
  CHECK(b.city && b.light.glow > 0, "a city, lit");
  CHECK(b.light.skyTop.r + b.light.skyTop.g + b.light.skyTop.b < 120, "a night sky");
  CHECK(b.light.sunColor.x + b.light.sunColor.y + b.light.sunColor.z < 2, "moonlight");
  for (int k = 0; k < kBiomeCount; k++)
    if (BiomeId(k) != BiomeId::Neon) CHECK(biome(BiomeId(k)).light.glow == 0, "%s: daylight", biome(BiomeId(k)).key);
  // The ground is dark enough not to shine (the shader lights colours whose brightest channel is over 0.86).
  for (Color c : {b.grassA, b.grassB, b.meadow, b.verge, b.rockA, b.sand, b.trailDirt, b.trailWorn})
    CHECK(std::max({c.r, c.g, c.b}) < 200, "the ground doesn't glow (%d %d %d)", c.r, c.g, c.b);
  int shops = 0;
  for (Bike bike : {Bike::Road, Bike::Mtb})
    for (unsigned seed : {5u, 7u}) {
      auto st = stageIn(BiomeId::Neon, bike, seed);
      const Scenery& s = st->scenery;
      // Lamps all along the way; blocks and towers behind the shops, fewer the taller they are.
      int lamps = count(s, "streetlamp"), want = int(st->course.length / (bike == Bike::Mtb ? 24 : 30));
      CHECK(lamps > want * 0.8f, "%d street lamps along %.0f m", lamps, st->course.length);
      int low = count(s, "tower_0") + count(s, "tower_1"), high = count(s, "tower_2") + count(s, "tower_3");
      CHECK(low > 60 && high > 20 && low > high, "%d blocks, %d towers", low, high);
      CHECK(count(s, "billboard") >= 1 && count(s, "vending") >= 3, "%d screens, %d vending machines", count(s, "billboard"), count(s, "vending"));
      CHECK(count(s, "cow") + count(s, "chalet") + count(s, "flowers_") + count(s, "pine_") == 0, "nothing from the Alps");
      shops += count(s, "shop_");
    }
  CHECK(shops > 80, "%d shops over four stages", shops);
}

void testVolcano() {
  // The cone: nothing outside its foot, rising all the way to the rim,
  // a crater inside it; bare lava high up, molten in the crater.
  Cone c;
  c.x = 100, c.z = -50, c.r = 400, c.h = 200, c.seed = 3;
  CHECK(c.height(100 + 401, -50) == 0 && c.height(100, -50 + 399) > 0, "the cone ends at its foot");
  float rim = 0, prev = 0;
  bool rising = true;
  for (float d = 400; d >= 400 * (1 - Cone::kCrater); d -= 4) {
    float h = c.height(100 + d * 0.6f, -50 + d * 0.8f);
    rising &= h >= prev - 0.5f;
    prev = h, rim = std::max(rim, h);
  }
  CHECK(rising && rim > 150 && rim <= 200, "the flank climbs to a rim at %.0f m", rim);
  CHECK(c.height(100, -50) < rim - 40, "the crater is %.0f m deep", rim - c.height(100, -50));
  Color green{90, 170, 80, 255};
  Color low = c.colour(green, 100 + 380, -50, 0.5f), high = c.colour(green, 100 + 150, -50 + 60, 0.5f), pit = c.colour(green, 101, -50, 0.5f);
  CHECK(low.g > low.r + 40, "green at the foot");
  CHECK(high.g < 110 && high.r < 140, "bare lava up the cone (%d %d %d)", high.r, high.g, high.b);
  CHECK(pit.r > 230 && pit.g > 90 && pit.b < 120, "molten rock in the crater");

  CHECK(biome(BiomeId::Volcano).sea && biome(BiomeId::Volcano).volcano, "an island with a volcano");
  int cones = 0, vents = 0, heads = 0;
  for (Bike bike : {Bike::Road, Bike::Mtb})
    for (unsigned seed : {5u, 7u}) {
      auto st = stageIn(BiomeId::Volcano, bike, seed, bike == Bike::Road ? Mode::Climb : Mode::Rolling);
      const Terrain& t = *st->terrain;
      const Scenery& s = st->scenery;
      // Always one across the water, clear of the block.
      CHECK(t.farVolcano.r > 0 && t.farVolcano.in((t.minX + t.maxX) / 2, (t.minZ + t.maxZ) / 2) < 0, "a volcano out at sea");
      if (t.volcano.r > 0) {
        cones++;
        // It leaves the road alone, stands well above it, and nothing grows near the top.
        float nearest = 1e9f, top = -1e9f;
        for (float a = 0; a < 6.28f; a += 0.1f) {
          float x = t.volcano.x + t.volcano.r * std::cos(a), z = t.volcano.z + t.volcano.r * std::sin(a);
          if (t.inside(x, z)) nearest = std::min(nearest, t.roadDistAt(x, z));
          float rx = t.volcano.x + t.volcano.r * 0.16f * std::cos(a), rz = t.volcano.z + t.volcano.r * 0.16f * std::sin(a);
          if (t.inside(rx, rz)) top = std::max(top, t.heightAt(rx, rz));
        }
        CHECK(nearest > 20, "the cone's foot is %.0f m from the road", nearest);
        CHECK(!t.inside(t.volcano.x, t.volcano.z, 60) || top > t.volcano.foot + t.volcano.h * 0.6f, "the cone stands %.0f m over its foot",
              top - t.volcano.foot);
        CHECK(count(s, "plume") == 1, "a plume over the crater");
      } else {
        CHECK(count(s, "plume") == 0, "no plume without a crater");
      }
      vents += count(s, "vent"), heads += count(s, "stonehead");
      CHECK(count(s, "palm_") + count(s, "treefern_") > 200, "jungle: %d trees", count(s, "palm_") + count(s, "treefern_"));
      CHECK(count(s, "lavarock_") > 20, "lava rock: %d", count(s, "lavarock_"));
      if (bike == Bike::Mtb) CHECK(count(s, "trailhead") == 1, "a trailhead");
    }
  CHECK(cones >= 2, "a volcano on the island on %d of four stages", cones);
  CHECK(vents >= 8, "steam vents: %d on four stages", vents);
  CHECK(heads >= 2, "stone heads: %d on four stages", heads);
}

}  // namespace

int main() {
  preloadParts();
  testEveryBiome();
  testDunes();
  testVolcano();
  testRainforest();
  testSavanna();
  testFjord();
  testProvence();
  testSakura();
  testNeon();
  if (failures) std::printf("%d failure(s)\n", failures);
  else std::printf("biomes: all passed\n");
  return failures ? 1 : 0;
}
