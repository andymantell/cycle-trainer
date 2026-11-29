// The "ride today" suggestion: hard after easy or rest, easy after hard,
// rest after three days running or once ridden today, and only the cards
// a young rider can ride.
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "suggest.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

static const long kDay = 86400;
static const long kNow = 1764410400;  // 2025-11-29 10:00 UTC
static const float kFtp = 200;

static RideSummary ride(long daysAgo, const char* workout, float np, float minutes = 60, Feel feel = Feel::Unsaid) {
  RideSummary r;
  r.start = kNow - daysAgo * kDay - 3600;
  r.workout = workout;
  r.seconds = minutes * 60;
  r.distance = minutes * 500;
  r.avgPower = r.normPower = np;
  r.feel = feel;
  return r;
}

int main() {
  setenv("TZ", "UTC", 1);
  tzset();

  // Hard or easy, from the ride's intensity and load, or how it felt.
  CHECK(!hardRide(ride(1, "Rolling hills", 130), kFtp));         // 0.65, 42 load
  CHECK(hardRide(ride(1, "Sweet spot", 180), kFtp));             // 0.9
  CHECK(hardRide(ride(1, "Rolling hills", 160, 120), kFtp));     // 0.8 for two hours: 128
  CHECK(hardRide(ride(1, "Random", 120, 40, Feel::TooHard), kFtp));
  CHECK(!hardRide(ride(1, "Random", 0), kFtp));                  // no power at all

  // No rides: an easy start.
  {
    Suggestion s = suggestRide({}, kNow, kFtp, false);
    CHECK(s.kind == Suggestion::Easy && s.card == 11 && s.minutes == 0);  // endurance
  }
  // Hard yesterday: a recovery ride today.
  {
    Suggestion s = suggestRide({ride(1, "Sweet spot", 180)}, kNow, kFtp, false);
    CHECK(s.kind == Suggestion::Easy && s.card == 12);  // recovery
    s = suggestRide({ride(1, "Sweet spot", 180)}, kNow, kFtp, true);
    CHECK(s.kind == Suggestion::Easy && s.card == 1 && s.difficulty == 60);  // young: rolling hills, turned down
  }
  // Easy yesterday: hard today, starting with a card never ridden.
  {
    Suggestion s = suggestRide({ride(1, "Rolling hills", 120)}, kNow, kFtp, false);
    CHECK(s.kind == Suggestion::Hard && s.card == 5);
  }
  // Hard two days ago, rest yesterday: hard again, and a different card,
  // the one ridden longest ago.
  {
    std::vector<RideSummary> rides = {ride(9, "Over-unders", 190), ride(6, "Intervals", 190), ride(4, "30/30s", 190),
                                      ride(3, "Big climb", 190), ride(2, "Sweet spot", 185)};
    // Pyramid was never ridden, so it comes first.
    CHECK(suggestRide(rides, kNow, kFtp, false).card == 6);
    rides.insert(rides.begin(), ride(12, "Pyramid", 180));
    Suggestion s = suggestRide(rides, kNow, kFtp, false);
    CHECK(s.kind == Suggestion::Hard && s.card == 6);  // still longest ago (12 days)
  }
  // Each card counts from its newest ride, not an old one.
  {
    std::vector<RideSummary> rides = {ride(20, "Pyramid", 180), ride(13, "Big climb", 180), ride(12, "30/30s", 190),
                                      ride(11, "Intervals", 190), ride(10, "Sweet spot", 185), ride(9, "Over-unders", 190),
                                      ride(3, "Pyramid", 180)};
    Suggestion s = suggestRide(rides, kNow, kFtp, false);
    CHECK(s.kind == Suggestion::Hard && s.card == 0);  // big climb, 13 days ago
  }
  // Hard days stacked up (with a day off between, so no three-in-a-row
  // rest), fatigue well over fitness: easy, even though yesterday was off.
  {
    std::vector<RideSummary> rides = {ride(6, "Sweet spot", 190, 150), ride(5, "Over-unders", 195, 150),
                                      ride(3, "Intervals", 195, 150), ride(2, "30/30s", 195, 150)};
    Suggestion s = suggestRide(rides, kNow, kFtp, false);
    CHECK(s.kind == Suggestion::Easy && s.card == 12);
  }
  // The ride's own FTP counts: 180 W was hard when FTP was 190.
  {
    RideSummary r = ride(1, "Random", 180);
    CHECK(!hardRide(r, 260));
    r.ftp = 190;
    CHECK(hardRide(r, 260));
  }
  // Three days running: rest.
  {
    std::vector<RideSummary> rides = {ride(3, "Rolling hills", 120), ride(2, "Rolling hills", 120), ride(1, "Rolling hills", 120)};
    CHECK(suggestRide(rides, kNow, kFtp, false).kind == Suggestion::Rest);
    CHECK(suggestRide(rides, kNow, kFtp, false).card == -1);
  }
  // Under 14, five of the last six days (with a gap, so never three in a
  // row): rest, for two days off a week. Adults ride on.
  {
    std::vector<RideSummary> rides;
    for (long d : {6, 5, 4, 3, 1}) rides.push_back(ride(d, "Rolling hills", 100));  // day 2 off
    CHECK(suggestRide(rides, kNow, kFtp, true).kind == Suggestion::Rest);
    CHECK(suggestRide(rides, kNow, kFtp, false).kind != Suggestion::Rest);
  }
  // Ridden today already: rest.
  CHECK(suggestRide({ride(0, "Rolling hills", 120)}, kNow, kFtp, false).kind == Suggestion::Rest);
  // A week off: ease back in, even after a hard ride.
  CHECK(suggestRide({ride(8, "Sweet spot", 190)}, kNow, kFtp, false).card == 11);
  // Too short to count: as if not ridden.
  CHECK(suggestRide({ride(0, "Random", 150, 0.5f)}, kNow, kFtp, false).kind == Suggestion::Easy);

  // Young riders: only their cards (rolling hills, random, the Col).
  {
    Suggestion s = suggestRide({}, kNow, kFtp, true);
    CHECK(s.card == 1 && s.minutes == 30);
    s = suggestRide({ride(1, "Rolling hills", 100)}, kNow, kFtp, true);
    CHECK(s.kind == Suggestion::Hard && s.card == 3);
    s = suggestRide({ride(2, "Random", 100)}, kNow, kFtp, true);
    CHECK(s.kind == Suggestion::Hard && s.card == 4);  // the Col, never ridden
    for (int d = 0; d < 14; d++) {  // whatever the history, never a structured card
      std::vector<RideSummary> rides;
      for (int i = 0; i < d; i++) rides.push_back(ride(i % 5 + 1, i % 2 ? "Random" : "Col des Marmottes", 90 + 10 * i));
      int c = suggestRide(rides, kNow, kFtp, true).card;
      CHECK(c == -1 || c == 1 || c == 3 || c == 4);  // never Endurance or Recovery either
    }
  }

  // Local days: a ride late last night counts as yesterday, not today.
  {
    // 05:00 in New York; the ride was at 23:00 there, the same UTC day.
    setenv("TZ", "America/New_York", 1);
    tzset();
    RideSummary late = ride(0, "Sweet spot", 190);
    late.start = kNow - 6 * 3600;
    Suggestion s = suggestRide({late}, kNow, kFtp, false);
    CHECK(s.kind == Suggestion::Easy);  // hard yesterday, not ridden today
  }

  if (failures) std::printf("%d failure(s)\n", failures);
  else std::printf("suggest: all passed\n");
  return failures ? 1 : 0;
}
