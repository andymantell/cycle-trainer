// Workout plans, the ride-screen settings that shape them, the difficulty
// control, and per-profile settings surviving a save and load. No window
// or GPU needed.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "course.h"
#include "profile.h"
#include "ride.h"
#include "workout.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

// The planned part of a workout, segment by segment.
static std::vector<Segment> plan(const WorkoutSpec& spec) {
  WorkoutStream ws(spec);
  std::vector<Segment> out;
  for (int i = 0; i < 100 && !ws.planDone(); i++)
    for (auto& s : ws.nextStage()) out.push_back(s);
  return out;
}
static int count(const std::vector<Segment>& p, const std::string& prefix) {
  int n = 0;
  for (auto& s : p) n += s.label.rfind(prefix, 0) == 0;
  return n;
}
static float total(const std::vector<Segment>& p, const std::string& prefix) {
  float m = 0;
  for (auto& s : p)
    if (s.label.rfind(prefix, 0) == 0) m += s.length;
  return m;
}

int main() {
  // Intervals: as many efforts as asked, on ramps around the effort grade,
  // with warm-up and cool-down there or not.
  {
    WorkoutSpec w = defaultSpec(Mode::Intervals);
    w.seed = 3;
    w.reps = 6;
    w.effortGrade = 4;
    auto p = plan(w);
    CHECK(count(p, "Effort") >= 6);  // a long effort can be cut across stages
    for (auto& s : p)
      if (s.effort) CHECK(s.grade >= 3.0f - 1e-3f && s.grade <= 5.5f + 1e-3f);
    CHECK(count(p, "Warm-up") > 0);
    CHECK(count(p, "Cool-down") > 0);
    CHECK(total(p, "Effort 6 of 6") > 0);
    CHECK(total(p, "Effort 7") == 0);

    w.warmMin = 0;
    w.coolMin = 0;
    auto bare = plan(w);
    CHECK(count(bare, "Warm-up") == 0);
    CHECK(count(bare, "Cool-down") == 0);

    // Harder efforts are ridden faster, so the same minutes cover more road.
    WorkoutSpec easy = w, hard = w;
    easy.effortPct = 90;
    hard.effortPct = 130;
    CHECK(total(plan(hard), "Effort") > total(plan(easy), "Effort") * 1.1f);

    // The planned length follows the settings.
    WorkoutStream a(w), b([&] { WorkoutSpec x = w; x.reps = 10; return x; }());
    CHECK(b.plannedMinutes() > a.plannedMinutes() + 20);
    // ...and matches them: 6 x 4 min efforts, 5 x 3 min recoveries, no warm-up or cool-down.
    CHECK(std::fabs(a.plannedMinutes() - (6 * 4 + 5 * 3)) < 0.5f);
  }

  // The structured sessions: the right pieces, the right targets, and a
  // planned time that adds up.
  {
    auto planOf = [](Mode m, unsigned seed = 4) {
      WorkoutSpec w = defaultSpec(m);
      w.seed = seed;
      return w;
    };
    auto efforts = [](const std::vector<Segment>& p) {
      std::vector<Segment> e;
      for (auto& s : p)
        if (s.effort) e.push_back(s);
      return e;
    };
    // Sweet spot and tempo: steady blocks at the set power and grade.
    for (Mode m : {Mode::SweetSpot, Mode::Tempo}) {
      WorkoutSpec w = planOf(m);
      w.reps = 3;
      auto e = efforts(plan(w));
      CHECK(!e.empty());
      for (auto& s : e) CHECK(s.target == w.effortPct && s.grade == w.effortGrade);
      WorkoutStream ws(w);
      float want = float(w.warmMin + 3 * w.workMin + 2 * w.restMin + w.coolMin);
      CHECK(std::fabs(ws.plannedMinutes() - want) < 0.5f);
    }
    // Pyramid: 5, 4, 3, 2, 1 minute blocks with 4, 3, 2, 1 minute rests.
    {
      WorkoutSpec w = planOf(Mode::Pyramid);
      auto p = plan(w);
      for (int m = 1; m <= 5; m++) CHECK(total(p, std::to_string(m) + " min block") > 0);
      CHECK(total(p, "6 min block") == 0);
      WorkoutStream ws(w);
      CHECK(std::fabs(ws.plannedMinutes() - float(w.warmMin + 15 + 10 + w.coolMin)) < 0.5f);
    }
    // Over-unders: overs steeper than unders, at the same road speed.
    {
      WorkoutSpec w = planOf(Mode::OverUnders);
      auto p = plan(w);
      float gUnder = 0, gOver = 0;
      int unders = 0, overs = 0;
      for (auto& s : p) {
        if (s.label.rfind("Under", 0) == 0) gUnder = s.grade, unders++;
        if (s.label.rfind("Over", 0) == 0) gOver = s.grade, overs++;
      }
      CHECK(unders >= 9 && overs >= 9);  // 3 sets of 12 min: 3 unders and 3 overs each, maybe cut
      CHECK(gOver > gUnder + 0.5f);
      float vU = steadySpeed(w.ftp * w.underPct / 100, gUnder, w.mass), vO = steadySpeed(w.ftp * w.effortPct / 100, gOver, w.mass);
      CHECK(std::fabs(vU - vO) < 0.05f);
    }
    // 30/30s: sets x efforts of 30 seconds.
    {
      WorkoutSpec w = planOf(Mode::ThirtyThirty);
      w.reps = 2;
      w.setReps = 6;
      int hard = 0;
      std::string prev;
      for (auto& s : plan(w)) {
        if (s.label.rfind("Hard", 0) == 0 && s.label != prev) hard++;
        prev = s.label;
      }
      CHECK(hard == 12);
    }
    // Sprints: the number asked for, flat out.
    {
      WorkoutSpec w = planOf(Mode::Sprints);
      w.reps = 6;
      auto e = efforts(plan(w));
      CHECK(count(e, "Sprint!") >= 6);
      for (auto& s : e) CHECK(s.target < 0);
    }
    // Intensity scales every effort's target and leaves the easy parts,
    // the sprints and the planned time alone.
    for (Mode m : {Mode::Intervals, Mode::SweetSpot, Mode::Pyramid, Mode::OverUnders, Mode::ThirtyThirty, Mode::Tempo}) {
      WorkoutSpec base = planOf(m), hard = base;
      hard.intensity = 110;
      // The stages cut segments at different places, so compare the targets
      // each plan uses rather than segment by segment.
      auto targets = [](const std::vector<Segment>& p, bool effort) {
        std::set<int> t;
        for (auto& s : p)
          if (s.effort == effort && s.target > 0) t.insert(int(std::lround(s.target * 10)));
        return t;
      };
      auto a = plan(base), b = plan(hard);
      std::set<int> want;
      for (int t : targets(a, true)) want.insert(int(std::lround(t * 1.1f)));
      CHECK(!want.empty());
      CHECK(targets(b, true) == want);
      CHECK(targets(b, false) == targets(a, false));
      // Faster at more power, so the same minutes cover more road.
      auto effortRoad = [](const std::vector<Segment>& p) {
        float m = 0;
        for (auto& s : p) m += s.effort ? s.length : 0;
        return m;
      };
      CHECK(effortRoad(b) > effortRoad(a) * 1.01f);
      CHECK(std::fabs(WorkoutStream(base).plannedMinutes() - WorkoutStream(hard).plannedMinutes()) < 0.5f);
    }
    {
      WorkoutSpec w = planOf(Mode::Sprints);
      w.intensity = 80;
      for (auto& s : efforts(plan(w))) CHECK(s.target < 0);
    }
    // Over-unders at a higher intensity still keep the overs at the unders' pace.
    {
      WorkoutSpec w = planOf(Mode::OverUnders);
      w.intensity = 90;
      float gUnder = 0, gOver = 0;
      for (auto& s : plan(w)) {
        if (s.label.rfind("Under", 0) == 0) gUnder = s.grade;
        if (s.label.rfind("Over", 0) == 0) gOver = s.grade;
      }
      float vU = steadySpeed(w.ftp * w.underPct * 0.9f / 100, gUnder, w.mass);
      float vO = steadySpeed(w.ftp * w.effortPct * 0.9f / 100, gOver, w.mass);
      CHECK(std::fabs(vU - vO) < 0.05f);
    }
    // Only the rides with efforts offer it.
    CHECK(hasIntensity(Mode::Intervals) && hasIntensity(Mode::OverUnders) && hasIntensity(Mode::Tempo));
    CHECK(!hasIntensity(Mode::Sprints) && !hasIntensity(Mode::Endurance) && !hasIntensity(Mode::Recovery));
    CHECK(!hasIntensity(Mode::Climb) && !hasIntensity(Mode::Random) && !hasIntensity(Mode::RampTest));
    // Out-of-range intensities are held to the range.
    {
      WorkoutSpec w = planOf(Mode::Tempo);
      w.intensity = 500;
      for (auto& s : efforts(plan(w))) CHECK(std::fabs(s.target - w.effortPct * kMaxIntensity / 100.0f) < 0.01f);
    }
    // Endurance and recovery: easy, steady, and never harder than asked,
    // warm-up and cool-down included. No efforts, so no red gantries or
    // countdowns; every piece has the target, so ERG can hold the ride.
    for (Mode m : {Mode::Endurance, Mode::Recovery}) {
      for (unsigned seed : {1u, 4u, 9u}) {
        WorkoutSpec w = planOf(m, seed);
        CHECK(hasTargets(m));
        CHECK(w.effortPct < 76);
        auto p = plan(w);
        CHECK(efforts(p).empty());
        const char* main = m == Mode::Endurance ? "Endurance" : "Easy spin";
        CHECK(count(p, main) >= 2);  // gentle road in pieces, not one flat line
        for (auto& s : p) {
          if (s.label == "Free ride") continue;  // the road on past the plan, in the last stage
          CHECK(s.target > 0 && s.target <= w.effortPct);
          if (s.label == main) CHECK(s.target == w.effortPct && std::fabs(s.grade - w.effortGrade) <= 1.5f + 1e-3f);
        }
        WorkoutStream ws(w);
        CHECK(std::fabs(ws.plannedMinutes() - float(w.warmMin + w.workMin + w.coolMin)) < 0.5f);
      }
    }
    {
      WorkoutSpec e = planOf(Mode::Endurance), r = planOf(Mode::Recovery);
      CHECK(e.effortPct >= 56 && e.effortPct <= 75 && e.workMin == 60);
      CHECK(r.effortPct < 55 && r.workMin == 30);
      CHECK(count(plan(e), "Warm-up") > 0 && count(plan(e), "Cool-down") > 0);
      CHECK(count(plan(r), "Warm-up") == 0);  // easy from the first pedal stroke
      // A longer endurance ride plans longer; the length is the setting.
      e.workMin = 120;
      CHECK(std::fabs(WorkoutStream(e).plannedMinutes() - float(e.warmMin + 120 + e.coolMin)) < 0.5f);
      // A recovery ride stays flat-ish.
      for (auto& s : plan(r))
        if (s.label != "Free ride") CHECK(std::fabs(s.grade) <= 1.0f + 1e-3f);
    }
    // Every card maps to a mode with a name, and the Col des Marmottes to rolling road.
    CHECK(cardMode(kClassicCard) == Mode::Rolling);
    CHECK(cardMode(5) == Mode::SweetSpot && cardMode(10) == Mode::Sprints);
    CHECK(cardMode(11) == Mode::Endurance && cardMode(12) == Mode::Recovery);
    for (int c = 0; c < kRideCards; c++) CHECK(std::string(modeName(cardMode(c))).size() > 0);
  }

  // A big climb's ramps stay in the chosen range (easings go lower).
  {
    WorkoutSpec w = defaultSpec(Mode::Climb);
    w.seed = 11;
    w.minGrade = 3;
    w.maxGrade = 5;
    auto p = plan(w);
    int ramps = 0;
    for (auto& s : p)
      if (s.effort) {
        CHECK(s.grade <= 5.0f + 1e-3f);
        ramps++;
      }
    CHECK(ramps > 0);
  }

  // Rolling hills go no steeper than the steepest hill set.
  {
    WorkoutSpec w = defaultSpec(Mode::Rolling);
    w.seed = 5;
    w.hillGrade = 3;
    for (auto& s : plan(w)) CHECK(s.grade <= 3.0f + 1e-3f);
  }

  // Random road stays inside its range.
  {
    WorkoutSpec w = defaultSpec(Mode::Random);
    w.seed = 9;
    w.minGrade = -2;
    w.maxGrade = 4;
    for (auto& s : plan(w))
      if (s.label != "Easy" && s.label != "Warm-up") CHECK(s.grade >= -2.0f - 1e-3f && s.grade <= 4.0f + 1e-3f);
  }

  // Random gets an easy stretch (down, then flat) after each few minutes of
  // hills, however the hills fall.
  for (unsigned seed : {2u, 21u, 77u}) {
    WorkoutSpec w = defaultSpec(Mode::Random);
    w.seed = seed;
    w.minutes = 60;
    w.workMin = 5;
    w.restMin = 3;
    WorkoutStream ws(w);
    std::vector<Segment> road;
    for (int i = 0; i < 8; i++)
      for (auto& s : ws.nextStage()) road.push_back(s);
    float hilly = 0;
    int easies = 0;
    std::string prev;
    for (auto& s : road) {
      if (s.label == "Warm-up") continue;
      if (s.label == "Easy") {
        if (prev != "Easy") {
          CHECK(hilly >= 5 - 0.01f && hilly <= 5 + 1.5f);
          easies++;
          hilly = 0;
        }
      } else {
        hilly += s.length / steadySpeed(w.ftp * 0.85f, s.grade, w.mass) / 60.0f;
      }
      prev = s.label;
    }
    CHECK(easies >= 4);
  }

  // The same seed rides the same road ("Same as last").
  {
    WorkoutSpec w = defaultSpec(Mode::Random);
    w.seed = 1234;
    auto a = plan(w), b = plan(w);
    CHECK(a.size() == b.size());
    for (size_t i = 0; i < a.size() && i < b.size(); i++) CHECK(a[i].length == b[i].length && a[i].grade == b[i].grade);
  }

  // Difficulty: uphills scaled, downhills as they are, and an easier
  // setting climbs faster at the same power.
  {
    CHECK(std::fabs(feltGrade(8, 0.5f) - 4) < 1e-4f);
    CHECK(feltGrade(-5, 0.5f) == -5);
    CHECK(feltGrade(6, 0) == 0);
    Course hill = makeCourse("hill", {{3000, 8, "", true}}, 0, 1);
    auto climb = [&](float difficulty) {
      RideParams rp;
      rp.difficulty = difficulty;
      Ride r;
      r.s = 200;
      r.v = 3;
      for (int i = 0; i < 60 * 60; i++) r.step(hill, 200, 1.0f / 60, rp);
      return r.distance;
    };
    CHECK(climb(0.5f) > climb(1.0f) * 1.3f);
    CHECK(climb(1.5f) < climb(1.0f));
  }

  // Age: not given or 14 and over is an adult; under 14 a young rider.
  {
    Profile p;
    CHECK(!p.young());
    p.age = 13;
    CHECK(p.young());
    p.age = 14;
    CHECK(!p.young());
  }

  // Ride settings are kept per profile.
  {
    std::string dir = std::string(TEST_TMP) + "/workout_test_config";
    std::filesystem::remove_all(dir);
    setenv("XDG_CONFIG_HOME", dir.c_str(), 1);
    Profiles ps;
    ps.load();
    ps.list[0].name = "Kid";
    ps.list[0].age = 12;
    ps.list[0].lastCard = 2;
    ps.list[0].rides[2].reps = 3;
    ps.list[0].rides[2].effortPct = 95;
    ps.list[0].rides[2].difficulty = 60;
    ps.list[0].rides[5].intensity = 95;
    ps.list[0].rides[0].sameRoute = true;
    ps.list[0].rides[0].seed = 777;
    ps.list[0].rides[11].workMin = 90;  // the newest cards keep their settings too
    ps.list[0].rides[12].effortPct = 45;
    ps.save();
    Profiles back;
    back.load();
    CHECK(back.list[0].name == "Kid");
    CHECK(back.list[0].age == 12);
    CHECK(back.list[0].young());
    CHECK(back.list[0].lastCard == 2);
    CHECK(back.list[0].rides[2].reps == 3);
    CHECK(back.list[0].rides[2].effortPct == 95);
    CHECK(back.list[0].rides[2].difficulty == 60);
    CHECK(back.list[0].rides[5].intensity == 95);
    CHECK(back.list[0].rides[6].intensity == 100);
    CHECK(back.list[0].rides[0].sameRoute);
    CHECK(back.list[0].rides[0].seed == 777u);
    CHECK(back.list[0].rides[11].workMin == 90 && back.list[0].rides[11].mode == Mode::Endurance);
    CHECK(back.list[0].rides[12].effortPct == 45);
    CHECK(back.list[0].rides[1].hillGrade == defaultSpec(Mode::Rolling).hillGrade);
    std::filesystem::remove_all(dir);
  }

  // A profiles.json from when there was a fifteenth card (My workouts, since
  // taken away): the extra card's settings are dropped and a rider who
  // last picked it starts on the first card.
  {
    std::string dir = std::string(TEST_TMP) + "/workout_test_oldcards";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir + "/cycle-trainer");
    setenv("XDG_CONFIG_HOME", dir.c_str(), 1);
    std::string rides;
    for (int i = 0; i < 15; i++) rides += std::string(i ? "," : "") + "{\"minutes\": " + std::to_string(20 + i) + "}";
    std::ofstream(dir + "/cycle-trainer/profiles.json")
        << "{\"last\": 0, \"profiles\": [{\"name\": \"Old\", \"last_card\": 14, \"rides\": [" << rides << "]}]}\n";
    Profiles ps;
    ps.load();
    CHECK(ps.list.size() == 1 && ps.list[0].name == "Old");
    CHECK(ps.list[0].lastCard == 0);
    CHECK(ps.list[0].rides[13].minutes == 33 && ps.list[0].rides[13].mode == Mode::RampTest);
    std::filesystem::remove_all(dir);
  }

  if (failures) std::printf("%d check(s) failed\n", failures);
  else std::printf("workout_test: all passed\n");
  return failures ? 1 : 0;
}
