// Stickers for turning up, and rest days, for riders under 14.
//
// British Cycling's advice for 12 to 14 year olds is to ride as much as
// they like, with no set sessions and at least two full days off a week.
// So the rewards here are for riding at all (rides, kilometres, metres
// climbed, hours, weeks in a row meeting the profile's weekly goal) and
// for resting, never for power or speed, and the menus show which days
// were rides and which were rest. Everything is worked out from the saved
// rides (ride_log.h); nothing extra is stored. Days and weeks are local
// time, weeks Monday to Sunday, as in training.h, whose week streak this
// shares. A weekly goal of 0 (none) counts any week with a ride.
#pragma once
#include <string>
#include <vector>

#include "ride_log.h"
#include "training.h"

// The Monday-start week a day (training.h's localDay) is in.
long weekOf(long day);
// The weekly goal as the stickers and streaks count it: 0 (none) is 1.
inline int streakGoal(int weeklyGoal) { return weeklyGoal > 0 ? weeklyGoal : 1; }

enum class StickerKind { Rides, Distance, Climbing, Hours, Streak, Rested };

struct Sticker {
  StickerKind kind;
  float goal;         // rides, km, m, hours, weeks or rested weeks
  const char* name;   // on the sticker
  const char* how;    // what earns it
};
const std::vector<Sticker>& allStickers();
const char* kindName(StickerKind k);  // the column heading: "Rides", "Distance", ...

struct Progress {
  int rides = 0;
  float km = 0, climbed = 0, hours = 0;
  int bestStreak = 0;   // most weeks in a row meeting the weekly goal
  int restedWeeks = 0;  // finished weeks with a ride and two or more rest days
  float of(StickerKind k) const;
};
// What the rides add up to. A week counts as finished once a ride has
// happened in a later week, so the answer depends on the rides alone.
Progress progress(const std::vector<RideSummary>& rides, int weeklyGoal);
// Indices into allStickers() of the stickers earned.
std::vector<int> earned(const Progress& p);
// The stickers the newest ride earned: earned with it but not without it.
std::vector<int> newStickers(const std::vector<RideSummary>& rides, int weeklyGoal);

// Whether `day` should be a rest day: riding it would leave fewer than two
// days off in seven, or it follows three days of riding in a row.
bool restDue(const std::vector<RideSummary>& rides, long day);

// The week strip on the menus: Monday to Sunday of the week `now` is in.
enum class DayMark { Ride, Rest, Today, RestToday, Later };
struct WeekView {
  DayMark days[7];
  int rides = 0, rests = 0;  // so far this week
  std::string message;       // one friendly line for today
};
WeekView thisWeek(const std::vector<RideSummary>& rides, long now, int weeklyGoal);
