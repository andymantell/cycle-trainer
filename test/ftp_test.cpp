// FTP from riding: the ramp test's plan and result, the estimate from a
// ride's best 20 minutes, and what each does to the profile's FTP.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "ftp.h"
#include "profile.h"
#include "ride_log.h"
#include "workout.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

// Samples a second apart at `watts` for `seconds`, after `out`.
static void ride(std::vector<RideSample>& out, float watts, int seconds) {
  for (int i = 0; i < seconds; i++) {
    RideSample s;
    s.t = float(out.size());
    s.power = watts;
    out.push_back(s);
  }
}

// A ramp test ridden to `steps` whole steps after a warm-up.
static std::vector<RideSample> rampRide(const WorkoutSpec& w, int steps, int extraSeconds = 0) {
  std::vector<RideSample> s;
  ride(s, 0.65f * w.ftp, w.warmMin * 60);
  for (int i = 0; i < steps; i++) ride(s, float(w.rampStart + i * w.rampStep), 60);
  if (extraSeconds) ride(s, float(w.rampStart + steps * w.rampStep), extraSeconds);
  return s;
}

int main() {
  // Best power over a window.
  {
    std::vector<RideSample> s;
    ride(s, 200, 300);
    ride(s, 400, 60);
    ride(s, 200, 300);
    CHECK(std::fabs(bestPower(s, 60) - 400) < 0.01f);
    CHECK(std::fabs(bestPower(s, 1) - 400) < 0.01f);
    CHECK(bestPower(s, 20 * 60) == 0);  // an 11-minute ride has no 20 minutes
    ride(s, 300, 20 * 60);
    CHECK(std::fabs(bestPower(s, 20 * 60) - 300) < 0.01f);
  }

  // The ramp test is a card of its own, after the structured sessions, for adults.
  {
    CHECK(cardMode(kRampCard) == Mode::RampTest);
    CHECK(kRampCard == 13 && kRampCard < kRideCards);  // cards only go on the end: My workouts came after it
    CHECK(hasTargets(Mode::RampTest));
    CHECK(std::string(modeName(Mode::RampTest)) == "FTP ramp test");
    Profile kid;
    kid.age = 12;
    CHECK(kid.young());
    WorkoutSpec w = defaultSpec(Mode::RampTest);
    CHECK(w.control == 1);  // ERG by default
    CHECK(w.rampStart == 100 && w.rampStep == 20 && w.warmMin == 5);
  }

  // Its plan: a warm-up, then one-minute steps 20 W apart, each steeper,
  // on past twice FTP.
  {
    WorkoutSpec w = defaultSpec(Mode::RampTest);
    w.ftp = 250, w.mass = 82, w.seed = 3;
    WorkoutStream ws(w);
    std::vector<Segment> plan;
    for (int i = 0; i < 200 && !ws.planDone(); i++)
      for (auto& s : ws.nextStage()) plan.push_back(s);
    std::vector<Segment> steps;
    for (auto& s : plan)
      if (s.label.rfind("Step ", 0) == 0) steps.push_back(s);
    CHECK(plan.front().label == "Warm-up");
    CHECK(int(steps.size()) == rampSteps(w));
    CHECK(rampSteps(w) >= 15);
    CHECK(!steps.empty() && steps[0].label == "Step 1: 100 W");
    float prevW = 0, prevG = -100;
    bool rising = true, minute = true;
    for (auto& s : steps) {
      float watts = w.ftp * s.target / 100;
      rising = rising && watts > prevW + 19.9f && s.grade >= prevG - 0.01f;
      prevW = watts, prevG = s.grade;
      float secs = s.length / steadySpeed(watts, s.grade, w.mass);
      minute = minute && std::fabs(secs - 60) < 3;
    }
    CHECK(rising);
    CHECK(minute);
    CHECK(prevW >= 2 * w.ftp - 20);
    // Riding it as hills: the grades the steps get to stay rideable.
    CHECK(!steps.empty() && steps.back().grade < 20);
    // How long the test should take at the profile's FTP: 5 min warm-up,
    // then steps to about FTP / 0.75 (333 W for 250 W).
    CHECK(std::fabs(rampExpectedMinutes(w) - (5 + (333.33f - 100) / 20 + 1)) < 0.1f);
  }

  // The result: 75% of the best minute.
  {
    WorkoutSpec w = defaultSpec(Mode::RampTest);
    w.ftp = 220;
    auto s = rampRide(w, 12);  // last whole step 320 W
    CHECK(rampTestFtp(s, w) == 240);
    // Half way through the next step: the best minute straddles them.
    auto s2 = rampRide(w, 12, 30);
    CHECK(rampTestFtp(s2, w) == int(std::lround(0.75f * 330)));
    // Stopped after two steps: no result.
    CHECK(rampTestFtp(rampRide(w, 2), w) == 0);
    CHECK(rampTestFtp({}, w) == 0);
  }

  // What a ride does to the FTP.
  {
    WorkoutSpec ramp = defaultSpec(Mode::RampTest);
    ramp.ftp = 220;
    RideSummary sum;
    auto s = rampRide(ramp, 12);
    FtpChange c = ftpAfterRide(220, sum, s, ramp);
    CHECK(c.ramp && c.from == 220 && c.to == 240 && c.found == 240 && c.changed());
    CHECK(c.line() == "Ramp test: your FTP is now 240 W (was 220 W)");
    // A ramp test can lower it too.
    c = ftpAfterRide(300, sum, s, ramp);
    CHECK(c.ramp && c.to == 240);
    // Or keep it.
    c = ftpAfterRide(240, sum, s, ramp);
    CHECK(c.ramp && !c.changed() && c.line() == "Ramp test: your FTP stays at 240 W");
    // A test stopped too soon changes nothing.
    c = ftpAfterRide(220, sum, rampRide(ramp, 2), ramp);
    CHECK(!c.ramp && !c.changed() && c.line().empty());

    // Any other ride: 95% of its best 20 minutes, and only ever upwards.
    WorkoutSpec free = defaultSpec(Mode::Rolling);
    std::vector<RideSample> hard;
    ride(hard, 150, 600);
    ride(hard, 250, 1200);
    sum.best20 = bestPower(hard, 1200);
    c = ftpAfterRide(220, sum, hard, free);
    CHECK(!c.ramp && c.found == 238 && c.to == 238);
    CHECK(c.line() == "A strong ride! Your FTP goes up to 238 W (was 220 W)");
    c = ftpAfterRide(260, sum, hard, free);
    CHECK(c.found == 238 && !c.changed() && c.line().empty());
    // Under 20 minutes: nothing to go on.
    sum.best20 = 0;
    c = ftpAfterRide(100, sum, hard, free);
    CHECK(c.found == 0 && !c.changed());
    // A ramp test ridden as some other card is just a ride.
    sum.best20 = bestPower(s, 1200);
    c = ftpAfterRide(220, sum, s, free);
    CHECK(!c.ramp);
  }

  // The profile screen's estimate: the best of the last six weeks' rides.
  {
    const long now = 2000000000L, day = 86400;
    std::vector<RideSummary> rides(4);
    rides[0].start = now - 60 * day, rides[0].ftpEstimate = 260;  // too long ago
    rides[1].start = now - 30 * day, rides[1].ftpEstimate = 205;
    rides[2].start = now - 2 * day, rides[2].ftpEstimate = 0;  // a short ride
    rides[3].start = now - 1 * day, rides[3].ftpEstimate = 198;
    CHECK(recentFtpEstimate(rides, now) == 205);
    CHECK(recentFtpEstimate(rides, now, 100) == 260);
    CHECK(recentFtpEstimate({}, now) == 0);
  }

  // The new numbers survive saving: the ride's, and the ramp card's settings.
  {
    std::string dir = std::string(TEST_TMP) + "/ftp_test_tmp";
    std::filesystem::remove_all(dir);
    RideSummary r;
    r.start = 123, r.seconds = 1800, r.distance = 15000, r.best20 = 251.5f, r.ftpEstimate = 239;
    CHECK(saveRide(dir, r));
    auto back = loadRides(dir);
    CHECK(back.size() == 1 && std::fabs(back[0].best20 - 251.5f) < 0.01f && back[0].ftpEstimate == 239);

    setenv("XDG_CONFIG_HOME", dir.c_str(), 1);
    Profiles ps;
    ps.load();
    ps.list[0].rides[kRampCard].rampStart = 80;
    ps.list[0].rides[kRampCard].rampStep = 15;
    ps.list[0].ftp = 239;
    ps.save();
    Profiles again;
    again.load();
    CHECK(again.list[0].rides[kRampCard].rampStart == 80 && again.list[0].rides[kRampCard].rampStep == 15);
    CHECK(again.list[0].rides[kRampCard].control == 1);
    CHECK(again.list[0].ftp == 239);
    std::filesystem::remove_all(dir);
  }

  if (failures) std::printf("%d failures\n", failures);
  else std::printf("ftp: all passed\n");
  return failures ? 1 : 0;
}
