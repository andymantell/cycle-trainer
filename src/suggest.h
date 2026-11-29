// What to ride today, from the rides a profile has done: a hard day after
// an easy one or a rest, an easy day after a hard one or when the load
// has run well ahead of fitness (training.h), and a rest after three days
// running. Hard days take turns round the harder cards, the one
// ridden longest ago first. Under 14, only the cards they can ride.
#pragma once
#include <string>
#include <vector>

#include "ride_log.h"

struct Suggestion {
  enum Kind { Rest, Easy, Hard } kind = Easy;
  int card = -1;        // the ride-screen card (profile.h), -1 for a rest
  int minutes = 0;      // a length to set on the card, 0 to leave it
  int difficulty = 0;   // a difficulty to set (hills), 0 to leave it
  std::string what;     // e.g. "an easy 45 min of Rolling hills, turned down"
  std::string why;      // e.g. "hard yesterday"
};

// Whether a saved ride was a hard one for a rider with this FTP.
bool hardRide(const RideSummary& r, float ftp);

// `rides` oldest first, as loadRides gives them; `now` in unix seconds.
// Days are the rider's local days.
Suggestion suggestRide(const std::vector<RideSummary>& rides, long now, float ftp, bool young);
