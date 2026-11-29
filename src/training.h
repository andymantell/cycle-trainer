// Training load: how hard each ride was, and what the rides add up to
// over the weeks. The usual model (as TrainingPeaks, intervals.icu and
// others use): a ride's load is its hours x IF^2 x 100, IF being the
// normalised power over FTP, so an hour flat out at FTP scores 100.
// Fitness is the 42-day rolling average of the daily load, fatigue the
// 7-day one, and form the difference: below about -30 is a lot at once,
// above zero is fresh.
//
// Weeks run Monday to Sunday in local time. A weekly goal is a number of
// rides; the streak counts the weeks in a row that met it.
#pragma once
#include <string>
#include <vector>

#include "ride_log.h"

// The ride's load. Uses the FTP kept with the ride, or `ftp` for rides
// saved before that was kept. 0 without power or an FTP.
float rideLoad(const RideSummary& r, float ftp);

struct TrainingState {
  float fitness = 0;  // 42-day load (CTL)
  float fatigue = 0;  // 7-day load (ATL)
  float form() const { return fitness - fatigue; }  // TSB
};
// Fitness and fatigue at the end of the day holding `now`.
TrainingState trainingAt(const std::vector<RideSummary>& rides, float ftp, long now);
// The same, one per day for the last `days` days, oldest first, ending today.
std::vector<TrainingState> trainingTrend(const std::vector<RideSummary>& rides, float ftp, long now, int days);

// The local calendar day holding unix time t, as a day number (days since
// 1970-01-01, so consecutive days differ by 1). Also used by rewards.h.
long localDay(long t);
// Midnight at the start of the Monday of t's week, local time.
long weekStart(long t);

struct WeekSummary {
  long start = 0;  // weekStart
  int rides = 0;
  float seconds = 0, distance = 0, load = 0;
  bool days[7] = {};  // which days had a ride, Monday first
  bool goalMet = false;
};
// The last `count` weeks, oldest first, ending with this one (so far).
std::vector<WeekSummary> recentWeeks(const std::vector<RideSummary>& rides, float ftp, long now, int count, int goal);
// Weeks in a row that met the goal (rides in a week >= goal), up to this
// one. This week counts once met; until then it doesn't break the streak.
// 0 with no goal.
int weekStreak(const std::vector<RideSummary>& rides, long now, int goal);

// A line for the end of a ride: "2 of 3 rides this week: 1 to go", with
// the streak when there is one.
std::string weekProgressText(int rides, int goal, int streak);
// A word for the form number.
const char* formWord(float form);
