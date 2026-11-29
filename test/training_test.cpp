// Training load: a ride's load, fitness and fatigue over the days, the
// weeks (Monday to Sunday, local time), the weekly goal and its streak,
// and the ride's FTP kept with it.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <string>

#include "profile.h"
#include "ride_log.h"
#include "training.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)
static bool near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

// A local time, for the zone the test sets.
static long at(int y, int mo, int d, int h = 12) {
  std::tm t{};
  t.tm_year = y - 1900, t.tm_mon = mo - 1, t.tm_mday = d, t.tm_hour = h, t.tm_isdst = -1;
  return long(std::mktime(&t));
}
static RideSummary ride(long start, float minutes, float np, float ftp = 0) {
  RideSummary r;
  r.start = start;
  r.seconds = minutes * 60;
  r.normPower = r.avgPower = np;
  r.ftp = ftp;
  r.distance = minutes * 500;
  return r;
}

int main() {
  // London: clocks go forward on 29 March 2026 and back on 25 October.
  setenv("TZ", "Europe/London", 1);
  tzset();

  // A ride's load: an hour at FTP is 100; half the intensity a quarter of it.
  {
    CHECK(near(rideLoad(ride(0, 60, 250), 250), 100, 0.01f));
    CHECK(near(rideLoad(ride(0, 60, 125), 250), 25, 0.01f));
    CHECK(near(rideLoad(ride(0, 30, 250), 250), 50, 0.01f));
    // The FTP kept with the ride wins over today's.
    CHECK(near(rideLoad(ride(0, 60, 200, 200), 250), 100, 0.01f));
    // No FTP or no power: nothing.
    CHECK(rideLoad(ride(0, 60, 200), 0) == 0);
    CHECK(rideLoad(ride(0, 60, 0), 250) == 0);
    // Normalised power missing (an old ride): the average stands in.
    RideSummary r = ride(0, 60, 0);
    r.avgPower = 250;
    CHECK(near(rideLoad(r, 250), 100, 0.01f));
  }

  // Weeks start on Monday at local midnight.
  {
    long sun = at(2026, 11, 29), mon = at(2026, 11, 23, 0);
    CHECK(weekStart(sun) == mon);
    CHECK(weekStart(mon) == mon);
    CHECK(weekStart(mon - 1) == at(2026, 11, 16, 0));
    // Across the October clock change: the week of 25 Oct starts on the 19th.
    CHECK(weekStart(at(2026, 10, 25, 23)) == at(2026, 10, 19, 0));
    CHECK(weekStart(at(2026, 10, 26, 0)) == at(2026, 10, 26, 0));
  }

  // Fitness and fatigue: nothing with no rides; a block of riding raises
  // fatigue faster than fitness, so form drops; rest brings it back.
  {
    long now = at(2026, 11, 29);
    TrainingState none = trainingAt({}, 250, now);
    CHECK(none.fitness == 0 && none.fatigue == 0 && none.form() == 0);
    std::vector<RideSummary> rides;
    for (int d = 0; d < 14; d++) rides.push_back(ride(at(2026, 11, 2 + d), 60, 250));  // 2..15 Nov, 100 a day
    TrainingState after = trainingAt(rides, 250, at(2026, 11, 15));
    CHECK(after.fatigue > after.fitness);
    CHECK(after.form() < -30);
    // 7-day: 14 days of 100 gets within (6/7)^14 of 100.
    CHECK(near(after.fatigue, 100 * (1 - std::pow(6.0f / 7, 14)), 0.5f));
    CHECK(near(after.fitness, 100 * (1 - std::pow(41.0f / 42, 14)), 0.5f));
    TrainingState rested = trainingAt(rides, 250, now);  // two weeks off
    CHECK(rested.fatigue < after.fatigue && rested.fitness < after.fitness);
    CHECK(rested.form() > 0);
    // The trend: a value a day, the last one today's.
    auto trend = trainingTrend(rides, 250, now, 28);
    CHECK(trend.size() == 28);
    CHECK(near(trend.back().fitness, rested.fitness, 0.001f));
    CHECK(near(trend[13].fatigue, after.fatigue, 0.001f));  // 15 Nov is 14 days before the 29th
    // Rides after `now` don't count yet.
    rides.push_back(ride(at(2026, 12, 5), 60, 250));
    CHECK(near(trainingAt(rides, 250, now).fitness, rested.fitness, 0.001f));
    // Two rides on one day add up.
    std::vector<RideSummary> two{ride(at(2026, 11, 29, 8), 30, 250), ride(at(2026, 11, 29, 18), 30, 250)};
    std::vector<RideSummary> one{ride(at(2026, 11, 29, 8), 60, 250)};
    CHECK(near(trainingAt(two, 250, now).fatigue, trainingAt(one, 250, now).fatigue, 0.01f));
  }

  // Weeks: rides counted into the right week and day; the goal.
  {
    long now = at(2026, 11, 29);  // a Sunday
    std::vector<RideSummary> rides{
        ride(at(2026, 11, 9), 30, 200),       // three weeks back (Mon)
        ride(at(2026, 11, 17), 30, 200),      // two back (Tue)
        ride(at(2026, 11, 19), 30, 200),      // two back (Thu)
        ride(at(2026, 11, 22, 23), 30, 200),  // two back (Sun, late)
        ride(at(2026, 11, 23, 0), 45, 200),   // this week (Mon, just after midnight)
        ride(at(2026, 11, 29), 60, 200),      // this week (Sun)
    };
    auto w = recentWeeks(rides, 250, now, 3, 2);
    CHECK(w.size() == 3);
    CHECK(w[2].start == at(2026, 11, 23, 0));
    CHECK(w[1].start == at(2026, 11, 16, 0));
    CHECK(w[0].start == at(2026, 11, 9, 0));
    CHECK(w[0].rides == 1 && w[1].rides == 3 && w[2].rides == 2);
    CHECK(w[1].days[1] && w[1].days[3] && w[1].days[6] && !w[1].days[0]);
    CHECK(w[2].days[0] && w[2].days[6]);
    CHECK(near(w[2].seconds, 105 * 60, 0.1f));
    CHECK(near(w[2].load, rideLoad(rides[4], 250) + rideLoad(rides[5], 250), 0.01f));
    CHECK(!w[0].goalMet && w[1].goalMet && w[2].goalMet);
    // No goal: never met.
    for (auto& x : recentWeeks(rides, 250, now, 3, 0)) CHECK(!x.goalMet);
  }

  // The streak: weeks in a row meeting the goal. This week, not yet met,
  // doesn't break it; a missed week does.
  {
    std::vector<RideSummary> rides;
    for (int d : {2, 4, 9, 11, 16, 18}) rides.push_back(ride(at(2026, 11, d), 30, 200));  // two a week, 3 weeks
    long midWeek = at(2026, 11, 25);  // Wednesday of the 4th week, nothing yet
    CHECK(weekStreak(rides, midWeek, 2) == 3);
    rides.push_back(ride(at(2026, 11, 23), 30, 200));
    CHECK(weekStreak(rides, midWeek, 2) == 3);  // one of two: still 3
    rides.push_back(ride(at(2026, 11, 24), 30, 200));
    CHECK(weekStreak(rides, midWeek, 2) == 4);  // met: 4
    CHECK(weekStreak(rides, midWeek, 3) == 0);  // never three in a week
    CHECK(weekStreak(rides, midWeek, 1) == 4);
    CHECK(weekStreak(rides, midWeek, 0) == 0);
    // A week off two weeks on: the streak is the weeks since.
    CHECK(weekStreak(rides, at(2026, 12, 9), 2) == 0);  // last week (30 Nov) had none
    CHECK(weekStreak({}, midWeek, 2) == 0);
  }

  // The end-of-ride line.
  {
    CHECK(weekProgressText(2, 0, 0) == "2 rides this week");
    CHECK(weekProgressText(1, 3, 0) == "1 of 3 rides this week: 2 to go");
    CHECK(weekProgressText(3, 3, 4) == "Weekly goal done: 3 of 3!  \xC2\xB7  streak: 4 weeks");
    CHECK(weekProgressText(4, 3, 1) == "4 rides this week, goal beaten!  \xC2\xB7  streak: 1 week");
    CHECK(weekProgressText(1, 0, 5) == "1 ride this week");
    CHECK(std::string(formWord(-40)) == "Very tired: go easy");
    CHECK(std::string(formWord(10)) == "Fresh");
  }

  // The ride's FTP is kept with it, and old rides without one still load.
  {
    std::string dir = std::string(TEST_TMP) + "/training_test_rides";
    std::filesystem::remove_all(dir);
    RideLog log;
    log.start(5000, "Random", 240);
    Ride r;
    r.time = 120, r.distance = 1000, r.power = 200;
    log.update(r, 0);
    RideSummary s = log.summary(r);
    CHECK(s.ftp == 240);
    CHECK(saveRide(dir, s));
    auto back = loadRides(dir);
    CHECK(back.size() == 1 && back[0].ftp == 240);
    std::filesystem::create_directories(dir);
    {
      std::FILE* f = std::fopen((dir + "/rides.json").c_str(), "w");
      std::fputs("{\"rides\":[{\"start\":1,\"seconds\":3600,\"norm_power\":200}]}", f);
      std::fclose(f);
    }
    back = loadRides(dir);
    CHECK(back.size() == 1 && back[0].ftp == 0);
    CHECK(near(rideLoad(back[0], 200), 100, 0.01f));
  }

  // The weekly goal is kept with the profile.
  {
    std::string cfg = std::string(TEST_TMP) + "/training_test_cfg";
    std::filesystem::remove_all(cfg);
    setenv("XDG_CONFIG_HOME", cfg.c_str(), 1);
    Profiles ps;
    ps.list.push_back(Profile{});
    CHECK(ps.list[0].weeklyGoal == 3);
    ps.list[0].weeklyGoal = 5;
    ps.save();
    Profiles back;
    back.load();
    CHECK(!back.list.empty() && back.list[0].weeklyGoal == 5);
  }

  if (failures) std::printf("%d failure(s)\n", failures);
  else std::printf("training: all passed\n");
  return failures ? 1 : 0;
}
