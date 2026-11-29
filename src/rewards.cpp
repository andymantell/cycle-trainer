#include "rewards.h"

#include <algorithm>
#include <ctime>
#include <set>

int localDay(long unixTime) {
  std::time_t t = std::time_t(unixTime);
  std::tm lt{};
  if (!localtime_r(&t, &lt)) return int(unixTime / 86400);
  // Days from the civil date (Howard Hinnant's days_from_civil).
  int y = lt.tm_year + 1900, m = lt.tm_mon + 1, d = lt.tm_mday;
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

int weekOf(int day) {
  int d = day + 3;  // 1970-01-01 was a Thursday: day 4 is the first Monday
  return d >= 0 ? d / 7 : -((-d + 6) / 7);
}

const std::vector<Sticker>& allStickers() {
  using K = StickerKind;
  static const std::vector<Sticker> s = {
      {K::Rides, 1, "First ride", "Ride once"},
      {K::Rides, 5, "5 rides", "Ride 5 times"},
      {K::Rides, 10, "10 rides", "Ride 10 times"},
      {K::Rides, 25, "25 rides", "Ride 25 times"},
      {K::Rides, 50, "50 rides", "Ride 50 times"},
      {K::Rides, 100, "100 rides", "Ride 100 times"},
      {K::Distance, 10, "10 km", "Ride 10 km in all"},
      {K::Distance, 50, "50 km", "Ride 50 km in all"},
      {K::Distance, 100, "100 km", "Ride 100 km in all"},
      {K::Distance, 250, "250 km", "Ride 250 km in all"},
      {K::Distance, 500, "500 km", "Ride 500 km in all"},
      {K::Distance, 1000, "1000 km", "Ride 1000 km in all"},
      // Heights to climb, all told.
      {K::Climbing, 330, "Eiffel Tower", "Climb 330 m in all"},
      {K::Climbing, 1085, "Snowdon", "Climb 1,085 m in all"},
      {K::Climbing, 1345, "Ben Nevis", "Climb 1,345 m in all"},
      {K::Climbing, 5895, "Kilimanjaro", "Climb 5,895 m in all"},
      {K::Climbing, 8849, "Everest", "Climb 8,849 m in all"},
      {K::Hours, 1, "1 hour", "Ride for an hour in all"},
      {K::Hours, 5, "5 hours", "Ride for 5 hours in all"},
      {K::Hours, 10, "10 hours", "Ride for 10 hours in all"},
      {K::Hours, 25, "25 hours", "Ride for 25 hours in all"},
      {K::Hours, 50, "50 hours", "Ride for 50 hours in all"},
      {K::Streak, 2, "2 weeks", "Ride 2 weeks in a row"},
      {K::Streak, 4, "4 weeks", "Ride 4 weeks in a row"},
      {K::Streak, 8, "8 weeks", "Ride 8 weeks in a row"},
      {K::Streak, 12, "12 weeks", "Ride 12 weeks in a row"},
      {K::Streak, 26, "26 weeks", "Ride half a year of weeks in a row"},
      // A week with a ride and at least two rest days, once it's over.
      {K::Rested, 1, "Well rested", "A week with rides and 2 rest days"},
      {K::Rested, 4, "4 good weeks", "4 weeks with rides and 2 rest days"},
      {K::Rested, 12, "12 good weeks", "12 weeks with rides and 2 rest days"},
  };
  return s;
}

const char* kindName(StickerKind k) {
  switch (k) {
    case StickerKind::Rides: return "Rides";
    case StickerKind::Distance: return "Distance";
    case StickerKind::Climbing: return "Climbing";
    case StickerKind::Hours: return "Time";
    case StickerKind::Streak: return "Weeks in a row";
    case StickerKind::Rested: return "Rest days";
  }
  return "";
}

float Progress::of(StickerKind k) const {
  switch (k) {
    case StickerKind::Rides: return float(rides);
    case StickerKind::Distance: return km;
    case StickerKind::Climbing: return climbed;
    case StickerKind::Hours: return hours;
    case StickerKind::Streak: return float(bestStreak);
    case StickerKind::Rested: return float(restedWeeks);
  }
  return 0;
}

namespace {
std::set<int> rideDays(const std::vector<RideSummary>& rides) {
  std::set<int> d;
  for (auto& r : rides) d.insert(localDay(r.start));
  return d;
}
// Consecutive ridden days ending on `day`.
int runEnding(const std::set<int>& days, int day) {
  int n = 0;
  while (days.count(day - n)) n++;
  return n;
}
}  // namespace

Progress progress(const std::vector<RideSummary>& rides) {
  Progress p;
  if (rides.empty()) return p;
  long newest = 0;
  for (auto& r : rides) {
    p.rides++;
    p.km += r.distance / 1000;
    p.climbed += r.climbed;
    p.hours += r.seconds / 3600;
    newest = std::max(newest, r.start);
  }
  std::set<int> days = rideDays(rides);
  std::set<int> weeks;
  for (int d : days) weeks.insert(weekOf(d));
  int run = 0, prev = 0;
  for (int w : weeks) {
    run = run > 0 && w == prev + 1 ? run + 1 : 1;
    p.bestStreak = std::max(p.bestStreak, run);
    prev = w;
  }
  const int lastWeek = weekOf(localDay(newest));
  for (int w : weeks) {
    if (w >= lastWeek) continue;  // not over yet, as far as the rides know
    int ridden = 0;
    for (int d : days) ridden += weekOf(d) == w;
    if (ridden <= 5) p.restedWeeks++;
  }
  return p;
}

std::vector<int> earned(const Progress& p) {
  std::vector<int> out;
  const auto& all = allStickers();
  for (size_t i = 0; i < all.size(); i++)
    if (p.of(all[i].kind) >= all[i].goal - 1e-3f) out.push_back(int(i));
  return out;
}

std::vector<int> newStickers(const std::vector<RideSummary>& rides) {
  if (rides.empty()) return {};
  std::vector<RideSummary> before(rides.begin(), rides.end() - 1);
  std::vector<int> with = earned(progress(rides)), without = earned(progress(before)), out;
  std::set_difference(with.begin(), with.end(), without.begin(), without.end(), std::back_inserter(out));
  return out;
}

int currentStreak(const std::vector<RideSummary>& rides, long now) {
  std::set<int> weeks;
  for (auto& r : rides) weeks.insert(weekOf(localDay(r.start)));
  int w = weekOf(localDay(now));
  if (!weeks.count(w)) w--;  // still alive until this week is out
  int n = 0;
  while (weeks.count(w - n)) n++;
  return n;
}

bool restDue(const std::vector<RideSummary>& rides, int day) {
  std::set<int> days = rideDays(rides);
  int recent = 0;
  for (int d = day - 6; d < day; d++) recent += int(days.count(d));
  return recent >= 5 || runEnding(days, day - 1) >= 3;
}

WeekView thisWeek(const std::vector<RideSummary>& rides, long now) {
  WeekView v;
  std::set<int> days = rideDays(rides);
  const int today = localDay(now), monday = weekOf(today) * 7 - 3;
  const bool rodeToday = days.count(today) > 0, rest = !rodeToday && restDue(rides, today);
  for (int i = 0; i < 7; i++) {
    int d = monday + i;
    if (days.count(d)) v.days[i] = DayMark::Ride, v.rides++;
    else if (d < today) v.days[i] = DayMark::Rest, v.rests++;
    else if (d == today) v.days[i] = rest ? DayMark::RestToday : DayMark::Today;
    else v.days[i] = DayMark::Later;
  }
  const int streak = currentStreak(rides, now);
  if (rodeToday) {
    v.message = restDue(rides, today + 1) ? "Great riding! Tomorrow is a rest day: resting is how legs get stronger."
                                          : "You've ridden today. Nice one!";
  } else if (rest) {
    int run = runEnding(days, today - 1);
    v.message = run >= 3 ? "Rest day today: that's " + std::to_string(run) + " days of riding in a row. Rest makes you stronger!"
                         : std::string("Rest day today: you've ridden lots this week. Rest makes you stronger!");
  } else if (streak > 0 && v.rides == 0) {
    v.message = "Ride this week to keep your " + std::to_string(streak) + "-week streak going";
  } else if (streak > 1) {
    v.message = std::to_string(streak) + " weeks in a row. Keep it going!";
  } else {
    v.message = "Every ride earns stickers. Rest days count too!";
  }
  return v;
}
