// Personal bests: the most power held for 5 s, 1, 5 and 20 minutes, the
// longest ride, the most climbing in a ride, and the fastest time up each
// climb. Kept per profile in <rides dir>/bests.json beside rides.json.
// Only rides a real trainer powered count (see realRide in control.h):
// the fake trainer's watts aren't anybody's.
#pragma once
#include <string>
#include <vector>

#include "course.h"
#include "ride_log.h"

// The power durations kept, in seconds.
constexpr int kBestSecs[] = {5, 60, 300, 1200};
constexpr int kBestCount = 4;
const char* bestLabel(int i);  // "5 s", "1 min", "5 min", "20 min"

// The highest average power over any `secs` in a row of the ride's
// 1-second samples; 0 if the ride is shorter than that.
float bestPower(const std::vector<RideSample>& samples, int secs);

// One go up a climb: from the lowest point before its summit to the top.
struct ClimbTime {
  std::string key;   // which climb: climbKey()
  std::string name;  // as the HUD showed it
  float seconds = 0;
  float metres = 0;  // height gained, low point to summit
  int difficulty = 100;
  long when = 0;  // unix seconds the ride started
};
// The same road up gives the same key, whatever it's called.
std::string climbKey(const Course& c);
// Where the climb starts for timing: the lowest point before the summit.
float climbStartAt(const Course& c);

struct Best {
  float value = 0;  // W, m, or s for a climb
  long when = 0;
};

struct Bests {
  Best power[kBestCount];
  Best longest;  // m
  Best climbed;  // m
  std::vector<ClimbTime> climbs;  // newest ridden last; the oldest drop off past kMaxClimbs
  static constexpr size_t kMaxClimbs = 60;
  const ClimbTime* climb(const std::string& key) const;
};

// A personal best this ride set, as the results screen and toasts say it.
struct NewBest {
  std::string what;  // "5 min power", "Col des Marmottes"
  std::string now;   // "245 W", "32:10"
  std::string was;   // "231 W", "" when it's the first
};

Bests loadBests(const std::string& dir);
bool saveBests(const std::string& dir, const Bests& b);
// With no bests.json yet, the longest ride and most climbing from the
// rides already saved, so they don't start from nothing.
void seedBests(Bests& b, const std::vector<RideSummary>& rides);

// Takes in a finished ride and its climbs; returns what it beat.
std::vector<NewBest> updateBests(Bests& b, const RideSummary& s, const std::vector<RideSample>& samples,
                                 const std::vector<ClimbTime>& climbs);
// A climb just topped, mid-ride: what it would set, if anything (nothing changes).
bool beatsClimb(const Bests& b, const ClimbTime& t, NewBest* out = nullptr);
