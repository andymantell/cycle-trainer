// The ride log (a sample a second, normalised power), saved rides per
// profile, the difficulty nudge from "how did that feel?", and profile ids.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

#include "profile.h"
#include "ride_log.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

int main() {
  // A sample per whole second, however the frames fall.
  {
    RideLog log;
    log.start(1000, "Random");
    Ride r;
    for (int i = 0; i < 600; i++) {  // 10 s at 60 fps
      r.time += 1.0f / 60;
      r.distance += 0.1f;
      r.power = 200;
      log.update(r, 500);
    }
    CHECK(log.samples().size() >= 10 && log.samples().size() <= 11);
    r.time += 2.5f;  // a long frame
    log.update(r, 500);
    CHECK(log.samples().size() >= 12 && log.samples().size() <= 13);
    CHECK(log.samples().back().elevation == 500);
  }

  // Normalised power: steady power is itself; surges count for more than
  // their average.
  {
    RideLog steady, surgy;
    steady.start(0, "x");
    surgy.start(0, "x");
    Ride a, b;
    for (int s = 0; s < 1200; s++) {
      a.time = b.time = float(s);
      a.power = 200;
      b.power = (s / 60) % 2 ? 300 : 100;  // a minute hard, a minute easy: averages 200
      steady.update(a, 0);
      surgy.update(b, 0);
    }
    CHECK(std::fabs(steady.normalisedPower() - 200) < 0.5f);
    CHECK(surgy.normalisedPower() > 215);
  }

  // Too easy: harder next time; too hard: easier; within 0 to 150%.
  CHECK(nextDifficulty(100, Feel::TooEasy) == 110);
  CHECK(nextDifficulty(100, Feel::TooHard) == 90);
  CHECK(nextDifficulty(100, Feel::AboutRight) == 100);
  CHECK(nextDifficulty(150, Feel::TooEasy) == 150);
  CHECK(nextDifficulty(0, Feel::TooHard) == 0);

  // Heart rate: logged a second at a time; average and max over the
  // seconds that had one (a strap that came and went), none without.
  {
    RideLog log;
    log.start(0, "x");
    Ride r;
    for (int s = 0; s < 100; s++) {
      r.time = float(s);
      r.heartRate = s < 20 ? 0 : s < 60 ? 120 : 160;
      log.update(r, 0);
    }
    CHECK(log.samples()[10].heartRate == 0 && log.samples()[30].heartRate == 120);
    RideSummary s = log.summary(r);
    CHECK(std::fabs(s.avgHeartRate - 140) < 0.01f);  // 40 s at 120, 40 at 160
    CHECK(s.maxHeartRate == 160);
    RideLog none;
    none.start(0, "x");
    Ride q;
    for (int s = 0; s < 30; s++) q.time = float(s), none.update(q, 0);
    CHECK(none.summary(q).avgHeartRate == 0 && none.summary(q).maxHeartRate == 0);
  }

  // Sessions with targets: 5% either way, within 70 to 130%, from the
  // nearest step (a ride with ERG nudged to 105% of 95% lands on 100).
  CHECK(nextIntensity(100, Feel::TooEasy) == 105);
  CHECK(nextIntensity(100, Feel::TooHard) == 95);
  CHECK(nextIntensity(100, Feel::AboutRight) == 100);
  CHECK(nextIntensity(130, Feel::TooEasy) == 130);
  CHECK(nextIntensity(70, Feel::TooHard) == 70);
  CHECK(nextIntensity(99, Feel::AboutRight) == 100);
  CHECK(nextIntensity(200, Feel::AboutRight) == 130);

  // The line under the answers says what will change.
  CHECK(nextTimeNote(Adjust::Intensity, 100, Feel::Unsaid).empty());
  CHECK(nextTimeNote(Adjust::Nothing, 100, Feel::TooEasy).empty());
  CHECK(nextTimeNote(Adjust::Intensity, 100, Feel::TooEasy) ==
        "Next time this session's efforts will be harder (intensity 105%)");
  CHECK(nextTimeNote(Adjust::Intensity, 100, Feel::TooHard) ==
        "Next time this session's efforts will be easier (intensity 95%)");
  CHECK(nextTimeNote(Adjust::Difficulty, 100, Feel::TooHard) ==
        "Next time this ride's hills will feel easier (difficulty 90%)");
  CHECK(nextTimeNote(Adjust::Difficulty, 100, Feel::AboutRight) == "Next time: the same");
  CHECK(nextTimeNote(Adjust::Intensity, 130, Feel::TooEasy) == "Next time: the same (that's the limit)");

  // Too short a ride isn't kept.
  {
    RideSummary s;
    s.seconds = 30;
    s.distance = 200;
    CHECK(!worthKeeping(s));
    s.seconds = 600;
    s.distance = 4000;
    CHECK(worthKeeping(s));
  }

  std::string dir = std::string(TEST_TMP) + "/ride_log_test_config";
  std::filesystem::remove_all(dir);

  // Saved rides: added in order, the newest rewritten with its feel.
  {
    std::string rides = dir + "/rides/abc";
    RideSummary a;
    a.start = 100, a.workout = "Random", a.seconds = 1500, a.distance = 10700, a.normPower = 185;
    RideSummary b = a;
    b.start = 200, b.workout = "Sweet spot";
    CHECK(saveRide(rides, a));
    CHECK(saveRide(rides, b));
    b.feel = Feel::TooHard;
    CHECK(saveRide(rides, b, true));
    auto back = loadRides(rides);
    CHECK(back.size() == 2);
    CHECK(back[0].workout == "Random" && back[0].feel == Feel::Unsaid);
    CHECK(back[1].workout == "Sweet spot" && back[1].feel == Feel::TooHard);
    CHECK(std::fabs(back[0].normPower - 185) < 0.01f);
    CHECK(back[0].avgHeartRate == 0 && back[0].maxHeartRate == 0);
    CHECK(loadRides(dir + "/rides/none").empty());
    // With a heart rate it's kept; rides saved before heart rate load as none.
    RideSummary c = a;
    c.start = 300, c.avgHeartRate = 141.5f, c.maxHeartRate = 172;
    CHECK(saveRide(rides, c));
    back = loadRides(rides);
    CHECK(back.size() == 3 && std::fabs(back[2].avgHeartRate - 141.5f) < 0.01f && back[2].maxHeartRate == 172);
  }

  // Profiles get lasting, distinct ids, so renaming keeps the rides.
  {
    setenv("XDG_CONFIG_HOME", dir.c_str(), 1);
    Profiles ps;
    ps.load();
    ps.list.push_back(Profile{});
    ps.list[1].id = ps.list[0].id;  // a clash to sort out
    ps.save();
    std::set<std::string> ids;
    for (auto& p : ps.list) {
      CHECK(!p.id.empty());
      ids.insert(p.id);
    }
    CHECK(ids.size() == 2);
    std::string first = ps.list[0].id;
    ps.list[0].name = "Renamed";
    ps.save();
    Profiles back;
    back.load();
    CHECK(back.list[0].id == first);
    CHECK(back.ridesDir(back.list[0]) == ps.ridesDir(ps.list[0]));
  }

  // A damaged profiles.json doesn't wipe the profiles: it is set aside and
  // the copy from before the last save is used. A save that can't be
  // written leaves the file alone.
  {
    namespace fs = std::filesystem;
    const std::string path = dir + "/cycle-trainer/profiles.json";
    Profiles ps;
    ps.load();
    CHECK(ps.problem.empty());
    ps.list[0].name = "Andy";
    ps.list[0].strava.refreshToken = "keep-me";
    ps.trainer = "E0:11:22:33:44:55";  // the trainer ridden last is kept too
    CHECK(ps.save());
    {
      Profiles saved;
      saved.load();
      CHECK(saved.trainer == "E0:11:22:33:44:55");
    }
    ps.list[0].ftp = 250;
    CHECK(ps.save());  // the save before this one is now the .bak
    CHECK(fs::exists(path + ".bak"));
    CHECK((fs::status(path).permissions() & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none);
    CHECK((fs::status(path + ".bak").permissions() & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none);

    { std::ofstream cut(path, std::ios::trunc); cut << "{\"profiles\": [{\"name\": \"An"; }  // a write cut short
    Profiles back;
    back.load();
    CHECK(!back.problem.empty());
    CHECK(back.list.size() == ps.list.size());
    CHECK(back.list[0].name == "Andy" && back.list[0].strava.refreshToken == "keep-me");
    CHECK(fs::exists(path + ".damaged"));
    CHECK(back.save());  // and it carries on from there
    Profiles again;
    again.load();
    CHECK(again.problem.empty() && again.list[0].name == "Andy");

    // No good copy either: the default rider, but the damaged file is kept.
    fs::remove(path + ".damaged");
    { std::ofstream cut(path, std::ios::trunc); cut << "not json"; }
    { std::ofstream cut(path + ".bak", std::ios::trunc); }
    Profiles none;
    none.load();
    CHECK(!none.problem.empty() && none.list.size() == 1 && none.list[0].name == "Rider");
    CHECK(fs::exists(path + ".damaged"));

    // A save that can't be written says so and leaves what was there.
    CHECK(again.save());
    fs::create_directory(path + ".tmp");  // in the way of the temporary file
    again.list[0].name = "Changed";
    CHECK(!again.save());
    CHECK(!again.problem.empty());
    fs::remove_all(path + ".tmp");
    Profiles kept;
    kept.load();
    CHECK(kept.list[0].name == "Andy");
  }
  std::filesystem::remove_all(dir);

  if (failures) std::printf("%d check(s) failed\n", failures);
  else std::printf("ride_log_test: all passed\n");
  return failures ? 1 : 0;
}
