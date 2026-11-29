// Personal bests (power over set times, longest ride, most climbing,
// climb times), the ghost's trace of a ride, and how both are kept.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

#include "bests.h"
#include "ghost.h"
#include "workout.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

static bool near(float a, float b, float tol = 0.01f) { return std::fabs(a - b) <= tol; }

// A ride at `watts` for `secs` seconds, at `speed` m/s.
static std::vector<RideSample> steady(int secs, float watts, float speed) {
  std::vector<RideSample> v;
  for (int i = 0; i <= secs; i++) v.push_back({float(i), speed * float(i), 0, watts, 90, speed});
  return v;
}

int main() {
  // Power bests: the best run of each length, not the average of the ride.
  {
    auto s = steady(600, 150, 8);
    for (int i = 100; i < 105; i++) s[size_t(i)].power = 800;  // a 5 s sprint
    for (int i = 300; i < 360; i++) s[size_t(i)].power = std::max(s[size_t(i)].power, 400.0f);  // a hard minute
    CHECK(near(bestPower(s, 5), 800));
    CHECK(near(bestPower(s, 60), 400));
    CHECK(bestPower(s, 300) > 150 && bestPower(s, 300) < 400);
    CHECK(bestPower(s, 1200) == 0);  // the ride is shorter than that
    CHECK(bestPower({}, 5) == 0);
  }

  // A ride's bests against the ones before: what's beaten is said, with what it was.
  {
    Bests b;
    RideSummary r;
    r.start = 1000, r.distance = 12000, r.climbed = 300;
    auto first = updateBests(b, r, steady(400, 200, 8), {});
    // 5 s, 1 min, 5 min power, longest ride, most climbing; no 20 min yet.
    CHECK(first.size() == 5);
    CHECK(near(b.power[0].value, 200) && b.power[0].when == 1000);
    CHECK(b.power[3].value == 0);
    CHECK(first[0].was.empty());
    RideSummary r2 = r;
    r2.start = 2000, r2.distance = 10000, r2.climbed = 500;
    auto s2 = steady(400, 150, 8);
    for (int i = 0; i < 5; i++) s2[size_t(i)].power = 600;
    auto second = updateBests(b, r2, s2, {});
    CHECK(second.size() == 2);  // 5 s power and most climbing
    CHECK(second[0].what == "5 s power" && second[0].now == "600 W" && second[0].was == "200 W");
    CHECK(second[1].what == "Most climbing" && second[1].now == "500 m" && second[1].was == "300 m");
    CHECK(near(b.longest.value, 12000) && b.longest.when == 1000);  // the longer one stays
  }

  // Climbs: the first time up sets the time; a faster one is a best.
  {
    Bests b;
    ClimbTime t{"c1", "Col du Loup", 600, 250, 100, 1000};
    CHECK(!beatsClimb(b, t));
    RideSummary r;
    CHECK(updateBests(b, r, {}, {t}).empty());
    CHECK(b.climbs.size() == 1);
    ClimbTime slower = t;
    slower.seconds = 650, slower.when = 2000;
    CHECK(!beatsClimb(b, slower));
    updateBests(b, r, {}, {slower});
    CHECK(b.climbs.size() == 1 && b.climbs[0].seconds == 600 && b.climbs[0].when == 1000);
    ClimbTime quicker = t;
    quicker.seconds = 575, quicker.when = 3000;
    NewBest nb;
    CHECK(beatsClimb(b, quicker, &nb));
    CHECK(nb.what == "Col du Loup" && nb.now == "9:35" && nb.was == "10:00");
    auto said = updateBests(b, r, {}, {quicker});
    CHECK(said.size() == 1 && b.climbs[0].seconds == 575);
    // Only the latest climbs are kept.
    for (int i = 0; i < 70; i++) updateBests(b, r, {}, {{"k" + std::to_string(i), "Hill", 100, 50, 100, i}});
    CHECK(b.climbs.size() == Bests::kMaxClimbs);
    CHECK(b.climb("c1") == nullptr && b.climb("k69") != nullptr);
  }

  // A climb's key is its road, not its name; its timing starts at the low point.
  {
    Course a = makeCourse("Col A", {{500, -3}, {2000, 7}, {500, -5}}, 1000, 3);
    Course b = makeCourse("Col B", {{500, -3}, {2000, 7}, {500, -5}}, 1400, 9);
    Course c = makeCourse("Col A", {{500, -3}, {2000, 7.5f}, {500, -5}}, 1000, 3);
    CHECK(climbKey(a) == climbKey(b));
    CHECK(climbKey(a) != climbKey(c));
    float from = climbStartAt(a);
    CHECK(from > 400 && from < 600);
    CHECK(a.summitAt() > from);
  }

  // Bests survive a save and load; a missing or damaged file is no bests.
  {
    std::string dir = std::string(TEST_TMP) + "/bests_test.tmp";
    std::filesystem::remove_all(dir);
    CHECK(loadBests(dir).longest.value == 0);
    Bests b;
    b.power[2] = {287, 55};
    b.longest = {42000, 66};
    b.climbs.push_back({"c9", "Passo dello Sole", 1234, 420, 80, 77});
    CHECK(saveBests(dir, b));
    Bests l = loadBests(dir);
    CHECK(near(l.power[2].value, 287) && l.power[2].when == 55);
    CHECK(near(l.longest.value, 42000));
    CHECK(l.climbs.size() == 1 && l.climbs[0].name == "Passo dello Sole" && l.climbs[0].difficulty == 80);
    {
      std::FILE* f = std::fopen((dir + "/bests.json").c_str(), "w");
      std::fputs("{ not json", f);
      std::fclose(f);
    }
    CHECK(loadBests(dir).climbs.empty());
    // Seeded from rides already saved.
    Bests s;
    RideSummary r1, r2;
    r1.distance = 5000, r1.climbed = 400, r1.start = 1;
    r2.distance = 9000, r2.climbed = 100, r2.start = 2;
    seedBests(s, {r1, r2});
    CHECK(near(s.longest.value, 9000) && s.longest.when == 2 && near(s.climbed.value, 400) && s.climbed.when == 1);
  }

  // The ghost's trace: when it reached each 10 m, and where it was when.
  {
    GhostTrace g = traceFrom(steady(100, 200, 5), "r1", 10, 90);  // 500 m at 5 m/s
    CHECK(!g.empty());
    CHECK(near(g.length(), 500) && near(g.seconds(), 100));
    CHECK(near(g.timeAt(250), 50));
    CHECK(g.timeAt(600) < 0);
    CHECK(near(g.distanceAt(20), 100));
    CHECK(near(g.distanceAt(0), 0) && near(g.distanceAt(500), 500));
    CHECK(near(g.speedAt(50), 5, 0.05f));
    CHECK(g.speedAt(200) == 0);
    // Ahead: here sooner than the ghost was.
    bool ok = false;
    CHECK(near(aheadBy(g, 250, 45, &ok), 5) && ok);
    CHECK(near(aheadBy(g, 250, 53), -3));
    aheadBy(g, 900, 10, &ok);
    CHECK(!ok);
    // Up to a distance (the classic col, then the free road after it).
    GhostTrace cut = traceFrom(steady(100, 200, 5), "r1", 10, 90, 200);
    CHECK(near(cut.length(), 200));
    // Stops along the way are in the times.
    auto stop = steady(100, 200, 5);
    for (size_t i = 40; i < stop.size(); i++) stop[i].distance = std::min(stop[i].distance, 200.0f + std::max(0.0f, float(i) - 60) * 5);
    GhostTrace st = traceFrom(stop, "r1", 0, 100);
    CHECK(near(st.timeAt(200), 40, 0.6f) && st.timeAt(210) > 60);
    CHECK(st.distanceAt(50) >= 200 && st.distanceAt(50) < 210);  // within a mark of where it stopped
  }

  // Which ride becomes the ghost: the first, then only a faster one that got as far.
  {
    GhostTrace none;
    GhostTrace slow = traceFrom(steady(200, 200, 5), "r", 0, 100);   // 1000 m in 200 s
    GhostTrace quick = traceFrom(steady(200, 200, 6), "r", 0, 100);  // 1200 m, 1000 m in ~167 s
    GhostTrace shortQuick = traceFrom(steady(100, 200, 6), "r", 0, 100);  // only 600 m
    CHECK(faster(slow, none));
    CHECK(faster(quick, slow));
    CHECK(!faster(slow, quick));
    CHECK(!faster(shortQuick, slow));
    CHECK(!faster(none, slow));
  }

  // The route: the same settings give the same key; the road's settings
  // change it, the difficulty and trainer mode don't.
  {
    WorkoutSpec a = defaultSpec(Mode::Random);
    a.seed = 1234;
    WorkoutSpec b = a;
    b.difficulty = 60, b.control = 1, b.resistance = 70, b.sameRoute = true;
    CHECK(routeKey(a, false) == routeKey(b, false));
    WorkoutSpec c = a;
    c.seed = 1235;
    CHECK(routeKey(a, false) != routeKey(c, false));
    WorkoutSpec d = a;
    d.bike = 1;
    CHECK(routeKey(a, false) != routeKey(d, false));
    CHECK(routeKey(a, true) == routeKey(c, true));  // the classic col is one road
    CHECK(routeKey(a, true) != routeKey(d, true));
  }

  // Ghosts are kept: the fastest of a route, a slower ride leaves it, and
  // only the newest kMaxGhosts routes stay.
  {
    std::string dir = std::string(TEST_TMP) + "/ghost_test.tmp";
    std::filesystem::remove_all(dir);
    CHECK(loadGhost(dir, "r1").empty());
    GhostTrace slow = traceFrom(steady(200, 200, 5), "r1", 100, 90);
    CHECK(recordGhost(dir, slow, loadGhost(dir, "r1")));
    GhostTrace l = loadGhost(dir, "r1");
    CHECK(l.times.size() == slow.times.size() && l.when == 100 && l.difficulty == 90);
    CHECK(near(l.timeAt(500), 100, 0.06f));
    GhostTrace slower = traceFrom(steady(200, 200, 4.5f), "r1", 200, 100);
    CHECK(!recordGhost(dir, slower, l));
    CHECK(loadGhost(dir, "r1").when == 100);
    GhostTrace quick = traceFrom(steady(200, 200, 6), "r1", 300, 100);
    CHECK(recordGhost(dir, quick, l));
    CHECK(loadGhost(dir, "r1").when == 300);
    CHECK(loadGhost(dir, "r2").empty());  // another route's file isn't this one's
    for (int i = 0; i < kMaxGhosts + 5; i++) {
      GhostTrace g = traceFrom(steady(20, 200, 5), "x" + std::to_string(i), i, 100);
      CHECK(saveGhost(dir, g));
    }
    int files = 0;
    for (auto& e : std::filesystem::directory_iterator(dir + "/ghosts")) files += e.path().extension() == ".json";
    CHECK(files == kMaxGhosts);
  }

  if (failures) std::printf("%d failure(s)\n", failures);
  else std::printf("bests: all passed\n");
  return failures ? 1 : 0;
}
