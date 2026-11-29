#include "training.h"

#include <algorithm>
#include <ctime>
#include <map>

namespace {
// Days since 1970-01-01 for a civil date (Howard Hinnant's days_from_civil).
long civilDays(int y, int m, int d) {
  y -= m <= 2;
  const long era = (y >= 0 ? y : y - 399) / 400;
  const long yoe = y - era * 400;
  const long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}
// The local calendar day holding t, as a day number (consecutive days differ by 1).
long localDay(long t) {
  std::time_t tt = std::time_t(t);
  std::tm lt{};
  if (!localtime_r(&tt, &lt)) return t / 86400;
  return civilDays(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
}
// Monday 0 .. Sunday 6. 1970-01-01 was a Thursday.
int weekday(long day) { return int(((day % 7) + 7 + 3) % 7); }

std::map<long, float> loadByDay(const std::vector<RideSummary>& rides, float ftp) {
  std::map<long, float> out;
  for (auto& r : rides) out[localDay(r.start)] += rideLoad(r, ftp);
  return out;
}
}  // namespace

float rideLoad(const RideSummary& r, float ftp) {
  const float f = r.ftp > 0 ? r.ftp : ftp;
  if (f <= 0 || r.seconds <= 0) return 0;
  const float np = r.normPower > 0 ? r.normPower : r.avgPower;
  if (np <= 0) return 0;
  const float intensity = np / f;
  return r.seconds / 3600.0f * intensity * intensity * 100.0f;
}

std::vector<TrainingState> trainingTrend(const std::vector<RideSummary>& rides, float ftp, long now, int days) {
  std::vector<TrainingState> out;
  if (days <= 0) return out;
  const long today = localDay(now), first = today - days + 1;
  auto byDay = loadByDay(rides, ftp);
  TrainingState s;
  long day = byDay.empty() ? first : std::min(first, byDay.begin()->first);
  for (; day <= today; day++) {
    auto it = byDay.find(day);
    float load = it == byDay.end() ? 0 : it->second;
    s.fitness += (load - s.fitness) / 42.0f;
    s.fatigue += (load - s.fatigue) / 7.0f;
    if (day >= first) out.push_back(s);
  }
  return out;
}

TrainingState trainingAt(const std::vector<RideSummary>& rides, float ftp, long now) {
  return trainingTrend(rides, ftp, now, 1).back();
}

long weekStart(long t) {
  std::time_t tt = std::time_t(t);
  std::tm lt{};
  if (!localtime_r(&tt, &lt)) return t;
  lt.tm_mday -= weekday(localDay(t));
  lt.tm_hour = lt.tm_min = lt.tm_sec = 0;
  lt.tm_isdst = -1;
  return long(std::mktime(&lt));
}

std::vector<WeekSummary> recentWeeks(const std::vector<RideSummary>& rides, float ftp, long now, int count, int goal) {
  std::vector<WeekSummary> out;
  if (count <= 0) return out;
  const long today = localDay(now), thisMonday = today - weekday(today);
  const long firstMonday = thisMonday - 7L * (count - 1);
  out.resize(size_t(count));
  // Each week's start: step back from this week's, a week at a time, so
  // the times are local midnights even across clock changes.
  long ws = weekStart(now);
  for (int i = count - 1; i >= 0; i--) {
    out[size_t(i)].start = ws;
    ws = weekStart(ws - 3 * 86400);
  }
  for (auto& r : rides) {
    long d = localDay(r.start);
    if (d < firstMonday || d > today) continue;
    WeekSummary& w = out[size_t((d - firstMonday) / 7)];
    w.rides++;
    w.seconds += r.seconds;
    w.distance += r.distance;
    w.load += rideLoad(r, ftp);
    w.days[weekday(d)] = true;
  }
  for (auto& w : out) w.goalMet = goal > 0 && w.rides >= goal;
  return out;
}

int weekStreak(const std::vector<RideSummary>& rides, long now, int goal) {
  if (goal <= 0) return 0;
  const long today = localDay(now), thisMonday = today - weekday(today);
  std::map<long, int> perWeek;  // weeks back from this one -> rides
  for (auto& r : rides) {
    long d = localDay(r.start);
    if (d > today) continue;
    perWeek[(thisMonday - (d - weekday(d))) / 7]++;
  }
  int streak = perWeek[0] >= goal ? 1 : 0;
  for (long back = 1;; back++) {
    auto it = perWeek.find(back);
    if (it == perWeek.end() || it->second < goal) break;
    streak++;
  }
  return streak;
}

std::string weekProgressText(int rides, int goal, int streak) {
  auto n = [](int v, const char* one, const char* many) { return std::to_string(v) + " " + (v == 1 ? one : many); };
  std::string s;
  if (goal <= 0) s = n(rides, "ride", "rides") + " this week";
  else if (rides < goal) s = std::to_string(rides) + " of " + n(goal, "ride", "rides") + " this week: " + std::to_string(goal - rides) + " to go";
  else if (rides == goal) s = "Weekly goal done: " + std::to_string(rides) + " of " + std::to_string(goal) + "!";
  else s = n(rides, "ride", "rides") + " this week, goal beaten!";
  if (goal > 0 && streak > 0) s += "  \xC2\xB7  streak: " + n(streak, "week", "weeks");
  return s;
}

const char* formWord(float form) {
  if (form < -30) return "Very tired: go easy";
  if (form < -10) return "Training hard";
  if (form < 5) return "Steady";
  return "Fresh";
}
