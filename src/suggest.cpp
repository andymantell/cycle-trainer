#include "suggest.h"

#include <algorithm>
#include <cmath>
#include <ctime>

#include "profile.h"
#include "training.h"

namespace {

// The rider's local day number for a unix time.
long dayOf(long t) {
  std::time_t tt = t;
  std::tm tm{};
  localtime_r(&tt, &tm);
  // Days from a fixed date, counted in local dates so midnight falls where
  // the rider sees it.
  long y = tm.tm_year + 1900, m = tm.tm_mon + 1, d = tm.tm_mday;
  y -= m <= 2;
  long era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
  long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy;
}

std::string cardName(int card) {
  return card == kClassicCard ? "Col des Marmottes" : modeName(cardMode(card));
}

// The harder cards, in the order a first go round takes them.
const std::vector<int> kHardAdult = {5, 7, 2, 8, 0, 6};  // sweet spot, over-unders, intervals, 30/30s, climb, pyramid
const std::vector<int> kHardYoung = {3, 4};               // random, the Col des Marmottes
const int kEasyYoung = 1;                                 // rolling hills, turned down
const int kEndurance = 11, kRecovery = 12;                // the adults' easy rides

}  // namespace

bool hardRide(const RideSummary& r, float ftp) {
  if (r.feel == Feel::TooHard) return true;
  const float load = rideLoad(r, ftp);  // hours x intensity^2 x 100
  if (load <= 0) return false;
  const float hours = r.seconds / 3600;
  const float intensity = std::sqrt(load / 100 / hours);  // with the FTP the ride kept
  return intensity >= 0.85f || load >= 75;
}

Suggestion suggestRide(const std::vector<RideSummary>& all, long now, float ftp, bool young) {
  std::vector<RideSummary> rides;
  for (auto& r : all)
    if (worthKeeping(r) && r.start <= now) rides.push_back(r);
  std::stable_sort(rides.begin(), rides.end(), [](auto& a, auto& b) { return a.start < b.start; });

  const long today = dayOf(now);
  // Which days had a ride, and which had a hard one, counting back from today.
  auto rodeOn = [&](long day, bool hardOnly) {
    for (auto& r : rides)
      if (dayOf(r.start) == day && (!hardOnly || hardRide(r, ftp))) return true;
    return false;
  };

  Suggestion s;
  // Adults ride the easy cards as they've set them: Recovery after a hard
  // day, Endurance to start or come back. Young riders get Rolling hills,
  // shorter and turned down.
  auto easy = [&](std::string why, bool recover = false) {
    s.kind = Suggestion::Easy;
    s.why = std::move(why);
    if (young) {
      s.card = kEasyYoung, s.minutes = 30, s.difficulty = 60;
      s.what = "an easy 30 min of " + cardName(s.card) + ", turned down";
    } else {
      s.card = recover ? kRecovery : kEndurance;
      s.what = std::string("an easy one: ") + cardName(s.card);
    }
    return s;
  };
  auto rest = [&](std::string why) {
    s.kind = Suggestion::Rest;
    s.card = -1;
    s.what = "a rest day";
    s.why = std::move(why);
    return s;
  };

  if (rides.empty()) return easy("no rides yet");
  if (rodeOn(today, false)) return rest("you've ridden today");
  int run = 0;  // days in a row with a ride, up to yesterday
  while (rodeOn(today - 1 - run, false)) run++;
  if (run >= 3) return rest(std::to_string(run) + " days riding in a row");
  if (young) {
    // British Cycling: at least two full days off a week under 14. Riding
    // today after five of the last six would leave one (as rewards.h).
    int recent = 0;
    for (long d = today - 6; d < today; d++) recent += rodeOn(d, false) ? 1 : 0;
    if (recent >= 5) return rest("two days off a week keeps young legs fresh");
  }
  const long gap = today - dayOf(rides.back().start);
  if (gap >= 7) return easy("first ride for a week");
  if (rodeOn(today - 1, true)) return easy("hard yesterday", true);
  // A lot of load lately, more than fitness carries: an easy day too.
  if (trainingAt(rides, ftp, now).form() < -30) return easy("tired legs from the last few days", true);

  // A hard day: the harder card ridden longest ago (never ridden first).
  const auto& pool = young ? kHardYoung : kHardAdult;
  int best = pool[0];
  long bestWhen = 0;
  bool first = true;
  for (int card : pool) {
    long when = 0;  // when it was last ridden, 0 never
    for (auto& r : rides)
      if (r.workout == cardName(card)) when = std::max(when, r.start);
    if (first || when < bestWhen) best = card, bestWhen = when, first = false;
  }
  s.kind = Suggestion::Hard;
  s.card = best;
  s.what = "a hard one: " + cardName(best);
  s.why = gap == 1 ? "easy yesterday" : "after a rest";
  return s;
}
