// Stickers for turning up, week streaks and rest days (rewards.h).
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>

#include "rewards.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

// Monday 2026-11-23, 17:00 UTC; the tests run in UTC.
constexpr long kMon = 1795453200;
constexpr long kDay = 86400;

static RideSummary ride(long start, float km = 5, float climbed = 100, float minutes = 30) {
  RideSummary r;
  r.start = start;
  r.distance = km * 1000;
  r.climbed = climbed;
  r.seconds = minutes * 60;
  return r;
}

static bool has(const std::vector<int>& v, const char* name) {
  for (int i : v)
    if (std::string(allStickers()[size_t(i)].name) == name) return true;
  return false;
}

int main() {
  setenv("TZ", "UTC", 1);
  tzset();

  // Days and Monday-start weeks.
  {
    CHECK(localDay(0) == 0);
    CHECK(localDay(kMon) == localDay(kMon + 6 * 3600));  // same day, later
    CHECK(localDay(kMon + kDay) == localDay(kMon) + 1);
    std::time_t t = kMon;
    CHECK(std::gmtime(&t)->tm_wday == 1);  // the constant is a Monday
    long mon = localDay(kMon);
    CHECK(weekOf(mon) == weekOf(mon + 6));      // Monday to Sunday
    CHECK(weekOf(mon - 1) == weekOf(mon) - 1);  // the Sunday before
    CHECK(weekOf(mon + 7) == weekOf(mon) + 1);
    CHECK(weekOf(-1) == weekOf(0));   // 31 Dec 1969 was a Wednesday, same week
    CHECK(weekOf(-4) == weekOf(0) - 1);  // Sunday 28 Dec 1969
  }

  // Stickers count rides, distance, climbing and time, never power.
  {
    std::vector<RideSummary> rides;
    CHECK(earned(progress(rides, 1)).empty());
    CHECK(newStickers(rides, 1).empty());
    rides.push_back(ride(kMon, 6, 200, 40));
    CHECK(has(newStickers(rides, 1), "First ride"));
    CHECK(!has(newStickers(rides, 1), "10 km"));
    rides.push_back(ride(kMon + kDay, 6, 200, 40));  // 12 km, 400 m, 80 min
    auto fresh = newStickers(rides, 1);
    CHECK(has(fresh, "10 km"));
    CHECK(has(fresh, "Eiffel Tower"));
    CHECK(has(fresh, "1 hour"));
    CHECK(!has(fresh, "First ride"));  // that one came last time
    RideSummary strong = ride(kMon + 2 * kDay, 1, 0, 2);
    strong.avgPower = strong.maxPower = 900;  // power earns nothing
    rides.push_back(strong);
    CHECK(newStickers(rides, 1).empty());
    Progress p = progress(rides, 1);
    CHECK(p.rides == 3);
    CHECK(p.km > 12.9f && p.km < 13.1f);
    CHECK(p.climbed == 400);
  }

  // With a weekly goal, the streak stickers count weeks that met it.
  {
    std::vector<RideSummary> rides = {ride(kMon - 14 * kDay), ride(kMon - 13 * kDay), ride(kMon - 7 * kDay),
                                      ride(kMon), ride(kMon + kDay)};
    CHECK(progress(rides, 2).bestStreak == 1);  // last week had only one
    CHECK(progress(rides, 1).bestStreak == 3);
    CHECK(progress(rides, 0).bestStreak == 3);  // no goal: any ride
    rides.push_back(ride(kMon - 6 * kDay));
    CHECK(progress(rides, 2).bestStreak == 3);
    CHECK(has(newStickers(rides, 2), "2 weeks"));
  }

  // Week streaks: the best run of weeks with a ride.
  {
    std::vector<RideSummary> rides = {ride(kMon - 14 * kDay), ride(kMon - 7 * kDay + 3 * kDay), ride(kMon)};
    CHECK(progress(rides, 1).bestStreak == 3);
    CHECK(has(earned(progress(rides, 1)), "2 weeks"));
    CHECK(!has(earned(progress(rides, 1)), "4 weeks"));
    rides.push_back(ride(kMon + 2 * kDay));  // a second ride the same week adds nothing
    CHECK(progress(rides, 1).bestStreak == 3);
    std::vector<RideSummary> gap = {ride(kMon - 21 * kDay), ride(kMon)};  // two weeks missed
    CHECK(progress(gap, 1).bestStreak == 1);
    // Today's streak: still alive on Monday with no ride yet this week,
    // gone once a whole week is missed.
    std::vector<RideSummary> last2 = {ride(kMon - 14 * kDay), ride(kMon - 7 * kDay)};
    CHECK(weekStreak(last2, kMon, 1) == 2);
    CHECK(weekStreak(last2, kMon + 7 * kDay, 1) == 0);
    last2.push_back(ride(kMon));
    CHECK(weekStreak(last2, kMon + 3600, 1) == 3);
  }

  // Rested weeks: a finished week with a ride and at least two days off.
  {
    std::vector<RideSummary> rides;
    for (int d = 0; d < 5; d++) rides.push_back(ride(kMon - 7 * kDay + d * kDay));  // Mon to Fri last week
    CHECK(progress(rides, 1).restedWeeks == 0);  // not over yet, as far as the rides know
    rides.push_back(ride(kMon));                // this week's first ride ends it
    CHECK(progress(rides, 1).restedWeeks == 1);
    CHECK(has(newStickers(rides, 1), "Well rested"));
    std::vector<RideSummary> six;
    for (int d = 0; d < 6; d++) six.push_back(ride(kMon - 7 * kDay + d * kDay));  // one day off only
    six.push_back(ride(kMon));
    CHECK(progress(six, 1).restedWeeks == 0);
  }

  // Rest days: after three days in a row, or when riding would leave
  // fewer than two days off in seven.
  {
    const long mon = localDay(kMon);
    std::vector<RideSummary> rides = {ride(kMon), ride(kMon + kDay)};
    CHECK(!restDue(rides, mon + 2));
    rides.push_back(ride(kMon + 2 * kDay));
    CHECK(restDue(rides, mon + 3));   // three in a row
    CHECK(!restDue(rides, mon + 4));  // one day off resets the run
    // Mon, Tue, Thu, Fri ridden, Wed off: Saturday is fine (four of the six days before)...
    std::vector<RideSummary> busy = {ride(kMon), ride(kMon + kDay), ride(kMon + 3 * kDay), ride(kMon + 4 * kDay)};
    CHECK(!restDue(busy, mon + 5));
    // ...but with the Sunday before ridden too, Saturday would make six days in seven.
    busy.push_back(ride(kMon - kDay));
    CHECK(restDue(busy, mon + 5));
    // Two rides on one day are one day.
    std::vector<RideSummary> twice = {ride(kMon), ride(kMon + 3600), ride(kMon + kDay)};
    CHECK(!restDue(twice, mon + 2));
  }

  // The week strip.
  {
    std::vector<RideSummary> rides = {ride(kMon), ride(kMon + kDay), ride(kMon + 2 * kDay)};
    WeekView v = thisWeek(rides, kMon + 3 * kDay + 3600, 1);  // Thursday
    CHECK(v.days[0] == DayMark::Ride && v.days[2] == DayMark::Ride);
    CHECK(v.days[3] == DayMark::RestToday);
    CHECK(v.days[4] == DayMark::Later && v.days[6] == DayMark::Later);
    CHECK(v.rides == 3 && v.rests == 0);
    CHECK(v.message.find("Rest day today") == 0);
    v = thisWeek(rides, kMon + 5 * kDay, 1);  // Saturday: Thursday and Friday were rest days
    CHECK(v.days[3] == DayMark::Rest && v.days[4] == DayMark::Rest);
    CHECK(v.days[5] == DayMark::Today);
    CHECK(v.rests == 2);
    v = thisWeek(rides, kMon + 2 * kDay + 3600, 1);  // Wednesday, just ridden: tomorrow's a rest
    CHECK(v.days[2] == DayMark::Ride);
    CHECK(v.message.find("Tomorrow is a rest day") != std::string::npos);
    v = thisWeek({ride(kMon - 7 * kDay)}, kMon, 1);  // a streak to keep
    CHECK(v.message.find("1-week streak") != std::string::npos);
    v = thisWeek({}, kMon, 1);
    CHECK(!v.message.empty());
  }

  if (failures) std::printf("%d failure(s)\n", failures);
  else std::printf("rewards: all passed\n");
  return failures ? 1 : 0;
}
